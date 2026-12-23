// Offline lab, for the pinned MAYO Round 3 NEON submission on Apple silicon.
// Include the unmodified source to reuse its internal public-map and Lambda helpers.
#if !defined(__x86_64__)
#include <arm_neon.h>
#endif
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include <stdint.h>
#include <string.h>
#include "mayo.c"
#define CHECK(x) do { if (!(x)) {fprintf(stderr,"Failure on line %d: %s\n", __LINE__,#x);exit(1);} } while(0)
enum { NN=N_MAX, MM=M_MAX, KK=K_MAX, VV=V_MAX, D=NN*KK, L=KK*(KK+1)/2,
       SIG=PARAM_sig_bytes(NULL), PUB=PARAM_cpk_bytes(NULL),
       BODY=96, COUNT=1024, GOOD=128, RUNS=9,
       // row i stores x[i..D-1] padded to a multiple of 16
       TRI=16*((D/16)*(D/16+1)*8+(D%16)*(D/16+1)) };
_Static_assert((MM==64||MM==80) && MM%16==0 && MM-L>=4, "MAYO-1/2 R3");
typedef unsigned char u8;
typedef struct { u8 row[MM], linear[KK][MM], triangle[TRI]; } Cache;
typedef struct { u8 msg[BODY],sig[SIG]; } Packet;
typedef struct {
    alignas(64) uint64_t lambda[NN*MM/16+MAYO_MVEC_SLACK];
    u8 s[D+16], t[MM];
} Query;
static alignas(64) pk_t epk;
static u8 pk[PUB];
static Cache direct, mixed;
static Packet frames[COUNT], good[GOOD], changed[GOOD];
static size_t off[D];
static double us(void) {
    struct timespec t; CHECK(clock_gettime(CLOCK_MONOTONIC,&t)==0);
    return 1e6*t.tv_sec+t.tv_nsec*1e-3;
}
#if defined(__x86_64__)
#include "../../src/x86/mayo.h"
#else
static inline u8 fold(uint16x8_t x) {
    uint16x4_t v=veor_u16(vget_low_u16(x),vget_high_u16(x));
    v=veor_u16(v,vext_u16(v,v,2)); v=veor_u16(v,vext_u16(v,v,1));
    unsigned q=vget_lane_u16(v,0), hi=q>>4;
    return (q^hi^(hi<<1))&15;
}
static inline uint16x8_t prod(uint8x8_t a,uint8x8_t b) {
    return vreinterpretq_u16_p16(vmull_p8(vreinterpret_p8_u8(a),vreinterpret_p8_u8(b)));
}
static inline u8 dot_packed(const u8 *a,const u8 *w) {
    uint16x8_t v=vdupq_n_u16(0);
    for(int h=0;h<MM;h+=16) {
        uint8x8_t p=vld1_u8(a+h/2);
        uint8x8x2_t z=vld2_u8(w+h);
        v=veorq_u16(v,prod(vand_u8(p,vdup_n_u8(15)),z.val[0]));
        v=veorq_u16(v,prod(vshr_n_u8(p,4),z.val[1]));
    }
    return fold(v);
}
#endif
static inline u8 nibble(const u8 *s,int j) {return (s[j/2]>>(4*(j%2)))&15;}
static inline void put(Cache *c,int i,int j,int a,int b,u8 val) {
    int x=i*NN+a, y=j*NN+b;
    c->triangle[off[x]+(y-x)]=val;
    // The mirrored row begins at i*NN+b. Its column is j*NN+a.
    if(i!=j) c->triangle[off[i*NN+b]+(j-i)*NN+a-b]=val;
}
// Independent oracle: row-major padded upper triangle, using absolute (r,s).
// Include cases inside the allocation but in the wrong row, invisible to ASan.
static void check_layout(void) {
    Cache *z=calloc(1,sizeof(Cache)); CHECK(z);
    size_t checked=0;
    for(int i=0;i<KK;i++) for(int j=i;j<KK;j++)
      for(int a=0;a<NN;a++) for(int b=a;b<NN;b++) {
        if(i!=j && a==b)continue;
        put(z,i,j,a,b,1);
        int r=i*NN+a, s=j*NN+b;
        size_t p=off[r]+(s-r);
        CHECK(r<=s && p<TRI && z->triangle[p]==1);
        z->triangle[p]=0; checked++;
        if(i!=j) {
            r=i*NN+b; s=j*NN+a;
            p=off[r]+(s-r);
            CHECK(r<=s && p<TRI && z->triangle[p]==1);
            z->triangle[p]=0; checked++;
        }
      }
    for(size_t j=0;j<TRI;j++) CHECK(!z->triangle[j]);
    printf("matrix layout: %zu individual writes checked\n",checked);
    free(z);
}
// A single exact linear combination of output equations. The last coordinate
// only shifts for our two parameter sets. For a random row use E_l^T w.
static __attribute__((noinline)) void setup(Cache *c,int deterministic) {
    memset(c,0,sizeof(*c));
    if(deterministic) c->row[MM-1]=1;
    else {
        arc4random_buf(c->row,MM);
        for(int i=0;i<MM;i++) c->row[i]&=15;
    }
    u8 w[MM]; memcpy(w,c->row,MM);
    for(int label=0;label<L;label++) {
        int j=whip_pos[2*label],i=whip_pos[2*label+1];
        CHECK(i<=j);
        if(i==0) memcpy(c->linear[j],w,MM);
        const u8 *p=(const u8 *)epk.p;
        for(int block=0;block<3;block++) {
            int first=block==2?VV:0, stop=block==2?NN:VV;
            for(int a=first;a<stop;a++) {
                for(int b=block==1?VV:a;b<(block==0?VV:NN);b++,p+=MM/2) {
                    if(i!=j && a==b) continue; // s_i^t P s_j + s_j^t P s_i
                    u8 val=deterministic?nibble(p,MM-1-label):dot_packed(p,w);
                    put(c,i,j,a,b,val);
                }
            }
        }
        u8 end=0;
        for(int a=0;a<F_TAIL_LEN;a++)end^=mul_f(f_tail[a],w[a]);
        memmove(w,w+1,MM-1); w[MM-1]=end;
    }
}
#if !defined(__x86_64__)
static inline u8 dot16(const u8 *a,const u8 *b,int n) {
    uint16x8_t acc=vdupq_n_u16(0);
    for(int i=0;i<n;i+=16) {
        acc=veorq_u16(acc,prod(vld1_u8(a+i),vld1_u8(b+i)));
        acc=veorq_u16(acc,prod(vld1_u8(a+i+8),vld1_u8(b+i+8)));
    }
    return fold(acc);
}
#endif
static u8 evaluate(const Cache *c,const Query *q) {
    u8 v[D+16]; memset(v+D,0,16);
    for(int i=0;i<D;i++) v[i]=dot16(c->triangle+off[i],q->s+i,D-i);
    u8 out=dot16(v,q->s,D);
    for(int i=0;i<KK;i++) {
        const u8 *p=(const u8 *)q->lambda;
        for(int j=0;j<NN;j++,p+=MM/2) v[j]=dot_packed(p,c->linear[i]);
        memset(v+NN,0,16);
        out^=dot16(v,q->s+i*NN,NN);
    }
    return out;
}
static void prepare(Query *q,const u8 *msg,size_t n,const u8 *sig) {
    u8 tmp[32+24],h[MM/2+32];
    shake256(tmp,32,msg,n);
    memcpy(tmp+32,sig+SIG-24,24);
    shake256(h,sizeof(h),tmp,sizeof(tmp));
    decode(h,q->t,MM); decode(sig,q->s,D); memset(q->s+D,0,16);
    derive_lambda(NULL,h+MM/2,q->lambda);
}
static int keep(const Cache *c,const Query *q) {
    return evaluate(c,q)==dot16(c->row,q->t,MM);
}
static void check_sample(const u8 *m,size_t n,const u8 *s,int expected) {
    CHECK((mayo_verify(NULL,m,n,s,pk)==MAYO_OK)==expected);
    CHECK((mayo_verify_epk(NULL,m,n,s,epk.p)==MAYO_OK)==expected);
    Query q;
    prepare(&q,m,n,s);
    u8 full[2*MM]={0};
    eval_public_map(NULL,q.s,epk.p,epk.p+P1_LIMBS_MAX,
                    epk.p+P1_LIMBS_MAX+P2_LIMBS_MAX,q.lambda,full);
    CHECK((memcmp(full,q.t,MM)==0)==expected);
    for(int r=0;r<2;r++) {
        Cache *c=r?&mixed:&direct;
        u8 value=0;
        for(int j=0;j<MM;j++)value^=mul_f(c->row[j],full[j]);
        CHECK(value==evaluate(c,&q));
        if(expected) CHECK(keep(c,&q));
    }
}
static void kat(FILE *fp) {
    u8 sm[3300+SIG];
    for(int k=1;k<=100;k++) {
        int n=k*33;
        CHECK(fread(pk,1,PUB,fp)==PUB && fread(sm,1,n+SIG,fp)==n+SIG);
        CHECK(mayo_expand_pk(NULL,pk,epk.p)==MAYO_OK);
        setup(&direct,1); setup(&mixed,0);
        check_sample(sm+SIG,n,sm,1);
        sm[SIG]^=1;
        check_sample(sm+SIG,n,sm,0);
    }
    CHECK(fgetc(fp)==EOF && !ferror(fp));
    puts("KAT 100 valid, 100 message changes, 400 projected output comparisons passed");
}
static int cmp(const void *a,const void *b) {double x=*(const double*)a,y=*(const double*)b;return (x>y)-(x<y);}
static double med(double *v){qsort(v,RUNS,sizeof(*v),cmp);return v[RUNS/2];}
static void bench_setup(void){
    double v[RUNS];
    for(int d=0;d<3;d++){
        for(int r=0;r<RUNS;r++){
            double t=us();
            for(int i=0;i<16;i++){
                if(d==0) CHECK(mayo_expand_pk(NULL,pk,epk.p)==MAYO_OK);
                if(d==1) setup(&direct,1);
                if(d==2) setup(&mixed,0);
            }
            v[r]=(us()-t)/16;
        }
        printf("%s_us %.4f\n",(const char*[]){"expand","det_setup","random_setup"}[d],med(v));
    }
}
static void bench_scan(int kind) {
    double v[4][RUNS];
    int calls[4]={0};
    for(int r=0;r<RUNS;r++) for(int z=0;z<4;z++) {
        int d=(r+z)%4; calls[d]=0;
        int accept=0;
        double t=us();
        for(int i=0;i<COUNT;i++) {
            Packet *f=kind==0?&frames[i]:kind==1?&good[i%GOOD]:&changed[i%GOOD];
            if(d>=2) {
                Query q;
                prepare(&q,f->msg,BODY,f->sig);
                if(!keep(d==2?&direct:&mixed,&q)) continue;
            }
            calls[d]++;
            int ret=d==0?mayo_verify(NULL,f->msg,BODY,f->sig,pk)
                        :mayo_verify_epk(NULL,f->msg,BODY,f->sig,epk.p);
            accept+=(ret==MAYO_OK);
        }
        v[d][r]=(us()-t)/COUNT;
        CHECK(accept==(kind==1?COUNT:0));
    }
    for(int d=0;d<4;d++) printf("%s_%s_us %.4f  full_calls %d/%d\n",(const char*[]){"invalid","valid","changed"}[kind],
        (const char*[]){"compact","expanded","deterministic","random"}[d],med(v[d]),calls[d],COUNT);
}
int main(int argc,char **argv){
    CHECK(argc==2);
    int offset=0;
    for(int i=0;i<D;i++){off[i]=offset;offset+=(D-i+15)&~15;}
    CHECK(offset==TRI);
    check_layout();
    printf("%s R3  pk=%d sig=%d epk_alloc=%zu filter_bytes=%zu\n",PARAM_name(NULL),PUB,SIG,sizeof(epk),sizeof(Cache));
    FILE *fp=fopen(argv[1],"rb");CHECK(fp!=NULL);kat(fp);fclose(fp);
    u8 sk[24];
    CHECK(mayo_keypair(NULL,pk,sk)==MAYO_OK);
    CHECK(mayo_expand_pk(NULL,pk,epk.p)==MAYO_OK);
    arc4random_buf(frames,sizeof(frames));
    arc4random_buf(good,sizeof(good));
    for(int i=0;i<GOOD;i++){
        size_t len=0;
        CHECK(mayo_sign_signature(NULL,good[i].sig,&len,good[i].msg,BODY,sk)==MAYO_OK && len==SIG);
    }
    mayo_secure_clear(sk,sizeof(sk));
    bench_setup();
    for(int i=0;i<GOOD;i++) {
        check_sample(good[i].msg,BODY,good[i].sig,1);
        changed[i]=good[i]; changed[i].msg[0]^=1;
        check_sample(changed[i].msg,BODY,changed[i].sig,0);
    }
    for(int i=0;i<COUNT;i++) check_sample(frames[i].msg,BODY,frames[i].sig,0);
    bench_scan(0); bench_scan(1); bench_scan(2);
    return 0;
}
