// Public test directory. All multibyte fields on the wire are big endian.
#pragma once
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <sys/stat.h>
#include <pthread.h>
#include <arpa/inet.h>
#include <openssl/rand.h>
#include <openssl/evp.h>
#include "api.h"
#include "ov.h"
enum { BODY=96, MAXKEY=100000 };
typedef uint8_t byte;
typedef struct { byte msg[BODY], sig[CRYPTO_BYTES]; } Frame;
typedef struct { Frame signed_request; cpk_t key; } Record;
_Static_assert(sizeof(Frame)==231 && sizeof(cpk_t)==46591 && sizeof(Record)==46822,"UOV R3 Ip pkc only");
#define check(x) do {if(!(x)){fprintf(stderr,"check failed %s at %s:%d\n",#x,__FILE__,__LINE__);exit(1);}}while(0)
static inline uint64_t ns(void) {
    struct timespec t; check(!clock_gettime(CLOCK_MONOTONIC,&t));
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}
static inline void put32(byte *b,uint32_t value) {value=htonl(value); memcpy(b,&value,4);}
static inline unsigned get32(const byte *b) {uint32_t v;memcpy(&v,b,4);return ntohl(v);}
static inline int full(const pk_t *epk,const Frame *f) {
    return ov_verify(f->msg,BODY,f->sig,epk)==0;
}
