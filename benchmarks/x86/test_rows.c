#include "../../src/uov/neon.h"
static pk_t epk;
static sk_t sk;
int main(void) {
    init();
    for(int k=0;k<64;k++) {
        cpk_t cp;
        check(!crypto_sign_keypair((byte*)&cp,(byte*)&sk));
        check(!expand_pk(&epk,&cp));
        Frame f; unsigned long long n;
        check(RAND_bytes(f.msg,BODY)==1);
        check(!crypto_sign_signature(f.sig,&n,f.msg,BODY,(byte*)&sk) && n==CRYPTO_BYTES);
        for(int kind=0;kind<3;kind++) {
            if(kind==1) f.msg[0]^=1;
            if(kind==2) check(RAND_bytes(f.sig,CRYPTO_BYTES)==1);
            check(full(&epk,&f)==(kind==0));
            byte z[M],y[M];
            target(y,f.msg,BODY,f.sig);
            ov_publicmap(z,epk.pk,f.sig);
            check((!memcmp(z,y,M))==(kind==0));
            Row row;
            for(int i=0;i<M+T;i++){
                build(&row,&epk,i<M?i:-1);
                byte p=0;
                for(int j=0;j<M;j++)p^=mul(row.r[j],z[j]);
                check(p==evaluate(&row,f.sig) && p==dot45(row.r,z));
                if(kind==0) check(p==dot45(row.r,y));
            }
        }
        OPENSSL_cleanse(&sk,sizeof(sk));
    }
    puts("64 UOV Ip-pkc keys x 3 cases x (45 direct + 8 projected) = 10176 row checks OK");
}
