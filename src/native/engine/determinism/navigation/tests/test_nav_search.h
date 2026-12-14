/* native_gate_nav_search (determinism/navigation/nav_search.h): the budget from the limit, the two counter
 * functions in both modes against a frame of our own (what X4's loop then decides with its own comparison),
 * the accounting, the row; on the executable's bytes the pins (tamper refused), both counter sites and the
 * entry armed, owned and hidden by the view, a foreign change failing the tick check, restored. X4's search
 * is not executed here. */
static void test_nav_search(void) {
    const uint64_t rate = navs_rate;
    const double seconds = navs_tick_seconds;
    const int mode = navs_mode;
    /* the pinned budget: 10,000 steps for a 0.1 s limit, 1,000 for 0.01 s */
    navs_rate = NAVS_RATE;
    assert(NAVS_RATE == 100000ull && navs_budget(0.1) == 10000 && navs_budget(0.01) == 1000);
    navs_rate = 200000;
    navs_tick_seconds = 1e-7;
    assert(navs_budget(0.1) == 20000 && navs_budget(0.01) == 2000 && navs_budget(-1) == UINT64_MAX &&
           navs_budget(NAN) == UINT64_MAX && navs_budget(1e-12) == 1);
/* X4's own decision after a step: (now - start) * seconds a tick > limit gives up (0x108f4ca..0x108f4e2) */
#define TNAVS_GIVES_UP(now, start, limit) ((double)((now) - (start)) * navs_tick_seconds > (limit))
    unsigned char frame[0x200];
    memset(frame, 0, sizeof(frame));
    const double limit = 0.0001;
    memcpy(frame + NAVS_LIMIT_AT, &limit, 8); /* 20 steps */
    navs_searches = navs_steps = navs_stops = navs_timeouts = navs_max_steps = navs_max_free = 0;
    memset(&navs_t, 0, sizeof(navs_t));
    /* 'steps': 20 steps within the budget answer "no time passed", the 21st an age past every limit; once */
    navs_mode = NAVS_STEPS;
    LARGE_INTEGER q;
    assert(navs_start(&q, frame) && navs_t.budget == 20 && navs_t.limit == limit && navs_searches == 1);
    const LONGLONG start = q.QuadPart;
    int gave_up = 0;
    unsigned taken = 0;
    for (unsigned i = 0; i < 100 && !gave_up; i++) {
        assert(navs_step(&q, start));
        if (TNAVS_GIVES_UP(q.QuadPart, start, limit)) {
            gave_up = 1;
        } else {
            ++taken;
        }
    }
    assert(gave_up && taken == 20 && navs_t.stop == 'b' && navs_t.stop_steps == 20 && navs_stops == 1);
    assert(TNAVS_GIVES_UP(start + NAVS_PAST, start, 1e9)); /* past any limit a caller passes */
    /* the next start closes it: 20 nodes, not a free end */
    assert(navs_start(&q, frame) && navs_steps == 20 && navs_max_steps == 20 && !navs_max_free &&
           navs_searches == 2);
    for (unsigned i = 0; i < 7; i++) {
        assert(navs_step(&q, q.QuadPart));
    } /* a run that ends by itself after 7 nodes */
    navs_close();
    assert(navs_steps == 27 && navs_max_free == 7 && navs_max_steps == 20 && navs_stops == 1);
    /* a frame without a limit (-1: X4 reads no clock then; the budget is unlimited) */
    {
        unsigned char f2[0x200];
        memset(f2, 0, sizeof(f2));
        const double none = -1;
        memcpy(f2 + NAVS_LIMIT_AT, &none, 8);
        assert(navs_start(&q, f2) && navs_t.budget == UINT64_MAX);
        navs_close();
    }
    /* 'observe': X4's clock; the step at which X4 gives up is noted (a tiny limit:
     * the first step's age is past it) */
    navs_mode = NAVS_OBSERVE;
    navs_tick_seconds = 1.0;
    {
        const double tiny = 1e-300;
        memcpy(frame + NAVS_LIMIT_AT, &tiny, 8);
    }
    assert(navs_start(&q, frame));
    const LONGLONG s0 = q.QuadPart;
    Sleep(1);
    assert(navs_step(&q, s0) && q.QuadPart > s0);
    assert(navs_t.stop == 't' && navs_t.stop_steps == 0 && navs_timeouts == 1);
    navs_close();
    navs_tick_seconds = 1e-7;
    /* the row */
    char row[300];
    int n = navs_row(row, sizeof(row), 2491, 0xecc80d, 'o', 0.1, 123456, 3, 'b', 41152, -1.0f, 301234);
    assert(n > 0 && row[n - 2] == '\r' && row[n - 1] == '\n');
    assert(strstr(
            row,
            "[X4LAN] NATIVE_GATE NAV_SEARCH tick=2491 caller=ecc80d thread=o limit=0.1 steps=123456 runs=3 stop=b at=41152 found=0 result=-1 us=301234"));
    n = navs_row(row, sizeof(row), 5, 0x8b2cad, 'f', 0.01, 42, 1, 0, 0, 12.5f, 7);
    assert(n > 0 && strstr(row, " stop=- at=0 found=1 result=12.5 us=7"));
    assert(!navs_row(row, 40, 1, 0, 'o', 0, 0, 0, 0, 0, 0, 0));
    /* the arm's refusals before any state is read */
    assert(!navs_arm(NULL, 0) && !strcmp(navs_stage, "mode") && !navs_arm("fast", 0) &&
           !navs_arm("steps", 1.5) && !strcmp(navs_stage, "rate"));
    assert(!navs_arm("steps", -3) && !navs_arm("steps", (double)NAVS_RATE_MAX * 2) && !navs_watch_arm(0, 1) &&
           !strcmp(navs_stage, "window"));
    {
        char out[600];
        assert(navs_status(out, sizeof(out)) > 0 && strstr(out, "installed=0 restored=0 mode=observe"));
    }
    navs_rate = rate;
    navs_tick_seconds = seconds;
    navs_mode = mode;
    navs_stage = "idle";
    memset(&navs_t, 0, sizeof(navs_t));
    navs_searches = navs_steps = navs_stops = navs_timeouts = navs_max_steps = navs_max_free = 0;
    printf("nav search: the budget from the limit, 'steps' gives up after the budget by X4's own comparison (and only then), "
           "the accounting, 'observe' notes X4's give-up, the row, the arm's refusals PASS\n");
}
static void test_nav_search_native_image(const char *path) {
    unsigned char *prior = image, *saved = navs_page;
    image = test_pmath_map(path);
    navs_page = NULL;
    assert(navs_pins() && navs_site_state(NAVS_START_SITE) == 0 && navs_site_state(NAVS_STEP_SITE) == 0 &&
           navs_entry_state() == 0);
    /* tampering refused: inside the loop, inside the search, a caller's call */
    X4P(NAVS_LOOP + 0x300)[0] ^= 1;
    assert(!navs_pins());
    X4P(NAVS_LOOP + 0x300)[0] ^= 1;
    X4P(NAVS_SEARCH + 0x200)[0] ^= 1;
    assert(!navs_pins());
    X4P(NAVS_SEARCH + 0x200)[0] ^= 1;
    X4P(0xecc849 + 2)[0] ^= 1;
    assert(!navs_pins());
    X4P(0xecc849 + 2)[0] ^= 1;
    X4P(NAVS_STEP_SITE + 3)[0] ^= 1;
    assert(!navs_pins() && navs_site_state(NAVS_STEP_SITE) == -1);
    X4P(NAVS_STEP_SITE + 3)[0] ^= 1;
    assert(navs_pins());
    /* X4's seconds per tick (set at run time): the arm refuses while it is not positive */
    const uint32_t sa = stats.active;
    const uint64_t si = stats.issued;
    const DWORD su = ui_thread;
    const int sb = boot_mode;
    stats.active = 1;
    stats.issued = 0;
    ui_thread = GetCurrentThreadId();
    boot_mode = 0;
    {
        double z = 0;
        memcpy(X4P(NAVS_TICK_SECONDS), &z, 8);
    }
    assert(!navs_arm("steps", 0) && !strcmp(navs_stage, "tick_seconds") && !navs_installed);
    {
        const double t = 1e-7;
        memcpy(X4P(NAVS_TICK_SECONDS), &t, 8);
    }
    stats.issued = 3;
    assert(!navs_arm("steps", 0) && !strcmp(navs_stage, "state"));
    stats.issued = 0;
    assert(navs_arm("steps", 0) && navs_installed && navs_mode == NAVS_STEPS && navs_rate == NAVS_RATE &&
           navs_tick_seconds == 1e-7 && !strcmp(navs_stage, "armed"));
    assert(navs_site_state(NAVS_START_SITE) == 1 && navs_site_state(NAVS_STEP_SITE) == 1 && navs_owned() &&
           navs_check() && navs_page_ok());
    assert(navs_pins()); /* the view keeps the pins */
    { /* both sites still call [rip+disp32]: their disp now reaches our slots, which hold our stubs; the stubs pass rbp / rbx */
        for (unsigned k = 0; k < 2; k++) {
            const unsigned site = k ? NAVS_STEP_SITE : NAVS_START_SITE;
            int32_t d;
            memcpy(&d, X4P(site) + 2, 4);
            void *slot_value;
            memcpy(&slot_value, X4P(site) + 6 + d, 8);
            assert(X4P(site)[0] == 0xff && X4P(site + 1)[0] == 0x15 &&
                   X4P(site) + 6 + d == navs_page + (k ? NAVS_SLOT_STEP : NAVS_SLOT_START));
            assert(slot_value == navs_page + (k ? NAVS_STUB_STEP : NAVS_STUB_START));
            assert(!memcmp(navs_page + (k ? NAVS_STUB_STEP : NAVS_STUB_START),
                           k ? "\x48\x89\xda" : "\x48\x89\xea", 3));
            void *fn;
            memcpy(&fn, navs_page + (k ? NAVS_STUB_STEP : NAVS_STUB_START) + 3 + 6, 8);
            assert(fn == (k ? (void *)navs_step : (void *)navs_start));
            unsigned char viewed[6];
            assert(read_local(X4P(site), viewed, 6));
            int32_t v;
            memcpy(&v, viewed + 2, 4);
            assert(X4REL(site + 6u, v) == NAVS_QPC_SLOT);
        }
    }
    assert(navs_arm("steps", 0) && !navs_arm("observe", 0) &&
           !navs_arm("steps", 5)); /* the setup's repeat: the same only */
    /* the watch: the entry jumps to our stub, the trampoline replays the seven bytes and resumes at 0x108cc07 */
    stats.issued = 1;
    assert(!navs_watch_arm(1, 100) && !strcmp(navs_stage, "watch_state"));
    stats.issued = 0;
    assert(navs_watch_arm(1, 100) && navs_wrapped && navs_entry_state() == 1 && navs_owned() && navs_pins());
    {
        int32_t r;
        memcpy(&r, X4P(NAVS_SEARCH) + 1, 4);
        assert(X4P(NAVS_SEARCH)[0] == 0xe9 && X4P(NAVS_SEARCH) + 5 + r == navs_page + NAVS_ENTRY_STUB &&
               !memcmp(navs_page + NAVS_TRAMP, navs_original, 7));
        void *resume;
        memcpy(&resume, navs_page + NAVS_TRAMP + 7 + 6, 8);
        assert(resume == (void *)(X4P(NAVS_RESUME)));
    }
    assert(navs_watch_arm(1, 100) && !navs_watch_arm(1, 101));
    /* a foreign change of a site fails the tick check */
    {
        int32_t ours;
        memcpy(&ours, X4P(NAVS_STEP_SITE) + 2, 4);
        const int32_t other = ours + 8;
        assert(view_cas_bytes(NAVS_STEP_SITE + 2, (const unsigned char *)&ours, (const unsigned char *)&other,
                              4) &&
               !navs_owned() && !navs_check() && !strcmp(navs_stage, "site_changed"));
        assert(view_cas_bytes(NAVS_STEP_SITE + 2, (const unsigned char *)&other, (const unsigned char *)&ours,
                              4) &&
               navs_owned());
        navs_failures = 0;
        assert(navs_check());
    }
    navs_restore();
    assert(!navs_installed && navs_restored && !navs_wrapped && navs_mode == NAVS_OFF &&
           !strcmp(navs_stage, "restored") && !navs_any);
    assert(navs_site_state(NAVS_START_SITE) == 0 && navs_site_state(NAVS_STEP_SITE) == 0 &&
           navs_entry_state() == 0 && navs_pins());
    stats.active = sa;
    stats.issued = si;
    ui_thread = su;
    boot_mode = sb;
    VirtualFree(navs_page, 0, MEM_RELEASE);
    navs_page = saved;
    navs_restored = 0;
    navs_stage = "idle";
    navs_from = navs_to = 0;
    navs_rows = 0;
    navs_searches = navs_steps = navs_stops = navs_timeouts = navs_max_steps = navs_max_free = navs_failures =
            navs_calls_seen = 0;
    navs_rate = NAVS_RATE;
    VirtualFree(image, 0, MEM_RELEASE);
    image = prior;
    printf("nav search native image: the loop and the search pinned with the ten calls (tamper refused), the run-time seconds per "
           "tick required, both counter calls redirected through our slots (the view keeps X4's bytes), the setup's repeat, the "
           "entry wrapper armed with its trampoline, a foreign change fails the tick check, restored PASS\n");
}
