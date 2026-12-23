// Defensive UOV R3 policy comparison. Matched 96 B frames. No socket operations.
#include "../../src/uov/policy.h"
enum { ROUNDS=9, B=64, REPS=16 };
static pk_t key;
static Frame f[B], ok[B],bad[B],changed[B];
static Row deterministic[T],secret[T];
static int cutoff;
static void scan(const char *label,int n,uint64_t expected) {
    double times[5][ROUNDS]; Stats counts[5]={0};
    for(int r=0;r<ROUNDS;r++) for(int j=0;j<5;j++) {
        int method=(r+j)%5;
        int reps=REPS*(n>=16?1:8);
        uint64_t start=ns();
        for(int a=0;a<reps;a++) {
            Stats stat={0};
            uint64_t got=decide(f,n,method,method==SIMD?deterministic:secret,
                    method==FULL?0:method>=ADAPT?1:T,cutoff,resolved,&key,&stat);
            check(got==expected);
            counts[method]=stat;
        }
        times[method][r]=(ns()-start)/(1000.0*reps);
    }
    for(int m=0;m<5;m++){
        qsort(times[m],ROUNDS,sizeof(double),cmpdouble);
        Stats s=counts[m];
        printf("%s,%d,%s,%.4f,%.4f,%llu,%llu,%llu,%llu\n",label,n,names[m],times[m][4],
               times[m][4]/n,s.rows,s.builds,s.confirms,s.switches);
    }
}
int main(void) {
    init(); static sk_t sk; cpk_t cpk;
    check(!crypto_sign_keypair((byte*)&cpk,(byte*)&sk));
    check(!expand_pk(&key,&cpk));
    check(RAND_bytes((byte*)bad,sizeof bad)==1);
    for(int i=0;i<B;i++) {
        unsigned long long len=0;
        ok[i]=bad[i]; check(!crypto_sign_signature(ok[i].sig,&len,ok[i].msg,BODY,(byte*)&sk)&&len==135);
        changed[i]=ok[i]; changed[i].msg[0]^=1;
        check(full(&key,ok+i)&&!full(&key,bad+i)&&!full(&key,changed+i));
    }
    OPENSSL_cleanse(&sk,sizeof sk);
    Costs t=calibrate(&key,ok); cutoff=t.cutoff;
    fprintf(stderr,"F_us=%.5f B_us=%.5f L_us=%.5f cutoff=%d\n",t.full_us,t.build_us,t.test_us,cutoff);
    for(int j=0;j<T;j++) {build(deterministic+j,&key,j);build(secret+j,&key,-1);}
    // Epoch changes, rebuild exhaustion, and position 63 are tested separately.
    Gate g={0}; Stats stats={0}; int budget=1;
    memcpy(f,bad,sizeof f); f[63]=ok[63];
    for(int epoch=1;epoch<=3;epoch++){
        uint64_t mask=epoch_decide(f,B,ADAPT,&g,epoch,&budget,cutoff,resolved,&key,&stats);
        check(mask==(UINT64_C(1)<<63));
        if(epoch==1) check(g.epoch==1 && stats.refresh==1);
        if(epoch==2) {check(g.epoch==1 && stats.fallback==1); budget=1;}
        if(epoch==3) check(g.epoch==3 && stats.refresh==2);
    }
    // All-legal groups provide exact candidate counts on both sides of the cutoff.
    for(int c=1;c<=64;c++){
        Stats s={0};
        uint64_t mask=decide(ok,c,ADAPT,secret,1,cutoff,resolved,&key,&s);
        check(mask==(UINT64_MAX>>(64-c)));
        check(s.confirms==(unsigned)c && s.builds==(c<=cutoff?0:1));
    }
    fprintf(stderr,"Epoch changes, uncached fallback, 1..64 candidate transitions, bit 63 OK\n");
    puts("input,group,policy,us_group,us_packet,row_checks,new_rows,full_calls,threshold_switches");
    memcpy(f,bad,sizeof f); scan("random",64,0);
    memcpy(f,changed,sizeof f); scan("changed",64,0);
    memcpy(f,bad,sizeof f); f[0]=ok[0]; scan("sparse",64,1);
    memcpy(f,ok,sizeof f);
    for(int n=1;n<=64;n*=2) scan("valid",n,UINT64_MAX>>(64-n));
    OPENSSL_cleanse(secret,sizeof secret); OPENSSL_cleanse(&g,sizeof g);
}
