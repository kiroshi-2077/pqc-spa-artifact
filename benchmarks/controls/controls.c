// Offline verification baselines, no protocol parsing and no networking.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/x509.h>
#include "falcon.h"

enum { BODY=96, VECTORS=128, CALLS=1024, ROUNDS=9, MAX_PROOF=2420, LOGN=9 };
enum algo { ML, ED, MAC, FAL };
enum corpus { VALID, CHANGED, RANDOM_SIG, CASES };
static const char *names[]={"ML-DSA-44", "ED25519", "HMAC-SHA256", "Falcon-512-padded"};
static const char *cases[]={"valid","changed_message","random_proof"};
typedef unsigned char byte;
typedef struct { byte message[BODY], changed[BODY], good[MAX_PROOF], random[MAX_PROOF]; } Sample;
static Sample sample[VECTORS];
static byte fpk[FALCON_PUBKEY_SIZE(LOGN)], fworkspace[FALCON_TMPSIZE_VERIFY(LOGN)];
static byte shared[32];
static EVP_MAC_CTX *macctx;
static EVP_PKEY *pub;
static EVP_MD_CTX *md;
static size_t pk_len, sig_len;
#define CHECK(x) do {if (!(x)) {fprintf(stderr,"line %d: %s\n",__LINE__,#x); ERR_print_errors_fp(stderr);exit(EXIT_FAILURE);}} while(0)

static void get_tag(const byte *msg,byte *tag) {
    size_t len=0;
    CHECK(EVP_MAC_init(macctx,shared,sizeof(shared),NULL)==1);
    CHECK(EVP_MAC_update(macctx,msg,BODY)==1);
    CHECK(EVP_MAC_final(macctx,tag,&len,32)==1 && len==32);
}

static void setup(enum algo alg) {
    if(alg==FAL) {
        shake256_context rng;
        byte sk[FALCON_PRIVKEY_SIZE(LOGN)], kt[FALCON_TMPSIZE_KEYGEN(LOGN)];
        byte st[FALCON_TMPSIZE_SIGNDYN(LOGN)];
        pk_len=sizeof(fpk);
        sig_len=FALCON_SIG_PADDED_SIZE(LOGN);
        CHECK(sig_len<=MAX_PROOF);
        CHECK(shake256_init_prng_from_system(&rng)==0);
        CHECK(falcon_keygen_make(&rng,LOGN,sk,sizeof(sk),fpk,sizeof(fpk),kt,sizeof(kt))==0);
        for(int i=0;i<VECTORS;i++) {
            size_t len=sig_len;
            CHECK(falcon_sign_dyn(&rng,sample[i].good,&len,FALCON_SIG_PADDED,sk,sizeof(sk),
                                 sample[i].message,BODY,st,sizeof(st))==0 && len==sig_len);
        }
        OPENSSL_cleanse(sk,sizeof(sk)); OPENSSL_cleanse(st,sizeof(st));
        OPENSSL_cleanse(kt,sizeof(kt)); OPENSSL_cleanse(&rng,sizeof(rng));
    } else if (alg==MAC) {
        pk_len=0;
        sig_len=32;
        CHECK(RAND_bytes(shared,sizeof(shared))==1);
        EVP_MAC *impl=EVP_MAC_fetch(NULL,"HMAC",NULL); CHECK(impl);
        macctx=EVP_MAC_CTX_new(impl); CHECK(macctx);
        EVP_MAC_free(impl);
        char sha[]="SHA256";
        OSSL_PARAM params[]={ OSSL_PARAM_construct_utf8_string(OSSL_MAC_PARAM_DIGEST,sha,0),
                              OSSL_PARAM_construct_end() };
        CHECK(EVP_MAC_CTX_set_params(macctx,params)==1);
        for(int i=0;i<VECTORS;i++) get_tag(sample[i].message,sample[i].good);
    } else {
        EVP_PKEY *key=EVP_PKEY_Q_keygen(NULL,NULL,names[alg]); CHECK(key);
        // Decode just the SubjectPublicKeyInfo before timing.
        byte *der=NULL;
        int n=i2d_PUBKEY(key,&der); CHECK(n>0);
        const byte *p=der;
        pub=d2i_PUBKEY(NULL,&p,n); CHECK(pub && p==der+n);
        OPENSSL_free(der);
        if(alg==ML) CHECK(EVP_PKEY_get_octet_string_param(pub,OSSL_PKEY_PARAM_PUB_KEY,NULL,0,&pk_len)==1);
        else CHECK(EVP_PKEY_get_raw_public_key(pub,NULL,&pk_len)==1);
        int bytes=EVP_PKEY_get_size(key); CHECK(bytes>0 && bytes<=MAX_PROOF);
        sig_len=(size_t)bytes;
        md=EVP_MD_CTX_new(); CHECK(md);
        for(int i=0;i<VECTORS;i++) {
            size_t len=sig_len;
            CHECK(EVP_DigestSignInit_ex(md,NULL,NULL,NULL,NULL,key,NULL)==1);
            CHECK(EVP_DigestSign(md,sample[i].good,&len,sample[i].message,BODY)==1 && len==sig_len);
        }
        EVP_PKEY_free(key);
    }
    for(int i=0;i<VECTORS;i++) CHECK(RAND_bytes(sample[i].random,(int)sig_len)==1);
}

