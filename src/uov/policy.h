// One thread owns a group throughout. Tables and cached expanded keys are
// immutable while in use. A cache miss never grants access or causes rejection.
#pragma once
#include "neon.h"
#include <limits.h>
#include <sys/mman.h>
enum {FULL, SIMD, SECRET, ADAPT, LEGACY};
static const char *const names[]={"full","simd","secret","adaptive","legacy"};
typedef struct { unsigned long long rows, builds, confirms, switches, refresh, fallback, hits, misses; } Stats;
typedef struct { double full_us, build_us, test_us; int cutoff; } Costs;
typedef struct {
    uint64_t epoch;
    Row row;
} Gate;
static inline const Record *directory(const char *path,unsigned *nr) {
    int fd=open(path,O_RDONLY); check(fd>=0); struct stat st;
    check(!fstat(fd,&st) && st.st_size>0 && st.st_size%sizeof(Record)==0);
    *nr=st.st_size/sizeof(Record); check(*nr>0 && *nr<=MAXKEY);
    void *ptr=mmap(NULL,st.st_size,PROT_READ,MAP_PRIVATE,fd,0);
    check(ptr!=MAP_FAILED); close(fd); return ptr;
}
static inline void refresh_gate(Gate *gate,const pk_t *pk,uint64_t epoch,int direct) {
    OPENSSL_cleanse(&gate->row,sizeof(Row));
    build(&gate->row,pk,direct?0:-1);
    gate->epoch=epoch;
}
static inline int predicted_threshold(double F,double B,double L,double survivor) {
    double saving=F*(1.0-survivor)-L;
    return saving<=0 || B/saving>=64 ? 64 : (int)(B/saving);
}
static int cmpdouble(const void *a,const void *b) {
    double x=*(const double*)a,y=*(const double*)b;
    return (x>y)-(x<y);
}
static volatile unsigned calibration_sink;
static Costs calibrate(const pk_t *pk,const Frame *valid) {
    double f[9],b[9],r[9]; Row row; byte y[M];
    target(y,valid->msg,BODY,valid->sig);
    for(int s=0;s<9;s++) {
        uint64_t start=ns();
        for(int j=0;j<256;j++) calibration_sink+=full(pk,valid);
        f[s]=(ns()-start)/256000.0;
        start=ns();
        for(int j=0;j<128;j++){build(&row,pk,-1);calibration_sink^=row.coeff[j];}
        b[s]=(ns()-start)/128000.0;
        start=ns();
        for(int j=0;j<4096;j++) {
            // Prevent invariant code motion in this repeated-input calibration.
            __asm__ volatile("":::"memory");
            calibration_sink+=evaluate(&row,valid->sig)==dot45(row.r,y);
        }
        r[s]=(ns()-start)/4096000.0;
    }
    qsort(f,9,sizeof(double),cmpdouble); qsort(b,9,sizeof(double),cmpdouble);
    qsort(r,9,sizeof(double),cmpdouble);
    // A tuning prior only: half of the remaining candidates may be genuine.
    int c=predicted_threshold(f[4],b[4],r[4],.5+.5/256);
    OPENSSL_cleanse(&row,sizeof(Row));
    return (Costs){f[4],b[4],r[4],c};
}
typedef const pk_t *(*Resolver)(void *context);
static inline const pk_t *resolved(void *p) {return p;}
// cached = number of precomputed rows. All gate hits require full verification.
// Return one bit per request position before any anti-replay state transitions.
static uint64_t decide(const Frame *f,int n,int mode,const Row *base,int cached,int cut,
                       Resolver fetch,void *context,Stats *stats) {
    check(n>0 && n<=64 && cached>=0 && cached<=T);
    byte y[64][M]; int keep[64],c=n;
    for(int i=0;i<n;i++) keep[i]=i;
    Row scratch;
    const pk_t *pk=NULL;
    int limit=mode==FULL?0:mode==SIMD||mode==SECRET?cached:T;
    for(int j=0;j<limit && c;j++){
        const Row *row;
        if(j<cached) row=base+j;
        else {
            if(mode==ADAPT && c<=cut){stats->switches++;break;}
            if(!pk) pk=fetch(context);
            build(&scratch,pk,-1); row=&scratch; stats->builds++;
        }
        int left=0; stats->rows+=c;
        for(int a=0;a<c;a++){
            int i=keep[a];
            if(!j) target(y[i],f[i].msg,BODY,f[i].sig);
            byte rhs=mode==SIMD ? y[i][j] : dot45(row->r,y[i]);
            if(evaluate(row,f[i].sig)==rhs) keep[left++]=i;
        }
        // If a fresh row did not shrink this group, do not pay for more rows.
        int unchanged=(left==c);
        c=left;
        if(mode==ADAPT && j>=cached && unchanged) {stats->switches++;break;}
    }
    if(pk) OPENSSL_cleanse(&scratch,sizeof(scratch));
    if(c && !pk) pk=fetch(context);
    uint64_t mask=0; stats->confirms+=c;
    for(int a=0;a<c;a++){
        int i=keep[a];
        if(full(pk,f+i)) mask|=UINT64_C(1)<<i;
    }
    return mask;
}
// If the current epoch has no valid row, either rebuild under budget or
// bypass the cache and do complete verification. Never use the expired row.
static uint64_t epoch_decide(const Frame *f,int n,int mode,Gate *g,uint64_t epoch,
                             int *budget,int cut,Resolver fetch,void *ctx,Stats *s) {
    if(mode!=FULL && g->epoch!=epoch) {
        if(*budget>0) {
            --*budget; refresh_gate(g,fetch(ctx),epoch,mode==SIMD); s->refresh++;
        } else {
            s->fallback++; mode=FULL;
        }
    }
    return decide(f,n,mode,&g->row,mode==FULL?0:1,cut,fetch,ctx,s);
}
