#pragma once
#include "simd.h"
static inline byte dot45(const byte *x,const byte *y) {
    // Exactly 45 bytes per coefficient column. Mask the 3 repeated positions.
    __m128i last=product16(x+29,y+29);
    last=_mm_srli_si128(last,3);
    return xor16(_mm_xor_si128(last,_mm_xor_si128(product16(x,y),product16(x+16,y+16))));
}
static byte evaluate(const Row *row,const byte *signature) {
    byte x[144]={0},cx[128]={0};
    memcpy(x,signature,X);
    const byte *p=row->coeff;
    for(int i=0;i<X;i++) {
        cx[i]=aligned_dot(p,x+i,X-i);
        p+=(X-i+15)&~15;
    }
    return aligned_dot(x,cx,128);
}
