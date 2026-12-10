/* test_lockstep_ui_codes.h: native_gate_ui_codes (lockstep_ui_codes.h). Synthetic: a stand-in counter driven as X4's
 * generator drives its own (1..2^24, wraps to 1), the UI move and the probe's frame called as the UI replay's wrapper and
 * gate.runtime_ids_probe call them. Native image: X4's own generator 0x6ea780 run in place on the mapped image (a leaf: no
 * calls, its counter inside the image). No game runs here. */
static void test_uicode_x4_draw(volatile uint32_t *counter) {   /* 0x6ea780's step of the counter */
    uint32_t c=*counter;if(c>=0x1000000u) c=0;*counter=c+1u;
}
static void test_uicode_draws(volatile uint32_t *counter,unsigned n) {for(unsigned i=0;i<n;i++) test_uicode_x4_draw(counter);}
/* One client's steps: every step the simulation builds `sim` objects, then its UI move: `before` previews of its own, the
 * probe's frame with `apply` objects every client builds at that tick, `after` previews more. The codes the simulation's
 * objects drew, in order, go to codes[]. */
static uint32_t test_uicode_client(volatile uint32_t *counter,uint32_t start,unsigned steps,unsigned sim,unsigned before,unsigned apply,
                                   unsigned after,uint32_t *codes,unsigned *ncodes) {
    *counter=start;*ncodes=0;
    for(unsigned s=0;s<steps;s++) {
        for(unsigned i=0;i<sim;i++) {test_uicode_x4_draw(counter);codes[(*ncodes)++]=*counter;}
        uicode_ui(1);
        test_uicode_draws(counter,before);
        uicode_probe(1);
        for(unsigned i=0;i<apply;i++) {test_uicode_x4_draw(counter);codes[(*ncodes)++]=*counter;}
        uicode_probe(0);
        test_uicode_draws(counter,after);
        uicode_ui(0);
    }
    return *counter;
}
static void test_ui_codes(void) {
    const DWORD saved_ui=ui_thread;const int saved_boot=boot_mode,saved_phase=boot_phase,saved_installed=uirep_installed,saved_stopped=uirep_stopped;
    volatile uint32_t counter=0;uicode_counter_test=&counter;
    ui_thread=GetCurrentThreadId();boot_mode=0;boot_phase=0;uirep_installed=1;uirep_stopped=0;
    uicode_reset();uicode_on=1;uicode_why="-";
    /* Clients of slots 1, 2, 3 and 8: the same simulation and the same applies, each its own number of previews (slot 1
     * none). Without the module every client's codes part from the first preview on; with it they are equal. */
    static const unsigned slots[4]={1,2,3,8};
    uint32_t codes[4][64],end[4];unsigned n[4];
    for(unsigned k=0;k<4;k++) {
        const unsigned own=slots[k]-1u;   /* 0, 1, 2, 7 previews before the probe's frame, twice that after it */
        end[k]=test_uicode_client(&counter,40000u,5,3,own,2,2u*own,codes[k],&n[k]);
    }
    for(unsigned k=0;k<4;k++) {
        assert(n[k]==25 && end[k]==40000u+25u && !memcmp(codes[k],codes[0],sizeof(codes[0][0])*25));
        for(unsigned i=0;i<25;i++) assert(codes[k][i]==40001u+i);   /* the simulation's and the applies' draws advance it */
    }
    assert(uicode_moves==20 && uicode_rewinds==30 && uicode_rewound==5u*(3u*1u+3u*2u+3u*7u) && uicode_kept==40 && !uicode_large);
    /* As shipped (off): client 2's preview moves every later code. */
    uicode_on=0;
    uint32_t shipped[64];unsigned ns=0;
    (void)test_uicode_client(&counter,40000u,5,3,1,2,2,shipped,&ns);
    assert(ns==25 && shipped[0]==40001u && shipped[3]!=codes[0][3] && counter==40000u+25u+15u);
    uicode_on=1;
    /* The wrap at 2^24: a preview that draws past it goes back to the value before it. */
    counter=0xfffffeu;uicode_ui(1);test_uicode_draws(&counter,3);assert(counter==1u);uicode_ui(0);assert(counter==0xfffffeu);
    test_uicode_x4_draw(&counter);test_uicode_x4_draw(&counter);test_uicode_x4_draw(&counter);assert(counter==1u);
    /* More than UICODE_LOCAL_MAX codes in one window is no preview: kept, counted, canonical from there. */
    const uint64_t large=uicode_large;
    counter=5000u;uicode_ui(1);counter=5000u+UICODE_LOCAL_MAX+1u;uicode_ui(0);assert(counter==5000u+UICODE_LOCAL_MAX+1u && uicode_large==large+1u);
    /* The hot join's writes inside a window are canonical (CODE admission, the resume's hold). */
    counter=7000u;uicode_ui(1);test_uicode_draws(&counter,2);counter=9123u;uicode_canon_set();test_uicode_draws(&counter,3);uicode_ui(0);
    assert(counter==9123u);
    /* Nothing is touched: outside a UI move, off the frame thread, while the save loads, after the UI replay's window, off. */
    counter=100u;uicode_probe(1);test_uicode_draws(&counter,2);uicode_probe(0);assert(counter==102u);
    ui_thread=GetCurrentThreadId()+1u;uicode_ui(1);test_uicode_draws(&counter,2);uicode_ui(0);assert(counter==104u);ui_thread=GetCurrentThreadId();
    boot_mode=1;boot_phase=2;uicode_ui(1);test_uicode_draws(&counter,2);uicode_ui(0);assert(counter==106u);boot_phase=3;
    uicode_ui(1);test_uicode_draws(&counter,2);uicode_ui(0);assert(counter==106u);boot_mode=0;boot_phase=0;
    uirep_stopped=1;uicode_ui(1);test_uicode_draws(&counter,2);uicode_ui(0);assert(counter==108u);uirep_stopped=0;
    uicode_on=0;uicode_ui(1);test_uicode_draws(&counter,2);uicode_ui(0);assert(counter==110u);uicode_on=1;
    /* A UI move that ends inside the probe's frame (an error in the probe's frame) leaves the applies' draws. */
    counter=200u;uicode_ui(1);test_uicode_draws(&counter,1);uicode_probe(1);assert(counter==200u);test_uicode_draws(&counter,2);uicode_ui(0);
    assert(counter==202u && !uicode_window);
    /* The status row. */
    char status[256];
    assert(uicode_status(status,sizeof(status))>0 && strstr(status,"on=1 why=- moves=") && strstr(status," counter=202 "));
    /* Arming refuses without an image, and answers 1 once armed (before the UI replay's wrappers: the native test). */
    unsigned char *const saved_image=image;
    uicode_on=0;image=NULL;assert(!uicode_arm() && !strcmp(uicode_why,"no_image"));image=saved_image;
    uicode_on=1;assert(uicode_arm());
    uicode_on=0;uicode_reset();uicode_why="-";uicode_counter_test=NULL;
    ui_thread=saved_ui;boot_mode=saved_boot;boot_phase=saved_phase;uirep_installed=saved_installed;uirep_stopped=saved_stopped;
    puts("ui codes: clients of slots 1, 2, 3 and 8 with their own previews draw the same codes for the simulation's and the "
         "applies' objects (as shipped the previews move them); wrap, load-sized change, the hot join's writes, and nothing "
         "touched outside a UI move, off the frame thread, while loading, after the window or off PASS");
}
/* X4's own generator on the mapped image (9.00 or the hotfix, as x4_select_file chose the build): the sites' check, then a
 * preview object's code inside a UI move and the next simulation object's code, against a client that made no preview. */
