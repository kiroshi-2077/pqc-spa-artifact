// Offline correctness and timing harness. No network inputs or production keys.
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "api.h"
#include "rng.h"
#include "symmetric.h"

enum { SIZE = 96, FRAMES = 128, REPEATS = 9 };
typedef uint8_t byte;
typedef struct { byte wire[CRYPTO_BYTES + SIZE]; } packet;
static packet good[FRAMES], random_bad[FRAMES], changed[FRAMES];
static expanded_PK expanded;
static byte pk[CRYPTO_PUBLICKEYBYTES];
static volatile int keep;
#define REQUIRE(a) do { if (!(a)) { fprintf(stderr, "failed %s at %d\n", #a, __LINE__); exit(1); } } while(0)

int screened_verify(const expanded_PK *, const byte *, const byte *, unsigned *);
static double now(void) {
    struct timespec ts;
    REQUIRE(clock_gettime(CLOCK_MONOTONIC, &ts) == 0);
    return ts.tv_sec * 1e6 + ts.tv_nsec * 1e-3;
}
static int cmp(const void *x, const void *y) {
    double a = *(const double *)x, b = *(const double *)y;
    return (a > b) - (a < b);
}
static double median(double *times) {
    qsort(times, REPEATS, sizeof(*times), cmp);
    return times[REPEATS/2];
}
static int accepted(int method, const byte *sm, size_t msglen, unsigned *calls) {
    if (!method) {
        byte m[3300];
        unsigned long long n = 0;
        ++*calls;
        return crypto_sign_open(m, &n, sm, msglen+CRYPTO_BYTES, pk) == 0 && n == msglen;
    }
    byte digest[BYTES_DIGEST];
    shake256(digest, BYTES_DIGEST, sm+CRYPTO_BYTES, msglen);
    if (method == 1) {
        ++*calls;
        return SNOVA_NAMESPACE(verify)(&expanded, sm, digest, BYTES_DIGEST) == 0;
    }
    return screened_verify(&expanded, sm, digest, calls) == 0;
}
static void check(FILE *fp) {
    byte sm[3300 + CRYPTO_BYTES];
    unsigned calls = 0;
    for (int i = 1; i <= 100; ++i) {
        const size_t mlen = 33*i, n = mlen + CRYPTO_BYTES;
        REQUIRE(fread(pk, 1, sizeof(pk), fp) == sizeof(pk));
        REQUIRE(fread(sm, 1, n, fp) == n);
        REQUIRE(SNOVA_NAMESPACE(pk_expand)(&expanded, pk) == 0);
        for (int method = 0; method < 3; ++method) {
            REQUIRE(accepted(method, sm, mlen, &calls));
            sm[CRYPTO_BYTES] ^= 1;
            REQUIRE(!accepted(method, sm, mlen, &calls));
            sm[CRYPTO_BYTES] ^= 1;
            sm[0] ^= 1;
            REQUIRE(!accepted(method, sm, mlen, &calls));
            sm[0] ^= 1;
        }
    }
    REQUIRE(fgetc(fp) == EOF && !ferror(fp));
}
static void prepare(void) {
    // Deterministic test-only DRBG from the official KAT distribution.
    byte seed[48], sk[CRYPTO_SECRETKEYBYTES], msg[SIZE];
    for (int i = 0; i < 48; ++i) seed[i] = (byte)(123+i);
    randombytes_init(seed, NULL, 256);
    REQUIRE(crypto_sign_keypair(pk, sk)==0);
    REQUIRE(SNOVA_NAMESPACE(pk_expand)(&expanded, pk) == 0);
    for (int i = 0; i < FRAMES; i++) {
        unsigned long long n = 0;
        REQUIRE(randombytes(msg, sizeof(msg))==0);
        REQUIRE(crypto_sign(good[i].wire, &n, msg, SIZE, sk)==0 && n == sizeof(packet));
        REQUIRE(randombytes(random_bad[i].wire, CRYPTO_BYTES)==0);
        memcpy(random_bad[i].wire+CRYPTO_BYTES, msg, SIZE);
        changed[i]=good[i]; changed[i].wire[CRYPTO_BYTES]^=1;
    }
}
static void timing(packet *p, int expect) {
    double times[3][REPEATS];
    unsigned calls[3] = {0};
    for (int round=0; round<REPEATS; round++) {
        for (int j=0; j<3; j++) {
            int mode=(j+round)%3;
            double t=now();
            for (int i=0; i<FRAMES; i++)
                REQUIRE(accepted(mode,p[i].wire,SIZE,&calls[mode]) == expect);
            times[mode][round]=(now()-t)/FRAMES;
        }
    }
    printf("%s api_us=%.4f expanded_us=%.4f screened_then_full_us=%.4f original_calls_after_screen=%u/%d\n",
           expect ? "valid" : (p==changed?"changed":"random_invalid"), median(times[0]), median(times[1]), median(times[2]),
           calls[2], FRAMES*REPEATS);
}
int main(void) {
    printf("%s pk=%d signature=%d expanded_pk=%zu first_block_GF16=%d total_GF16=%d\n",
           CRYPTO_ALGNAME,CRYPTO_PUBLICKEYBYTES,CRYPTO_BYTES,sizeof(expanded),SNOVA_lr,GF16_HASH);
    FILE *fp=fopen("kat.bin","rb"); REQUIRE(fp);
    check(fp); fclose(fp);
    puts("KAT: official 100 valid and 200 changed inputs matched all three paths");
    prepare();
    double times[REPEATS];
    for(int i=0;i<REPEATS;i++) {
        double t=now();
        for(int k=0;k<32;k++) {
            REQUIRE(SNOVA_NAMESPACE(pk_expand)(&expanded,pk)==0);
            keep+=expanded.P[k];
        }
        times[i]=(now()-t)/32;
    }
    printf("expand_us=%.4f frames=%d rounds=%d message=%d\n",median(times),FRAMES,REPEATS,SIZE);
    timing(random_bad,0); timing(good,1); timing(changed,0);
}
