// No byte overflow: inputs are GF(16) elements, degree of a product <= 6.
// XOR may be reduced once at the end modulo X^4+X+1.
#pragma once
#include "simd.h"
static inline u8 reduce16(u8 z) {
    unsigned hi=z>>4;
    return (z^hi^(hi<<1))&15;
}
static inline u8 dot_packed(const u8 *a,const u8 *w) {
    __m128i acc=_mm_setzero_si128(),mask=_mm_set1_epi8(15);
    for(int i=0;i<MM;i+=16) {
        __m128i v=_mm_loadl_epi64((const __m128i*)(a+i/2));
        __m128i pairs=_mm_unpacklo_epi8(v,_mm_srli_epi16(v,4));
        acc=_mm_xor_si128(acc,_mm_gf2p8mul_epi8(_mm_and_si128(mask,pairs),load16(w+i)));
    }
    return reduce16(xor16(acc));
}
static inline u8 dot16(const u8 *a,const u8 *b,int n) {
    return reduce16(aligned_dot(a,b,n));
}
