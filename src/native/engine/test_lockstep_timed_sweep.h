/* lockstep_timed_sweep.h: a due sweep in a client's own scope is skipped (on) or made and rowed (observe); the
 * simulation's sweeps go into an order-free hash; a sweep not due is X4's at once. */
static double test_tsw_now_value;static int test_tsw_scope_value=-1;static unsigned test_tsw_calls;
static double *test_tsw_now(void) {return &test_tsw_now_value;}
static int test_tsw_scope(void) {return test_tsw_scope_value;}
static void test_tsw_original(void *list) {   /* X4's sweep as far as the hook sees it: due -> next = now + 5 */
    double next;memcpy(&next,(unsigned char*)list+TSW_NEXT,8);++test_tsw_calls;
    if(next<=test_tsw_now_value) {next=test_tsw_now_value+5.0;memcpy((unsigned char*)list+TSW_NEXT,&next,8);}
}
static void test_tsw_set(unsigned char *list,double next) {memcpy(list+TSW_NEXT,&next,8);}
static void test_timed_sweep(void) {
    double *(*saved_now)(void)=animc_now;const uint64_t saved_issued=stats.issued;
    if(!InterlockedCompareExchange(&tsw_lock_ready,0,0)) {InitializeCriticalSection(&tsw_lock);InterlockedExchange(&tsw_lock_ready,1);}
    animc_now=test_tsw_now;tsw_original_test=test_tsw_original;tsw_scope_test=test_tsw_scope;
    tsw_sim=tsw_local=tsw_passed=tsw_rows=0;tsw_hash=0;memset((void*)tsw_by,0,sizeof(tsw_by));
    unsigned char a[0x80],b[0x80];memset(a,0,sizeof(a));memset(b,0,sizeof(b));
    /* on: the simulation's due sweep is X4's and hashed; a sweep not due passes; the render's due sweep is skipped */
    tsw_mode=TSW_ON;stats.issued=100;test_tsw_now_value=10.0;test_tsw_set(a,9.0);test_tsw_set(b,30.0);
    tsw_dispatch(a);assert(test_tsw_calls==1 && tsw_sim==1 && tsw_hash!=0);
    double next;memcpy(&next,a+TSW_NEXT,8);assert(next==15.0);
    tsw_dispatch(b);assert(test_tsw_calls==2 && tsw_passed==1 && tsw_sim==1);
    test_tsw_set(b,10.0);test_tsw_scope_value=TSW_BY_RENDER;
    tsw_dispatch(b);assert(test_tsw_calls==2 && tsw_local==1 && tsw_by[TSW_BY_RENDER]==1 && tsw_rows==0);
    memcpy(&next,b+TSW_NEXT,8);assert(next==10.0);   /* still due: the simulation's next read sweeps it */
    test_tsw_scope_value=-1;const uint64_t h1=(uint64_t)tsw_hash;
    tsw_dispatch(b);assert(test_tsw_calls==3 && tsw_sim==2);
    /* the hash is the same whatever the order of one step's sweeps */
    const uint64_t both=(uint64_t)tsw_hash;tsw_hash=0;test_tsw_set(a,10.0);test_tsw_set(b,10.0);
    tsw_dispatch(b);tsw_dispatch(a);assert((uint64_t)tsw_hash==both && h1!=both);
    /* observe: the render's due sweep is made and rowed */
    tsw_mode=TSW_OBSERVE;test_tsw_scope_value=TSW_BY_UI;test_tsw_now_value=20.0;test_tsw_set(a,20.0);
    tsw_dispatch(a);assert(test_tsw_calls==6 && tsw_by[TSW_BY_UI]==1 && tsw_rows==1);
    char row[256];assert(tsw_row_text(0,row,sizeof(row)) && strstr(row,"scope=ui swept=1") && strstr(row,"after=25.000000"));
    assert(tsw_status(row,sizeof(row)) && strstr(row,"mode=observe") && strstr(row,"by=1/0/1/0/0/0/0"));
    animc_now=saved_now;tsw_original_test=NULL;tsw_scope_test=NULL;tsw_mode=TSW_OFF;stats.issued=saved_issued;
    printf("timed sweep: a due sweep in a client's own scope skipped (on) or made and rowed (observe), the simulation's hashed order-free, one not due passed PASS\n");
}
static void test_timed_sweep_native_image(const char *path) {
    unsigned char *prior=image;
    image=test_pmath_map(path);
    assert(tsw_pins() && X4P(TSW_ENTRY)[0x28]==0xe8);   /* the TLS init call between the two pinned parts */
    {int32_t rel=0;const unsigned char *site=X4P(0xa20a6cu);   /* 0xa20a50's first call: the sweep */
     assert(site[0]==0xe8);memcpy(&rel,site+1,4);assert(X4REL(0xa20a6cu+5u,rel)==TSW_ENTRY);}
    VirtualFree(image,0,MEM_RELEASE);image=prior;
    printf("pinned native image timed sweep verified (the entry's head, its due compare, a reader's call of it)\n");
}
