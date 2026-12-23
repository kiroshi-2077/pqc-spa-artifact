// Reuses the public verification kernel in ../../benchmarks/classic/bench.c.
// This version has no mutable global key and accepts an expanded Ip_pkc key.
#pragma once
#include "frames.h"
#if !defined(__x86_64__)
#include <arm_neon.h>
#endif
enum {X=119,M=45,V=X-M,D=X*(X+1)/2,PAD=8064,T=8};
typedef struct { byte coeff[PAD], r[M]; } Row;
static byte reduction[256];
static unsigned map[D];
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
    check(off==PAD);
    for(int i=0;i<V;i++) for(int j=i;j<V;j++) map[c++]=start[i]+j-i;
    for(int i=0;i<V;i++) for(int j=V;j<X;j++) map[c++]=start[i]+j-i;
    for(int i=V;i<X;i++) for(int j=i;j<X;j++) map[c++]=start[i]+j-i;
    check(c==D);
}
#if defined(__x86_64__)
#include "../x86/uov.h"
#else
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
#endif
static void build(Row *row,const pk_t *key,int plain_index) {
    const byte *pk=key->pk;
    memset(row,0,sizeof(*row));
    if(plain_index<0) {
        check(RAND_priv_bytes(row->r,M)==1);
        for(unsigned j=0;j<D;j++) row->coeff[map[j]]=dot45(pk+j*M,row->r);
    } else {
        row->r[plain_index]=1;
        for(unsigned j=0;j<D;j++) row->coeff[map[j]]=pk[j*M+plain_index];
    }
}
#if !defined(__x86_64__)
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
#endif
static void target(byte *y,const byte *msg,size_t len,const byte *sig) {
    EVP_MD_CTX *ctx=EVP_MD_CTX_new();
    check(ctx && EVP_DigestInit_ex(ctx,EVP_shake256(),NULL)==1);
    check(EVP_DigestUpdate(ctx,msg,len)==1 && EVP_DigestUpdate(ctx,sig+X,16)==1);
    check(EVP_DigestFinalXOF(ctx,y,M)==1);
    EVP_MD_CTX_free(ctx);
}
