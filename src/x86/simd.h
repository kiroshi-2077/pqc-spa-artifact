// GFNI: AES-field multiplication for UOV and unreduced 4-bit products for MAYO.
#pragma once
#include <immintrin.h>
#include <stdint.h>
static inline __m128i load16(const uint8_t *p) {
    return _mm_loadu_si128((const __m128i *)p);
}
static inline __m128i product16(const uint8_t *x,const uint8_t *y) {
    return _mm_gf2p8mul_epi8(load16(x),load16(y));
}
static inline uint8_t xor16(__m128i a) {
    a=_mm_xor_si128(a,_mm_srli_si128(a,8));
    a=_mm_xor_si128(a,_mm_srli_si128(a,4));
    a=_mm_xor_si128(a,_mm_srli_si128(a,2));
    a=_mm_xor_si128(a,_mm_srli_si128(a,1));
    return (uint8_t)_mm_cvtsi128_si32(a);
}
// Both arrays have zero padding on at least one side to the next 16-byte boundary.
static inline uint8_t aligned_dot(const uint8_t *x,const uint8_t *y,int n) {
    __m128i a=_mm_setzero_si128();
    for(int j=0;j<n;j+=16) a=_mm_xor_si128(a,product16(x+j,y+j));
    return xor16(a);
}
