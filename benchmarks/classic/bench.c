// Offline functional and performance experiment. No sockets or production keys.
// Link only to the unmodified UOV Round 3 Ip classic NEON submission.
#include <arm_neon.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include "api.h"
#include "ov.h"

typedef uint8_t byte;
enum { X=119, M=45, V=X-M, D=X*(X+1)/2, T=8, PAD=8064,
       BODY=96, N=8192, GOOD=16, SAMPLES=9 };
_Static_assert(CRYPTO_BYTES==135 && CRYPTO_PUBLICKEYBYTES==D*M, "UOV-Ip R3 only");
#define require(x) do { if (!(x)) {fprintf(stderr, "failed: %s, line %d\n",#x,__LINE__);exit(1);} } while(0)
typedef struct { byte coeff[PAD], r[M]; } Row;
typedef struct { byte body[BODY], sig[CRYPTO_BYTES]; } Frame;
static Row rows[T], plain[T], registered[100];
static byte hot[D*M], registry[100][D*M], reduction[256];
static byte *pk=hot;
static unsigned map[D];
static Frame batch[N], valid[GOOD];
static volatile uint64_t observed;

static void random_fill(void *buf, size_t size) { require(RAND_bytes(buf,(int)size)==1); }
static double now(void) {
    struct timespec ts;
    require(clock_gettime(CLOCK_MONOTONIC, &ts)==0);
    return ts.tv_sec*1e6 + ts.tv_nsec*1e-3;
}
static int compare_doubles(const void *a,const void *b) {
    double x=*(const double *)a,y=*(const double *)b;
    return (x>y)-(x<y);
}
static double median(double *s) {
    qsort(s,SAMPLES,sizeof(*s),compare_doubles);
    return s[SAMPLES/2];
}
static byte mul(byte x,byte y) {
    byte z=0;
    for (int i=0;i<8;i++) {
        if(y&1) z^=x;
        y>>=1;
        x=(byte)((x<<1)^((x>>7)*0x1b));
    }
    return z;
}
// Map P1, P2, P3 from the submission's wire layout to a padded upper triangle.
static void init(void) {
    for (int a=0;a<256;a++) reduction[a]=mul(a,0x1b);
    unsigned start[X], off=0,c=0;
    for(int i=0;i<X;i++){ start[i]=off; off+=(X-i+15)&~15; }
    require(off==PAD);
    for(int i=0;i<V;i++) for(int j=i;j<V;j++) map[c++]=start[i]+j-i;
    for(int i=0;i<V;i++) for(int j=V;j<X;j++) map[c++]=start[i]+j-i;
    for(int i=V;i<X;i++) for(int j=i;j<X;j++) map[c++]=start[i]+j-i;
    require(c==D);
}
// Polynomial multiply, XOR over 16 lanes, reduce modulo 0x11b only at the end.
static inline uint16x8_t products(uint8x16_t a,uint8x16_t b) {
    poly8x16_t x=vreinterpretq_p8_u8(a), y=vreinterpretq_p8_u8(b);
    return veorq_u16(vreinterpretq_u16_p16(vmull_p8(vget_low_p8(x),vget_low_p8(y))),
                     vreinterpretq_u16_p16(vmull_high_p8(x,y)));
}
static inline byte fold(uint16x8_t a) {
    uint16x4_t h=veor_u16(vget_low_u16(a),vget_high_u16(a));
    h=veor_u16(h,vext_u16(h,h,2)); h=veor_u16(h,vext_u16(h,h,1));
    unsigned w=vget_lane_u16(h,0);
    return (byte)w ^ reduction[w>>8];
}
static inline byte dot45(const byte *x,const byte *y) {
    byte a[16]={0}, b[16]={0};
    memcpy(a,x+32,13); memcpy(b,y+32,13);
    return fold(veorq_u16(products(vld1q_u8(a),vld1q_u8(b)),
                veorq_u16(products(vld1q_u8(x),vld1q_u8(y)),
                          products(vld1q_u8(x+16),vld1q_u8(y+16)))));
}
static void build(Row *row,int plain_index) {
    memset(row,0,sizeof(*row));
    if(plain_index<0) {
        random_fill(row->r,M);
        for(unsigned j=0;j<D;j++) row->coeff[map[j]]=dot45(pk+j*M,row->r);
    } else {
        row->r[plain_index]=1;
        for(unsigned j=0;j<D;j++) row->coeff[map[j]]=pk[j*M+plain_index];
    }
}
// Evaluate s^T C s, with C the upper triangle for a single (possibly mixed) equation.
static byte evaluate(const Row *row,const byte *signature) {
    byte x[144]={0}, cx[128]={0};
    memcpy(x,signature,X);
    const byte *p=row->coeff;
    for(int i=0;i<X;i++) {
        uint16x8_t a=vdupq_n_u16(0);
        for(int j=i;j<X;j+=16,p+=16)
            a=veorq_u16(a,products(vld1q_u8(p),vld1q_u8(x+j)));
        cx[i]=fold(a);
    }
    uint16x8_t a=vdupq_n_u16(0);
    for(int j=0;j<128;j+=16) a=veorq_u16(a,products(vld1q_u8(cx+j),vld1q_u8(x+j)));
    return fold(a);
}
static void target(byte *y,const byte *msg,size_t len,const byte *sig) {
    EVP_MD_CTX *ctx=EVP_MD_CTX_new();
    require(ctx && EVP_DigestInit_ex(ctx,EVP_shake256(),NULL)==1);
    require(EVP_DigestUpdate(ctx,msg,len)==1 && EVP_DigestUpdate(ctx,sig+X,16)==1);
    require(EVP_DigestFinalXOF(ctx,y,M)==1);
    EVP_MD_CTX_free(ctx);
}
static int passes(const Row *r,int t,const byte *msg,size_t len,const byte *sig) {
    byte y[M]; target(y,msg,len,sig);
    for(int j=0;j<t;j++) {
        byte rhs=r==plain ? y[j] : dot45(r[j].r,y);
        if(evaluate(r+j,sig)!=rhs) return 0;
    }
    return 1;
}
// Test every projected output, not just whether the final candidate bit agrees.
static void check_equations(const byte *msg,size_t len,const byte *sig,int expect) {
    byte y[M], p[M];
    target(y,msg,len,sig);
    ov_publicmap(p,pk,sig);
    require((memcmp(y,p,M)==0)==expect);
    require((crypto_sign_verify(sig,CRYPTO_BYTES,msg,len,pk)==0)==expect);
    for(int j=0;j<T;j++) {
        byte ref=0;
        for(int k=0;k<M;k++) ref^=mul(p[k],rows[j].r[k]);
        require(ref==evaluate(rows+j,sig));
        require(ref==dot45(rows[j].r,p));
    }
    if(expect) require(passes(rows,T,msg,len,sig));
}
static void check_vectors(FILE *fp) {
    byte sm[3300+CRYPTO_BYTES];
    for(int i=1;i<=100;i++) {
        size_t len=33*i, total=len+CRYPTO_BYTES;
        pk=registry[i-1];
        require(fread(pk,1,D*M,fp)==D*M);
        require(fread(sm,1,total,fp)==total);
        for(int j=0;j<T;j++) build(rows+j,-1);
        check_equations(sm,len,sm+len,1);
        sm[0]^=1;
        check_equations(sm,len,sm+len,0);
        sm[0]^=1; sm[len+i%X]^=1;
        check_equations(sm,len,sm+len,0);
    }
    require(fgetc(fp)==EOF && !ferror(fp));
    pk=hot;
    puts("KAT: 100 reference signatures, 200 negative checks, 2400 scalar-vs-NEON projected values OK");
}
static void setup_frames(void) {
    static byte sk[CRYPTO_SECRETKEYBYTES];
    require(crypto_sign_keypair(pk,sk)==0);
    for(int j=0;j<T;j++) { build(rows+j,-1); build(plain+j,j); }
    random_fill(batch,sizeof(batch));
    for(int i=0;i<N;i++) {
        byte *b=batch[i].body;
        memcpy(b,"SPA-R3.1",8);
        memset(b+8,1,16);  // dummy server ID
        memset(b+24,2,8);  // local key selector
        memset(b+32,3,8);  // dummy action
        memset(b+40,4,8);  // frozen time
        // Remaining 16 + 32 bytes are a nonce and connection binding placeholder.
    }
    for(int i=0;i<GOOD;i++) {
        unsigned long long n=0;
        valid[i]=batch[i];
        require(crypto_sign_signature(valid[i].sig,&n,valid[i].body,BODY,sk)==0);
        require(n==CRYPTO_BYTES);
        check_equations(valid[i].body,BODY,valid[i].sig,1);
    }
    OPENSSL_cleanse(sk,sizeof(sk));
}
static int verify(const Frame *f) {
    return crypto_sign_verify(f->sig,CRYPTO_BYTES,f->body,BODY,pk)==0;
}
static int filter(const Row *r,int t,const Frame *f) {
    return passes(r,t,f->body,BODY,f->sig);
}
static void test_mixed(void) {
    int found=0, direct=0;
    for(int i=0;i<N;i++) {
        int positive=(i%(N/GOOD)==0);
        const Frame *f=positive ? valid+i/(N/GOOD) : batch+i;
        int expected=verify(f);
        require(expected==positive);
        for(int t=1;t<=T;t++) {
            int a=filter(rows,t,f), b=filter(plain,t,f);
            require(!expected || (a && b));
            if(t==T) {
                found+=a;
                direct+=b;
                require((a && verify(f))==expected && (b && verify(f))==expected);
            }
        }
    }
    printf("Mixed %d frames, %d valid, projected/direct candidates %d/%d. All positions OK\n",N,GOOD,found,direct);
}
// Construct each table from scratch. Key generation, file I/O and signing are excluded.
static void timing_setup(int t,int direct) {
    double s[SAMPLES];
    Row *r=direct?plain:rows;
    int iters=128/t;
    for(int i=0;i<SAMPLES;i++) {
        double start=now();
        for(int k=0;k<iters;k++) {
            for(int j=0;j<t;j++) build(r+j,direct?j:-1);
            observed+=r[k%t].coeff[k%D];
        }
        s[i]=(now()-start)/iters;
    }
    printf("build_%s_%d_us %.4f\n",direct?"direct":"random",t,median(s));
}
static int confirmed(const Row *r,int t,const Frame *f,int *candidates) {
    if(t && !filter(r,t,f)) return 0;
    ++*candidates;
    return verify(f);
}
static void timing_scan(const char *name,const Row *r,int t,int good) {
    double s[SAMPLES];
    int candidates=0;
    for(int i=0;i<SAMPLES;i++) {
        int accepted=0; candidates=0;
        double start=now();
        for(int j=0;j<N;j++) {
            const Frame *f=good?valid+(j%GOOD):batch+j;
            accepted+=confirmed(r,t,f,&candidates);
        }
        s[i]=(now()-start)/N;
        observed+=accepted+candidates;
        require(accepted==(good?N:0));
    }
    printf("%s_us %.4f full_calls %d/%d\n",name,median(s),candidates,N);
}
// Each input group is frozen and already associated with one enrolled public key.
// Allocate one temporary row. Retain only the indices that passed every row so far.
// The 64-bit mask represents positions, not distinct messages.
static uint64_t lazy(const Frame *f,int n,int direct,const Row *gate,int *built,int *calls) {
    Row row;
    byte y[64][M];
    int pending[64], c=n;
    require(n>0 && n<=64);
    for(int i=0;i<n;i++) pending[i]=i;
    // An optional cached public equation is extra. It never replaces a random row.
    int first=gate?-1:0;
    for(int j=first;j<T && c;j++) {
        if(j>=0) {
            build(&row,direct?j:-1);
            ++*built;
        }
        int remaining=0;
        for(int a=0;a<c;a++) {
            int i=pending[a];
            if(j==first) target(y[i],f[i].body,BODY,f[i].sig);
            byte rhs=j<0 ? y[i][0] : direct ? y[i][j] : dot45(row.r,y[i]);
            if(evaluate(j<0 ? gate : &row,f[i].sig)==rhs) pending[remaining++]=i;
        }
        c=remaining;
    }
    uint64_t result=0;
    *calls+=c;
    for(int a=0;a<c;a++) {
        int i=pending[a];
        if(verify(f+i)) result|=UINT64_C(1)<<i;
    }
    return result;
}
static void timing_multikey(void) {
    Frame test[64];
    memcpy(test,batch,sizeof(test));
    test[0]=valid[0]; test[9]=valid[1]; test[63]=valid[0];
    uint64_t expected=UINT64_C(1)|(UINT64_C(1)<<9)|(UINT64_C(1)<<63);
    for(int d=0;d<=2;d++) {
        int b=0,c=0;
        require(lazy(test,64,d==1,d==2?plain:NULL,&b,&c)==expected && b==T && c>=3);
    }
    double setup=now();
    for(int k=0;k<100;k++) {pk=registry[k]; build(registered+k,0);}
    printf("gate_registration_us_per_key %.4f\n",(now()-setup)/100);
    puts("100 expanded public keys, all invalid, rebuilding on demand for each group");
    puts("packets/key full_us/pkt direct_us/pkt random_us/pkt hybrid_us/pkt random_rows/key hybrid_random_rows/key random_calls hybrid_calls");
    for(int n=1;n<=64;n*=2) {
        double times[4][SAMPLES];
        int built[4]={0}, calls[4]={0};
        for(int round=0;round<SAMPLES;round++) {
            for(int mode=0;mode<4;mode++) {
                int method=(mode+round)%4;
                double start=now();
                for(int k=0;k<100;k++) {
                    pk=registry[k];
                    Frame *f=batch+n*k;
                    if(!method) {
                        for(int i=0;i<n;i++) require(!verify(f+i));
                    } else {
                        const Row *gate=method==3?registered+k:NULL;
                        uint64_t result=lazy(f,n,method==1,gate,&built[method],&calls[method]);
                        require(!result);
                    }
                }
                times[method][round]=(now()-start)/(100*n);
            }
        }
        printf("%d %.4f %.4f %.4f %.4f %.4f %.4f %d %d\n",n,median(times[0]),median(times[1]),
               median(times[2]),median(times[3]),built[2]/(100.0*SAMPLES),
               built[3]/(100.0*SAMPLES),calls[2],calls[3]);
    }
    pk=hot;
}
// Inject a single signed request in one group. All other groups use the
// 99 different reference keys, with the same fixed-size request body format.
static void timing_sparse(void) {
    Frame saved=batch[0];
    batch[0]=valid[0];
    puts("100 public keys, exactly one valid packet");
    puts("packets/key full_us/batch hybrid_us/batch hybrid_rows/batch hybrid_calls/batch");
    for(int n=1;n<=64;n*=8) {
        int built=0,calls=0;
        double full[SAMPLES], hybrid[SAMPLES];
        for(int i=0;i<SAMPLES;i++) {
            double start=now();
            for(int k=0;k<100;k++) {
                pk=k?registry[k]:hot;
                for(int j=0;j<n;j++) require(verify(batch+k*n+j)==(!k && !j));
            }
            full[i]=now()-start;
            start=now();
            for(int k=0;k<100;k++) {
                pk=k?registry[k]:hot;
                const Row *gate=k?registered+k:plain;
                require(lazy(batch+k*n,n,0,gate,&built,&calls)==(uint64_t)!k);
            }
            hybrid[i]=now()-start;
        }
        printf("%d %.4f %.4f %.4f %.4f\n",n,median(full),median(hybrid),
               built/(double)SAMPLES,calls/(double)SAMPLES);
    }
    batch[0]=saved;
    pk=hot;
}
int main(int argc,char **argv) {
    require(argc==2);
    init();
    FILE *fp=fopen(argv[1],"rb"); require(fp!=NULL);
    check_vectors(fp); fclose(fp);
    setup_frames();
    test_mixed();
    printf("Library %s, message %d, signature %d, key %d, row %zu B\n",
           OpenSSL_version(OPENSSL_VERSION),BODY,CRYPTO_BYTES,CRYPTO_PUBLICKEYBYTES,sizeof(Row));
    timing_setup(1,1); timing_setup(T,1);
    timing_setup(1,0); timing_setup(2,0); timing_setup(T,0);
    timing_scan("invalid_full",NULL,0,0);
    timing_scan("invalid_direct8",plain,T,0);
    timing_scan("invalid_random1",rows,1,0);
    timing_scan("invalid_random2",rows,2,0);
    timing_scan("invalid_random8",rows,T,0);
    timing_scan("valid_full",NULL,0,1);
    timing_scan("valid_random8",rows,T,1);
    timing_multikey();
    timing_sparse();
    return 0;
}