static unsigned char *test_pmath_map(const char *path);   /* test_lockstep_portable_math.h */
typedef uint32_t (*test_uicode_fn)(int seed);
static void test_ui_codes_native_image(const char *path) {
    unsigned char *const m=test_pmath_map(path),*const prior=image;image=m;
    const DWORD saved_ui=ui_thread;const int saved_boot=boot_mode,saved_phase=boot_phase,saved_installed=uirep_installed,saved_stopped=uirep_stopped;
    ui_thread=GetCurrentThreadId();boot_mode=0;boot_phase=0;uirep_installed=1;uirep_stopped=0;uicode_counter_test=NULL;
    /* The probe's order: gate.ui_codes(1) right after gate.ui_replay armed, before the replay's first pass installs its
     * wrappers (9 Dec: pre3 refused every session here). The arm answers 1 and waits (why=pending, nothing touched); the
     * install completes it. */
    {   uirep_installed=0;uicode_on=0;uicode_pending=0;char status[256];
        assert(uicode_arm()==1 && !uicode_on && uicode_pending && !strcmp(uicode_why,"pending"));
        assert(uicode_status(status,sizeof(status))>0 && strstr(status,"on=0 why=pending "));
        assert(uicode_arm()==1 && uicode_pending);                                  /* asked again: still 1, still pending */
        volatile uint32_t *const c=uicode_counter();const uint32_t was=*c;*c=500u;
        uicode_ui(1);*c=503u;uicode_ui(0);assert(*c==503u && !uicode_moves);         /* pending: a UI move is not touched */
        uirep_installed=1;uicode_installed();                                       /* uirep_install's success */
        assert(uicode_on && !uicode_pending && !strcmp(uicode_why,"-"));
        assert(uicode_status(status,sizeof(status))>0 && strstr(status,"on=1 why=- "));
        uicode_installed();assert(uicode_on);                                       /* a later install: nothing more */
        *c=was;uicode_on=0;uicode_reset();}
    uicode_on=0;assert(uicode_sites_ok() && uicode_arm() && uicode_on);
    const test_uicode_fn code=(test_uicode_fn)(void *)X4P(0x6ea780u);
    volatile uint32_t *const counter=uicode_counter();
    /* Client 1: two simulation objects, an empty UI move, a third simulation object. */
    *counter=1000u;(void)code(0x123456);(void)code(0x123456);uicode_ui(1);uicode_ui(0);
    const uint32_t first=code(0x123456);assert(*counter==1003u);
    /* Client 2: the same, with a preview ship and its pilot in the UI move: the third object's code is client 1's. */
    *counter=1000u;(void)code(0x123456);(void)code(0x123456);
    uicode_ui(1);(void)code(0x123456);(void)code(0x123456);assert(*counter==1004u);uicode_ui(0);assert(*counter==1002u);
    assert(code(0x123456)==first && *counter==1003u);
    /* As shipped: the preview moves the third object's code. */
    uicode_on=0;*counter=1000u;(void)code(0x123456);(void)code(0x123456);
    uicode_ui(1);(void)code(0x123456);uicode_ui(0);assert(code(0x123456)!=first);
    /* A changed byte between the load and the store: refused. */
    X4P(UICODE_LOAD+8u)[0]^=1;assert(!uicode_sites_ok() && !uicode_arm() && !strcmp(uicode_why,"sites"));
    uirep_installed=0;assert(!uicode_arm() && !uicode_pending && !strcmp(uicode_why,"sites"));uirep_installed=1;   /* before the install too */
    X4P(UICODE_LOAD+8u)[0]^=1;
    assert(uicode_sites_ok());
    uicode_on=0;uicode_reset();uicode_why="-";
    ui_thread=saved_ui;boot_mode=saved_boot;boot_phase=saved_phase;uirep_installed=saved_installed;uirep_stopped=saved_stopped;
    image=prior;VirtualFree(m,0,MEM_RELEASE);
    puts("ui codes native image: X4's code generator's load and store of the counter, a preview's codes put back so the next "
         "simulation object draws client 1's code (as shipped it does not), a changed byte refused; armed before the UI replay's install (the probe's order): pending, then on at the install PASS");
}