static int verify(enum algo alg,enum corpus kind,int i) {
    const Sample *s=&sample[i];
    const byte *msg=kind==CHANGED ? s->changed : s->message;
    const byte *sig=kind==RANDOM_SIG ? s->random : s->good;
    switch(alg) {
    case FAL: {
        int status=falcon_verify(sig,sig_len,FALCON_SIG_PADDED,fpk,sizeof(fpk),
                                 msg,BODY,fworkspace,sizeof(fworkspace));
        CHECK(status==0 || status==FALCON_ERR_BADSIG || status==FALCON_ERR_FORMAT);
        return status==0;
    }
    case MAC: {
        byte tag[32]; get_tag(msg,tag);
        return CRYPTO_memcmp(tag,sig,32)==0;
    }
    default: {
        CHECK(EVP_DigestVerifyInit_ex(md,NULL,NULL,NULL,NULL,pub,NULL)==1);
        int status=EVP_DigestVerify(md,sig,sig_len,msg,BODY);
        CHECK(status==0 || status==1);
        if(status==0) ERR_clear_error();
        return status;
    }}
}

static double now_us(void) {
    struct timespec t; CHECK(clock_gettime(CLOCK_MONOTONIC,&t)==0);
    return t.tv_sec*1e6+t.tv_nsec*1e-3;
}
static int compare(const void *a,const void *b) {
    double x=*(const double*)a, y=*(const double*)b; return (x>y)-(x<y);
}
static void run(enum algo alg) {
    setup(alg);
    double timings[CASES][ROUNDS];
    for(int k=0;k<CASES;k++) {
        for(int i=0;i<VECTORS;i++) CHECK(verify(alg,k,i)==(k==VALID));
    }
    for(int r=0;r<ROUNDS;r++) {
        for(int j=0;j<CASES;j++) {
            enum corpus k=(j+r)%CASES;
            int accepted=0;
            double start=now_us();
            for(int i=0;i<CALLS;i++) accepted+=verify(alg,k,i%VECTORS);
            timings[k][r]=(now_us()-start)/CALLS;
            CHECK(accepted==(k==VALID ? CALLS : 0));
        }
    }
    for(int k=0;k<CASES;k++) {
        printf("%s,%zu,%zu,%zu,%zu,%s",names[alg],pk_len,alg==MAC?sizeof(shared):(size_t)0,
               sig_len,sig_len+BODY,cases[k]);
        for(int i=0;i<ROUNDS;i++) printf(",%.4f",timings[k][i]);
        qsort(timings[k],ROUNDS,sizeof(double),compare);
        printf(",%.4f\n",timings[k][ROUNDS/2]);
    }
    EVP_MD_CTX_free(md); md=NULL;
    EVP_PKEY_free(pub); pub=NULL;
    EVP_MAC_CTX_free(macctx); macctx=NULL;
    OPENSSL_cleanse(shared,sizeof(shared));
}
int main(void) {
    fprintf(stderr,"%s, %s\n",OpenSSL_version(OPENSSL_VERSION),__VERSION__);
    for(int i=0;i<VECTORS;i++) {
        CHECK(RAND_bytes(sample[i].message,BODY)==1);
        memcpy(sample[i].changed,sample[i].message,BODY);
        sample[i].changed[48]^=1;
    }
    puts("algorithm,pk_B,shared_B,proof_B,payload_B,scenario,r1_us,r2_us,r3_us,r4_us,r5_us,r6_us,r7_us,r8_us,r9_us,median_us");
    run(ML); run(FAL); run(ED); run(MAC);
    return EXIT_SUCCESS;
}
