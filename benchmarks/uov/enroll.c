// Only ephemeral test keypairs. Never write secret keys to disk.
#include "../../src/uov/frames.h"
#include <stdatomic.h>
static atomic_uint next;
static unsigned count;
static int fd;
static byte run_id[16];
static void *enroll(void *unused) {
    (void)unused;
    sk_t *sk=malloc(sizeof(*sk));
    Record *rec=malloc(sizeof(*rec)); check(sk && rec);
    unsigned i;
    while((i=atomic_fetch_add(&next,1))<count) {
        Frame *f=&rec->signed_request;
        check(!crypto_sign_keypair((byte*)&rec->key,(byte*)sk));
        check(RAND_bytes(f->msg,BODY)==1);
        memcpy(f->msg,"SPATEST3",8); memcpy(f->msg+8,run_id,16);
        put32(f->msg+24,i); put32(f->msg+28,1); // key ID, operation
        put32(f->msg+32,(uint32_t)time(NULL)); // seconds
        // The remaining 60 bytes are a nonce and opaque session context.
        unsigned long long len=0;
        check(!crypto_sign_signature(f->sig,&len,f->msg,BODY,(byte*)sk) && len==CRYPTO_BYTES);
        check(!crypto_sign_verify(f->sig,len,f->msg,BODY,(byte*)&rec->key));
        check(pwrite(fd,rec,sizeof(*rec),(off_t)i*sizeof(*rec))==sizeof(*rec));
    }
    OPENSSL_cleanse(sk,sizeof(*sk)); free(sk); free(rec);
    return NULL;
}
int main(int argc,char **argv) {
    check(argc==3); count=atoi(argv[2]); check(count>0 && count<=MAXKEY);
    fd=open(argv[1],O_CREAT|O_EXCL|O_WRONLY,0600); check(fd>=0);
    check(RAND_bytes(run_id,16)==1);
    uint64_t start=ns();
    pthread_t workers[4]; pthread_attr_t attr; check(!pthread_attr_init(&attr));
    check(!pthread_attr_setstacksize(&attr,4*1024*1024));
    for(int i=0;i<4;i++) check(!pthread_create(&workers[i],&attr,enroll,NULL));
    for(int i=0;i<4;i++) check(!pthread_join(workers[i],NULL));
    check(!close(fd));
    printf("enrolled %u verified keypairs, %zu bytes in %.3f s\n",count,count*sizeof(Record),(ns()-start)*1e-9);
}
