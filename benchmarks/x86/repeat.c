// Same Linux gateway. Repeat one working set with balanced order across policies.
#define main gateway_suite
#include "../uov/gateway.c"
#undef main

int main(int argc,char **argv) {
    check(argc==2);
    unsigned nr; keys=directory(argv[1],&nr); check(nr==MAXKEY);
    init();
    struct sockaddr_in a,b; rx=local(&a);tx=local(&b);
    check(!connect(tx,(const struct sockaddr *)&a,sizeof a));
    check(!connect(rx,(const struct sockaddr *)&b,sizeof b));
    examples=malloc(nr*sizeof(Frame));
    Gate *fixed=calloc(nr,sizeof(Gate)),*private_rows=calloc(nr,sizeof(Gate));
    check(examples && fixed && private_rows);
    for(unsigned i=0;i<nr;i++) {
        examples[i]=keys[i].signed_request;
        check(get32(examples[i].msg+24)==i);
    }
    for(int i=0;i<THREADS;i++){
        pool.worker[i].cache=malloc(CACHE*sizeof(pk_t));check(pool.worker[i].cache);
    }
    check(RAND_bytes((byte*)random_sig,sizeof(random_sig))==1);
    pk_t *pk=pool.worker[0].cache;
    check(!expand_pk(pk,&keys[0].key));
    Costs c=calibrate(pk,examples); pool.cutoff=c.cutoff;
    fprintf(stderr,"F_us=%.4f B_us=%.4f L_us=%.4f cutoff=%d\n",c.full_us,c.build_us,c.test_us,c.cutoff);
    for(unsigned i=0;i<WIDTH*BURSTS;i++) {
        unsigned id=valid_position(i,0)?i/128:(7919ull*i+23)%nr;
        if(fixed[id].epoch)continue;
        check(!expand_pk(pk,&keys[id].key));
        refresh_gate(fixed+id,pk,1,1);
        refresh_gate(private_rows+id,pk,1,0);
    }
    puts("keys,distribution,workers,mode,rep,packets,unique,valid,peak_workers,pps,p50_us,p95_us,p99_us,p999_us,valid_p99_us,full_calls,row_checks,new_rows,switches,expanded_hits,expanded_misses,refreshed,budget_fallbacks");
    const int order[4][4]={{0,1,3,2},{1,2,0,3},{2,3,1,0},{3,0,2,1}};
    for(int rep=-1;rep<16;rep++) for(int j=0;j<4;j++) {
        int mode=rep<0?j:order[rep%4][j];
        gates=mode==SIMD?fixed:private_rows;
        trial(mode,4,nr,0,rep,BURSTS*WIDTH,0,0);
    }
    close(tx);close(rx);
    for(int i=0;i<THREADS;i++)free(pool.worker[i].cache);
    free(examples);free(fixed);
    // Clean only committed entries of the sparse table.
    for(unsigned i=0;i<WIDTH*BURSTS;i++) {
        unsigned id=valid_position(i,0)?i/128:(7919ull*i+23)%nr;
        OPENSSL_cleanse(private_rows+id,sizeof(Gate));
    }
    free(private_rows);
    munmap((void*)keys,nr*sizeof(Record));
}
