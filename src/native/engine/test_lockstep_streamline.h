/* Run the mapped X4 setup and shutdown code in an isolated offline image. No graphics
 * device or real Streamline DLL. The query stub stays callable after a simulated release
 * so the unmodified function's late query is counted safely. */
static unsigned test_sl_result,test_sl_sets,test_sl_stops,test_sl_releases,test_sl_queries,test_sl_late;
static int test_sl_set(void *info) {assert(info);++test_sl_sets;return test_sl_result;}
static int test_sl_shutdown(void) {++test_sl_stops;return 0;}
static int test_sl_release(void *module) {assert(module);++test_sl_releases;return 1;}
static int test_sl_query(void *view,void *state,void *options) {
    assert(view && state && options);++test_sl_queries;
    if(test_sl_releases) ++test_sl_late;
    return 0;
}
/* Read pointer slots from the already verified function's RIP-relative operands. */
static void test_sl_bind(unsigned end,void *value) {
    unsigned char *p=X4P(end);int32_t d;memcpy(&d,p-4,4);
    assert(p+d>=image && p+d+8<=image+x4_builds[x4_build].image_size);
    memcpy(p+d,&value,8);
}
static void test_sl_run(unsigned failed,unsigned fixed) {
    static uint64_t helper[8],state[0x220],device[0x370],queues[3][2];
    /* flags [0] on, [1] DLSS-G, [2] DLSS, [3] Reflex, [4] the other Reflex byte (kept by both exits) */
    memset(state,0,sizeof(state));helper[6]=(uintptr_t)state;state[0]=0x0101010101ull;state[1]=(uintptr_t)helper;
    queues[0][0]=1;queues[1][0]=2;queues[2][0]=3;
    test_sl_bind(0xfb1c3au,queues[0]);test_sl_bind(0xfb1c41u,queues[1]);test_sl_bind(0xfb1c5du,queues[2]);
    test_sl_bind(0xfb1c52u,NULL);test_sl_bind(0xfb1c6eu,NULL);test_sl_bind(0xfb1c80u,NULL);
    test_sl_bind(0xfb1cedu,device);
    test_sl_bind(0xfb1d7du,(void*)test_sl_set);test_sl_bind(0xfafcabu,(void*)test_sl_shutdown);
    test_sl_bind(0xfafccfu,(void*)test_sl_release);test_sl_bind(0xfb1ddfu,(void*)test_sl_query);
    test_sl_sets=test_sl_stops=test_sl_releases=test_sl_queries=test_sl_late=0;test_sl_result=failed;
    ((void(*)(void*))X4P(0xfb1c10u))(helper);
    /* unguarded failure: Shutdown clears [0..2] and releases the module, then the late query; guarded: the
     * flags [0..3] cleared, no Shutdown, no release, the query reaches the loaded module */
    const uint64_t flags=state[0]&0xffffffffffull;
    assert(test_sl_sets==1 && test_sl_stops==(failed && !fixed) && test_sl_releases==(failed && !fixed));
    assert(flags==(!failed?0x0101010101ull:fixed?0x0100000000ull:0x0101000000ull));
    assert(test_sl_queries==1 && test_sl_late==(failed && !fixed));
}
static void test_sl_setup_native_image(const char *path) {
    unsigned char *prior=image;image=test_pmath_map(path);
    assert(!sl_setup_installed && sl_setup_owned() && sl_setup_pins());
    unsigned char *site=X4P(SL_SETUP_SITE),*logger=X4P(0x14b9a30u);
    /* Silence only the test image's logger, which needs a live game. */
    assert(x4_rel_target(0xfb1d97u,0xfb1d93u)==0x14b9a30u);
    *logger=0xc3;FlushInstructionCache(GetCurrentProcess(),logger,1);
    test_sl_run(0,0);test_sl_run(1,0);
    unsigned char *other[]={site,site+1,site+7,X4P(0xfb1c64u),X4P(0xfb1d7fu),X4P(0xfb1cc3u),X4P(0xfb1cc8u),
                            X4P(0xfb1e37u),X4P(0xfb1e57u),X4P(0xfafccfu)};
    for(unsigned i=0;i<sizeof(other)/sizeof(*other);i++) {
        *other[i]^=1;assert(!sl_setup_arm() && !sl_setup_installed);*other[i]^=1;
    }
    assert(sl_setup_arm() && sl_setup_arm() && sl_setup_owned());
    assert(!memcmp(site,sl_setup_failure,sizeof(sl_setup_failure)));
    test_sl_run(0,1);test_sl_run(1,1);
    /* The stop keeps the guard in X4's code; the next DLL copy (a fresh installed flag) takes it
     * over without writing, and the guard still turns the failure into the other exit. */
    const LONG kept=sl_setup_kept,adopted=sl_setup_adopted;
    sl_setup_keep_test=1;
    assert(sl_setup_stop() && !sl_setup_installed && sl_setup_kept==kept+1 && !memcmp(site,sl_setup_failure,8));
    assert(sl_setup_owned() && sl_setup_pins() && sl_setup_stop());
    /* gate.unhook's image restore at the start menu puts the original bytes back; the copy that kept the guard writes
     * it again at once (nothing when it is still there; refused, X4's bytes left, when the pins changed) */
    {const LONG rearmed=sl_setup_rearmed;
     assert(sl_setup_after_unhook() && sl_setup_rearmed==rearmed && !memcmp(site,sl_setup_failure,8));
     memcpy(site,sl_setup_original,8);
     assert(sl_setup_after_unhook() && sl_setup_rearmed==rearmed+1 && !memcmp(site,sl_setup_failure,8));
     memcpy(site,sl_setup_original,8);site[3]^=1;
     assert(!sl_setup_after_unhook() && sl_setup_rearmed==rearmed+1 && site[3]==(sl_setup_original[3]^1));site[3]^=1;
     assert(sl_setup_after_unhook() && sl_setup_rearmed==rearmed+2 && !memcmp(site,sl_setup_failure,8));}
    assert(sl_setup_arm() && sl_setup_installed && sl_setup_adopted==adopted+1 && sl_setup_owned());
    test_sl_run(0,1);test_sl_run(1,1);
    for(unsigned i=3;i<sizeof(other)/sizeof(*other);i++) {   /* a kept guard: the rest of the pins still hold */
        sl_setup_installed=0;*other[i]^=1;assert(!sl_setup_arm() && !sl_setup_installed);*other[i]^=1;
    }
    assert(sl_setup_arm() && sl_setup_installed && sl_setup_adopted==adopted+2);   /* taken over again */
    /* A changed guard is not kept (restored=0), the control restores the original bytes. */
    site[2]^=1;assert(!sl_setup_stop() && sl_setup_installed);site[2]^=1;
    sl_setup_keep_test=0;assert(sl_setup_stop() && !sl_setup_installed && !memcmp(site,sl_setup_original,8));
    assert(sl_setup_arm() && sl_setup_installed && sl_setup_adopted==adopted+2);   /* written, not taken over */
    sl_setup_keep_test=-1;
    /* The device-rebuild test op only sets the bit through X4's own pinned write. */
    assert(sl_rebuild_pins());
    {unsigned char *w=X4P(SL_PRESENT_LOST_OR);w[6]^=1;assert(!sl_rebuild_pins());w[6]^=1;assert(sl_rebuild_pins());}
    site[1]^=1;assert(!sl_setup_owned() && !sl_setup_restore() && sl_setup_installed);
    assert(site[1]==(sl_setup_failure[1]^1));site[1]^=1;
    assert(sl_setup_restore() && sl_setup_restore() && sl_setup_pins());
    test_sl_run(1,0);
    VirtualFree(image,0,MEM_RELEASE);image=prior;
    puts("Streamline setup on mapped X4 with mock graphics: late query before/after/restore 1/0/1, success unchanged, guard (flags off, no Shutdown) kept at the stop and adopted by the next copy PASS");
}
