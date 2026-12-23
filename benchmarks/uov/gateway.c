// Bounded local integration test. No configurable peer, listener or traffic rate.
// Connected loopback sockets on kernel-chosen ports, no external traffic or rule changes.
#include "../../src/uov/policy.h"
#include <sys/socket.h>
#include <sys/time.h>
#include <stdatomic.h>
#ifdef __linux__
#include <omp.h>
#else
#include <dispatch/dispatch.h>
#endif
enum { WIDTH=64, THREADS=4, CACHE=64, BURSTS=128, MAXN=100032 };
typedef struct {
    pk_t *cache; unsigned tag[CACHE]; Stats stats;
    uint64_t valid, replay;
} Shard;
typedef struct {
    unsigned id; int n; unsigned pos[WIDTH]; Frame data[WIDTH];
} Group;
typedef struct {
    Shard worker[THREADS]; Group group[WIDTH];
    int jobs, threads, mode, cutoff, cohort_test, slot; unsigned epoch;
    uint64_t time0[WIDTH], *latency;
    byte *accepted;
    atomic_int active, peak;
} Pool;
static Pool pool;
static const Record *keys;
static Frame *examples;
static Gate *gates;
static byte consumed[MAXKEY], random_sig[WIDTH*BURSTS][CRYPTO_BYTES];
static uint64_t latency[MAXN], positive[MAXN];
static byte decisions[MAXN];
static unsigned seen[MAXKEY];
// Grouped mode uses a separate 512-key fixture with four independent signed
// operations for one identity in each window. No reuse of a signed operation.
static Frame grouped_ok[BURSTS][4];
static int grouped;
static int tx,rx;
typedef struct { Shard *w; unsigned id; const pk_t *current; } Request;
static const pk_t *fetch(void *arg) {
    Request *c=arg;
    if(c->current) return c->current;
    Shard *w=c->w;
    // Each key has a single owner within a window. Total capacity is always 64.
    unsigned idx=(c->id/pool.threads)%(CACHE/pool.threads);
    if(w->tag[idx]==c->id+1) w->stats.hits++;
    else {
        w->stats.misses++;
        check(!expand_pk(w->cache+idx,&keys[c->id].key));
        w->tag[idx]=c->id+1;
    }
    c->current=w->cache+idx;
    return c->current;
}
static void service(void *ctx,size_t index) {
    Pool *p=ctx; Shard *w=p->worker+index;
    int cur=atomic_fetch_add(&p->active,1)+1;
    int peak=atomic_load(&p->peak);
    while(cur>peak && !atomic_compare_exchange_weak(&p->peak,&peak,cur)) {}
    int budget=THREADS/p->threads; // <=4 expired first rows per window
    for(int j=0;j<p->jobs;j++) {
        Group *g=&p->group[j];
        if(g->id%p->threads!=index) continue;
        Request task={w,g->id,NULL};
        unsigned generation=p->epoch;
        // Optional accelerated experiment, one renewal per key per 16 slots.
        // IDs in each shard are distributed across the 16 cohorts.
        if(p->cohort_test)
            generation=1+(p->cohort_test==1 || (int)((g->id/THREADS)%16)<=p->slot);
        uint64_t verified=epoch_decide(g->data,g->n,p->mode,gates+g->id,
                                     generation,&budget,p->cutoff,fetch,&task,&w->stats);
        for(int i=0;i<g->n;i++) {
            unsigned at=g->pos[i];
            byte accept=0;
            if((verified>>i)&1) {
                // The fixture authorizes one signed operation per identity per trial.
                byte slot=grouped?g->data[i].msg[36]:0;
                check(slot<4);
                byte mark=(byte)(1u<<slot);
                if(consumed[g->id]&mark) w->replay++;
                else {consumed[g->id]|=mark; accept=1; w->valid++;}
            }
            p->accepted[at]=accept;
            p->latency[at]=ns()-p->time0[at];
        }
    }
    atomic_fetch_sub(&p->active,1);
}
static int local(struct sockaddr_in *a) {
    int fd=socket(AF_INET,SOCK_DGRAM,0); check(fd>=0);
    int buf=128*1024; struct timeval timeout={2,0};
    check(!setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof timeout));
    check(!setsockopt(fd,SOL_SOCKET,SO_RCVBUF,&buf,sizeof buf));
    memset(a,0,sizeof *a); a->sin_family=AF_INET; a->sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    check(!bind(fd,(const struct sockaddr *)a,sizeof *a));
    socklen_t len=sizeof *a; check(!getsockname(fd,(struct sockaddr *)a,&len));
    check(a->sin_addr.s_addr==htonl(INADDR_LOOPBACK));return fd;
}
static int cmp64(const void *p,const void *q) {
    uint64_t x=*(const uint64_t*)p,y=*(const uint64_t*)q;
    return (x>y)-(x<y);
}
static double pct(uint64_t *l,int n,int permille) {
    return n?l[((uint64_t)n*permille+999)/1000-1]/1000.0:0;
}
static int valid_position(unsigned i,int empty){
    if(grouped) return i%WIDTH<(unsigned)grouped;
    return !empty && i%128==0;
}
static void trial(int mode,int workers,unsigned nr,int hot,int rep,int n,int rolling,int empty) {
    check(n<=MAXN && !(n%WIDTH) && nr<=MAXKEY);
    Pool *p=&pool; p->threads=workers; p->mode=mode;
    atomic_store(&p->peak,0);
    for(int i=0;i<workers;i++) {
        Shard *w=&p->worker[i]; memset(w->tag,0,sizeof w->tag);
        w->stats=(Stats){0}; w->replay=w->valid=0;
    }
    memset(consumed,0,nr); memset(seen,0,nr*sizeof(*seen));
    memset(decisions,0xff,n); int touched=0,good=0;
    Frame *packets=malloc(n*sizeof(*packets));check(packets);
    for(int i=0;i<n;i++) {
        unsigned id=(7919ull*i+23)%((hot)?64:nr);
        if(n!=MAXN && valid_position(i,empty)) id=i/128; // one authorization per 128 frames
        if(grouped) id=i/16;
        if(!seen[id]++)touched++;
        packets[i]=examples[id];
        if(!valid_position(i,empty)) {
            if(i%2) packets[i].msg[54]^=1; // ordinary message mismatch
            else memcpy(packets[i].sig,random_sig[i%(WIDTH*BURSTS)],CRYPTO_BYTES);
        } else {
            if(grouped) packets[i]=grouped_ok[i/WIDTH][i%WIDTH];
            good++;
        }
    }
    // Replay a frozen enrollment snapshot. All test frames were issued together.
    unsigned reference=get32(examples[0].msg+32)+120;
    uint64_t start=ns();
    for(int base=0;base<n;base+=WIDTH) {
        p->latency=latency+base; p->accepted=decisions+base;
        p->jobs=0;
        for(int i=0;i<WIDTH;i++) {
            p->time0[i]=ns();
            check(send(tx,packets+base+i,sizeof(Frame),0)==sizeof(Frame));
        }
        for(int i=0;i<WIDTH;i++) {
            byte buffer[sizeof(Frame)+1]; ssize_t len=recv(rx,buffer,sizeof buffer,0);
            check(len==sizeof(Frame)); // any loss, truncation, or reorder invalidates the run
            Frame f; memcpy(&f,buffer,sizeof f);
            check(!memcmp(&f,packets+base+i,sizeof f));
            unsigned id=get32(f.msg+24),issued=get32(f.msg+32);
            check(id<nr && !memcmp(f.msg,examples[0].msg,24) && get32(f.msg+28)==1);
            check(issued<=reference && reference-issued<=300);
            int j=0; while(j<p->jobs && p->group[j].id!=id)j++;
            Group *g=p->group+j;
            if(j==p->jobs) {p->jobs++;g->id=id;g->n=0;}
            g->pos[g->n]=i;g->data[g->n++]=f;
        }
        // The worker snapshot is stable through completion of the whole window.
        p->epoch=rolling?100000u*(rep+1)+(unsigned)((ns()-start)/25000000):1;
        if(workers==1) service(p,0);
        else {
#ifdef __linux__
            #pragma omp parallel for num_threads(workers) schedule(static,1)
            for(int wi=0;wi<workers;wi++) service(p,wi);
#else
            dispatch_apply_f(workers,dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),p,service);
#endif
        }
    }
    uint64_t elapsed=ns()-start;
    int v=0;
    for(int i=0;i<n;i++) {
        check(decisions[i]==valid_position(i,empty));
        if(decisions[i])positive[v++]=latency[i];
    }
    check(v==good);
    qsort(latency,n,sizeof(uint64_t),cmp64); qsort(positive,v,sizeof(uint64_t),cmp64);
    Stats a={0};
    for(int i=0;i<workers;i++){
        Stats b=p->worker[i].stats;
        a.hits+=b.hits;a.misses+=b.misses;a.builds+=b.builds;
        a.refresh+=b.refresh;a.fallback+=b.fallback;a.switches+=b.switches;
        a.confirms+=b.confirms; a.rows+=b.rows;
    }
    printf("%u,%s,%d,%s,%d,%d,%d,%d,%d,%.0f,%.2f,%.2f,%.2f,%.2f,%.2f,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu\n",
           nr,grouped==1?"one":grouped==4?"four":
           p->cohort_test==1?"synchronous":p->cohort_test==2?"staggered":
           rolling?"rotate":empty?"empty":n==MAXN?"sweep":hot?"hot":"spread",workers,
           names[mode],rep,n,touched,v,atomic_load(&p->peak),n*1e9/elapsed,
           pct(latency,n,500),pct(latency,n,950),pct(latency,n,990),pct(latency,n,999),pct(positive,v,990),
           a.confirms,a.rows,a.builds,a.switches,a.hits,a.misses,a.refresh,a.fallback);
    fflush(stdout);free(packets);
}
static void precompute(unsigned nr,int simd) {
    pk_t *key=malloc(sizeof(*key));check(key);
    uint64_t start=ns();
    for(unsigned i=0;i<nr;i++) {
        check(!expand_pk(key,&keys[i].key));
        refresh_gate(gates+i,key,1,simd);
    }
    fprintf(stderr,"initial keys=%u direct=%d us_per_key=%.4f bytes_per_gate=%zu\n",
            nr,simd,(ns()-start)/(1e3*nr),sizeof(Gate));
    free(key);
}
static Record *make_grouped(unsigned n) {
    Record *d=calloc(n,sizeof(*d));sk_t *sk=malloc(sizeof(*sk));check(d && sk);
    byte run[16];check(RAND_bytes(run,16)==1);
    for(unsigned i=0;i<n;i++) {
        check(!crypto_sign_keypair((byte*)&d[i].key,(byte*)sk));
        for(int j=0;j<(i%4==0?4:1);j++){
            Frame f; unsigned long long len;
            check(RAND_bytes(f.msg,BODY)==1);
            memcpy(f.msg,"SPATEST3",8);memcpy(f.msg+8,run,16);
            put32(f.msg+24,i);put32(f.msg+28,1);put32(f.msg+32,(uint32_t)time(NULL));
            f.msg[36]=(byte)j;
            check(!crypto_sign_signature(f.sig,&len,f.msg,BODY,(byte*)sk) && len==CRYPTO_BYTES);
            check(!crypto_sign_verify(f.sig,len,f.msg,BODY,(byte*)&d[i].key));
            if(j==0)d[i].signed_request=f;
            if(i%4==0)grouped_ok[i/4][j]=f;
        }
    }
    OPENSSL_cleanse(sk,sizeof(*sk));free(sk);return d;
}
int main(int argc,char **argv) {
    check(argc==2 || (argc==3 && !strcmp(argv[2],"cohorts")));
    unsigned nr;
    Record *fixture=NULL;
    if(argc==2 && !strcmp(argv[1],"groups")){
        grouped=1; nr=BURSTS*4; fixture=make_grouped(nr); keys=fixture;
    } else {keys=directory(argv[1],&nr);check(nr==MAXKEY);}
    init(); struct sockaddr_in a,b;rx=local(&a);tx=local(&b);
    check(!connect(tx,(const struct sockaddr *)&a,sizeof a));
    check(!connect(rx,(const struct sockaddr *)&b,sizeof b));
    examples=malloc(nr*sizeof(Frame));gates=calloc(nr,sizeof(Gate));check(examples && gates);
    for(unsigned i=0;i<nr;i++){
        examples[i]=keys[i].signed_request;
        check(get32(examples[i].msg+24)==i);
    }
    check(RAND_bytes((byte*)random_sig,sizeof(random_sig))==1);
    for(int i=0;i<THREADS;i++){
        pool.worker[i].cache=malloc(CACHE*sizeof(pk_t));check(pool.worker[i].cache);
    }
    check(!expand_pk(pool.worker[0].cache,&keys[0].key));
    Costs c=calibrate(pool.worker[0].cache,examples);pool.cutoff=c.cutoff;
    fprintf(stderr,"F_us=%.4f B_us=%.4f L_us=%.4f cutoff=%d\n",c.full_us,c.build_us,c.test_us,c.cutoff);
    puts("keys,distribution,workers,mode,rep,packets,unique,valid,peak_workers,pps,p50_us,p95_us,p99_us,p999_us,valid_p99_us,full_calls,row_checks,new_rows,switches,expanded_hits,expanded_misses,refreshed,budget_fallbacks");
    if(grouped) {
        for(int direct=1;direct>=0;direct--){
            precompute(nr,direct);
            for(grouped=1;grouped<=4;grouped*=4) for(int r=0;r<3;r++){
                if(direct)trial(SIMD,4,nr,0,r,BURSTS*WIDTH,0,0);
                else for(int j=0;j<4;j++){
                    int m=(int[]){FULL,SECRET,ADAPT,LEGACY}[(j+r)%4];
                    trial(m,4,nr,0,r,BURSTS*WIDTH,0,0);
                }
            }
        }
    } else if(argc==3) {
        // Reset only the active entries to a fresh row before each run.
        for(int round=0;round<3;round++) for(int side=0;side<2;side++) {
            pool.cohort_test=1+(round+side)%2;
            for(int i=0;i<WIDTH*BURSTS;i++) {
                unsigned id=valid_position(i,0)?(unsigned)i/128:(7919ull*i+23)%nr;
                check(!expand_pk(pool.worker[0].cache,&keys[id].key));
                refresh_gate(gates+id,pool.worker[0].cache,1,0);
            }
            for(int slot=0;slot<16;slot++) {
                pool.slot=slot;
                trial(ADAPT,4,nr,0,round*16+slot,BURSTS*WIDTH,0,0);
            }
        }
    } else {
    for(int size=1000;size<=MAXKEY;size*=10) {
        precompute(size,1);
        for(int r=0;r<3;r++) for(int h=0;h<2;h++)for(int w=1;w<=4;w*=4)
            trial(SIMD,w,size,h,r,BURSTS*WIDTH,0,0);
        precompute(size,0);
        for(int r=0;r<3;r++)for(int h=0;h<2;h++)for(int w=1;w<=4;w*=4)
          for(int i=0;i<3;i++){
            int m=(int[]){FULL,SECRET,ADAPT}[(i+r)%3];
            trial(m,w,size,h,r,BURSTS*WIDTH,0,0);
          }
    }
    trial(ADAPT,4,nr,0,0,MAXN,0,0);
    for(int r=0;r<3;r++) trial(ADAPT,4,nr,0,r,BURSTS*WIDTH,0,1);
    for(int r=0;r<3;r++) trial(ADAPT,4,nr,0,r,BURSTS*WIDTH,1,0);
    }
    close(tx);close(rx);free(examples);
    OPENSSL_cleanse(gates,nr*sizeof(Gate));free(gates);
    for(int i=0;i<THREADS;i++)free(pool.worker[i].cache);
    if(fixture)free(fixture);else munmap((void*)keys,nr*sizeof(Record));
    return 0;
}
