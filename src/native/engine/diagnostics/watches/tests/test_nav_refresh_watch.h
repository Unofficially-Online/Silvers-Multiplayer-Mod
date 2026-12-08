/* native_gate_nav_refresh_watch (diagnostics/watches/nav_refresh_watch.h, on the hook of
 * determinism/navigation/nav_local_hold.h): the refresh prediction (the original's own test), the
 * row, the sink; on the executable's bytes the entry armed, owned, the view keeping the pins over RefreshFromPathingState,
 * a foreign entry failing the tick check, restored. The hook's call into the game is not executed here. */
static char tnrw_rows[4096];
static size_t tnrw_length;
static void tnrw_sink(const char *text, int n) {
    assert(n > 0 && tnrw_length + (size_t)n < sizeof(tnrw_rows));
    memcpy(tnrw_rows + tnrw_length, text, (size_t)n);
    tnrw_length += (size_t)n;
    tnrw_rows[tnrw_length] = 0;
}
static void test_nav_refresh_watch(void) {
    _Alignas(16) unsigned char nav[0x100], owner[0x10];
    memset(nav, 0, sizeof(nav));
    memset(owner, 0, sizeof(owner));
    const uint64_t id = 0x0000000000a1b2c3ull;
    memcpy(owner + 8, &id, 8);
    unsigned char *op = owner;
    memcpy(nav + NRW_OWNER, &op, 8);
    double stamp = 38.5;
    uint32_t cursor = 0;
    memcpy(nav + NRW_STAMP, &stamp, 8);
    memcpy(nav + NRW_CURSOR, &cursor, 4);
    nrw_before b;
    nrw_read_before(nav, 1, 1, 38.6, &b);
    assert(b.ok && b.refresh && b.owner == id && b.cursor == 0 && b.stamp == 38.5);
    nrw_read_before(nav, 0, 1, 38.6, &b);
    assert(b.ok && !b.refresh); /* the cursor is current */
    nrw_read_before(nav, 1, 1, 38.5, &b);
    assert(b.ok && !b.refresh); /* not past the stamp */
    {
        const double nan = __builtin_nan("");
        nrw_read_before(nav, 1, 1, nan, &b);
        assert(b.ok && !b.refresh);
    } /* unordered: jbe skips */
    nrw_read_before(nav, 1, 0, 0.0, &b);
    assert(b.ok && !b.refresh && !b.have_now); /* no TLS block yet */
    nrw_read_before(NULL, 1, 1, 38.6, &b);
    assert(!b.ok && !b.refresh);
    /* the row: both times as bits, '-' without the thread's time, won */
    char row[320];
    nrw_read_before(nav, 1, 1, 38.6, &b);
    int n = nrw_row(row, sizeof(row), 1049, 0, 0x5ca2b3, &b, 0, "");
    assert(n > 0 && !strstr(row, " frames="));
    char want[200];
    uint64_t sb, nb;
    memcpy(&sb, &b.stamp, 8);
    memcpy(&nb, &b.now, 8);
    snprintf(
            want, sizeof(want),
            "ui=0 caller=5ca2b3 nav=0000000000a1b2c3 sel=1 cursor_before=0 t_before=%016llx now=%016llx won=0",
            (unsigned long long)sb, (unsigned long long)nb);
    assert(strstr(row, "[X4LAN] NATIVE_GATE NAV_REFRESH tick=1049 thread=") && strstr(row, want) &&
           row[n - 2] == '\r' && row[n - 1] == '\n');
    b.have_now = 0;
    n = nrw_row(row, sizeof(row), 7, 1, 0, &b, 1, "");
    assert(n > 0 && strstr(row, " now=- won=1"));
    {
        char frames[NRW_FRAMES * 12 + 4];
        nrw_frames(frames, sizeof(frames));
        assert(strlen(frames) < sizeof(frames)); /* runs; the test binary's frames are not X4's */
        char wide[512];
        assert(nrw_row(wide, sizeof(wide), 7, 1, 0, &b, 1, "ea5a90,3df3f0") > 0 &&
               strstr(wide, " won=1 frames=ea5a90,3df3f0\r\n"));
    }
    /* the sink at the tick check's flush */
    nrw_sink = tnrw_sink;
    tnrw_length = 0;
    nrw_append(row, n);
    assert(nrw_rows == 1 && !tnrw_length);
    nrw_flush();
    assert(tnrw_length == (size_t)n && !nrw_used);
    nrw_flush();
    assert(tnrw_length == (size_t)n);
    nrw_sink = NULL;
    free(nrw_buffer);
    nrw_buffer = NULL;
    nrw_used = nrw_capacity = 0;
    nrw_rows = 0;
    {
        char out[400];
        assert(nrw_status(out, sizeof(out)) > 0 &&
               strstr(out, "installed=0 restored=0 stage=idle window=0:0 owner=0 "));
    }
    /* another window: only for an installed watch, the same checks as the arming's */
    assert(!nrw_window(10, 20) && !nrw_from && !nrw_to);
    nrw_installed = 1;
    assert(!nrw_window(10, 20)); /* the hook in place for the hold alone: no watch window to move */
    nrw_watching = 1;
    assert(!nrw_window(0, 5) && !nrw_window(9, 8) && !nrw_window(1.5, 4) && nrw_window(3489, 3497) &&
           nrw_from == 3489 && nrw_to == 3497);
    nrw_installed = 0;
    nrw_watching = 0;
    nrw_from = nrw_to = 0;
    printf("nav refresh watch: the refresh prediction (stamp, cursor, unordered time, no TLS), the row (times as bits, won), the sink PASS\n");
}
static void test_nav_refresh_watch_native_image(const char *path) {
    unsigned char *prior = image, *saved = nrw_page;
    image = test_pmath_map(path);
    nrw_page = NULL;
    assert(nrw_pins() && nrw_state() == 0 && !memcmp(X4P(NRW_ENTRY), nrw_original, 5));
    X4P(NRW_ENTRY + 0x80)[0] ^= 1;
    assert(!nrw_pins());
    X4P(NRW_ENTRY + 0x80)[0] ^= 1;
    /* the facts the hook's prediction mirrors: the stamp and cursor compares, the stores, the selector's address */
    assert(!memcmp(X4P(0xea2a5b), "\x66\x0f\x2f\x87\xc0\x00\x00\x00\x0f\x86",
                   10)); /* comisd xmm0,[rdi+0xc0]; jbe */
    {
        int32_t d;
        memcpy(&d, X4P(0xea2a6b), 4);
        assert(X4REL(0xea2a6fu, d) == NRW_SELECTOR && !memcmp(X4P(0xea2a69), "\x8b\x05", 2));
    }
    assert(!memcmp(X4P(0xea2a6f), "\x3b\x87\xc8\x00\x00\x00\x0f\x84", 8)); /* cmp eax,[rdi+0xc8]; je */
    assert(!memcmp(X4P(0xea2aa6), "\xf2\x0f\x11\x87\xc0\x00\x00\x00", 8) &&
           !memcmp(X4P(0xea2ab3), "\x89\x87\xc8\x00\x00\x00", 6));
    const uint32_t sa = stats.active;
    const uint64_t si = stats.issued;
    const DWORD su = ui_thread;
    const int sb = boot_mode;
    stats.active = 1;
    stats.issued = 0;
    ui_thread = GetCurrentThreadId();
    boot_mode = 0;
    assert(!nrw_arm(0, 3) && !strcmp(nrw_stage, "window"));
    stats.issued = 4;
    assert(!nrw_arm(1040, 1060) && !strcmp(nrw_stage, "state"));
    stats.issued = 0;
    assert(nrw_arm(1040, 1060) && nrw_installed && nrw_state() == 1 && nrw_owned() && nrw_check() &&
           !strcmp(nrw_stage, "armed"));
    assert(nrw_arm(1040, 1060) && !nrw_arm(1040, 1061) &&
           !nrw_arm(1039, 1060)); /* again: the same window answers 1, another is refused */
    assert(nrw_from == 1040 && nrw_to == 1060 && !strcmp(nrw_stage, "armed"));
    /* the view: the hook's pin and the 537-byte pins of the join and the world hash over the function pass */
    assert(nrw_pins() && X4P(NRW_ENTRY)[0] == 0xe9 && hash_ok(X4P(NRW_ENTRY), NRW_SIZE, NRW_SHA));
    {
        unsigned char viewed[8];
        assert(read_local(X4P(NRW_ENTRY) - 1, viewed, 8) && !memcmp(viewed + 1, nrw_original, 5));
    }
    {
        char out[400];
        assert(nrw_status(out, sizeof(out)) > 0 &&
               strstr(out, "installed=1 restored=0 stage=armed window=1040:1060"));
    }
    {
        unsigned char ours[5];
        memcpy(ours, X4P(NRW_ENTRY), 5);
        unsigned char other[5] = {0xe9, 1, 0, 0, 0};
        assert(view_cas_bytes(NRW_ENTRY, ours, other, 5) && !nrw_owned() && !nrw_check() &&
               !strcmp(nrw_stage, "site_changed"));
        assert(view_cas_bytes(NRW_ENTRY, other, ours, 5) && nrw_owned() && !nrw_check());
        nrw_failures = 0;
        assert(nrw_check());
    }
    nrw_restore();
    assert(!nrw_installed && nrw_restored && nrw_state() == 0 && !strcmp(nrw_stage, "restored") && !nrw_any &&
           nrw_pins());
    assert(!nrw_watching && !nlh_on);
    /* the hold first (the session default), the watch after it on the same hook: one entry patch, both users */
    nrw_from = nrw_to = 0;
    stats.issued = 3;
    assert(!nlh_arm() && !strcmp(nlh_stage, "state") && !nrw_installed);
    stats.issued = 0;
    assert(nlh_arm() && nlh_on && nrw_installed && !nrw_watching && nrw_state() == 1 && nrw_owned() &&
           nrw_check() && !strcmp(nlh_stage, "armed"));
    assert(nrw_selector == (volatile uint32_t *)(X4P(NRW_SELECTOR)));
    assert(nlh_arm() && nrw_state() == 1); /* again: 1, nothing changes */
    assert(nrw_arm(2000, 2010) && nrw_watching && nrw_from == 2000 && nrw_to == 2010 && nrw_state() == 1 &&
           nrw_owned());
    assert(nrw_arm(2000, 2010) && !nrw_arm(2000, 2011));
    {
        char out[400];
        assert(nlh_status(out, sizeof(out)) > 0 &&
               strstr(out, "on=1 stage=armed installed=1 held=0 ticks=0 "));
    }
    nrw_restore();
    assert(!nrw_installed && !nrw_watching && !nlh_on && nrw_state() == 0 && !strcmp(nlh_stage, "restored") &&
           nrw_pins());
    nlh_stage = "idle";
    stats.active = sa;
    stats.issued = si;
    ui_thread = su;
    boot_mode = sb;
    VirtualFree(nrw_page, 0, MEM_RELEASE);
    nrw_page = saved;
    nrw_restored = 0;
    nrw_stage = "idle";
    nrw_from = nrw_to = 0;
    nrw_calls_ui = nrw_calls_other = nrw_refresh_ui = nrw_refresh_other = nrw_lost = nrw_rows = nrw_dropped =
            nrw_failures = 0;
    VirtualFree(image, 0, MEM_RELEASE);
    image = prior;
    printf("nav refresh watch native image: RefreshFromPathingState 0xea2a20 pinned (tamper refused), its compares and stores as the prediction reads them, "
           "window/state refusals, armed/owned (the view keeps both pins), a foreign entry fails the tick check, restored; the local hold "
           "installs the same entry, the watch then opens its window on it, one restore ends both PASS\n");
}

/* native_gate_nav_local_hold (determinism/navigation/nav_local_hold.h): which phases are this client's own, the hold's
 * decision (the original's test, counts, rows), and the 19800 split replayed on synthetic controllers: the path
 * determinism walk's stamp hash of a client whose view reads a ship between the bank swap and the walk, with the hold off
 * and on (determinism/navigation/tests/test_path_determinism.h's batch and stamp rule). No native code is executed. */
static void
tnlh_entry(void *controller) { /* the hooked entry: the hold's question, then the original's stamp rule */
    const unsigned scope = nlh_on ? nlh_scope() : NLH_NONE;
    if (scope) {
        double now;
        memcpy(&now, test_pd_tls + 0x300, 8);
        nrw_before b;
        if (nlh_hold((const unsigned char *)controller, scope, test_pd_bank, 1, now, stats.issued, 0x3df540,
                     &b)) {
            return;
        }
    }
    test_pd_refresh(controller);
}
/* One client: the walk (bank 1, time 6.0), the swap (bank 0), then the view's reader of ship `read` at reader_time in
 * slot 6 (local) or in the step (not local), then the next walk (6.5): its stamp hash, and how many it found current. */
static uint64_t tnlh_client(test_pd_ship *ships, unsigned n, unsigned char *manager, unsigned char *tls,
                            int read, double reader_time, int local, int damage, uint64_t *current) {
    for (unsigned i = 0; i < n; i++) {
        double loaded = 1.0;
        memcpy(ships[i].controller + 0xc0, &loaded, 8);
        *(uint32_t *)(ships[i].controller + 0xc8) = 0;
    }
    path_det_seq_valid = 0;
    path_det_items_valid = 0;
    test_pd_tls = tls;
    double before = 5.0;
    memcpy(tls + 0x300, &before, 8);
    test_pd_now = 6.0;
    test_pd_bank = 1;
    test_pd_calls = 0;
    assert(path_det_refresh_frame(tnlh_entry, test_pd_sync, manager, tls, X4P(PATH_DET_NAV_VTABLE),
                                  &test_pd_bank));
    test_pd_bank = 0; /* WaitAndSwapBuffers in slot 3 */
    if (read >= 0) {
        memcpy(tls + 0x300, &reader_time, 8);
        test_pd_calls = 0;
        if (local) {
            uirep_ui_depth = 1;
        }
        if (damage) {
            hitn_apply_depth = 1;
        }
        tnlh_entry(ships[read].controller);
        uirep_ui_depth = 0;
        hitn_apply_depth = 0;
    }
    test_pd_now = 6.5;
    test_pd_calls = 0;
    const uint64_t current_before = path_det_current;
    assert(path_det_refresh_frame(tnlh_entry, test_pd_sync, manager, tls, X4P(PATH_DET_NAV_VTABLE),
                                  &test_pd_bank));
    *current = path_det_current - current_before;
    return path_det_stamp_hash;
}
static void test_nav_local_hold(void) {
    const DWORD su = ui_thread, me = GetCurrentThreadId();
    const uint64_t si = stats.issued;
    /* the phases: uirep_local_phase's set and a client-only view call, on the UI thread only, the claims' damage excepted */
    ui_thread = me;
    assert(nlh_scope() == NLH_NONE);
    uirep_ui_depth = 1;
    assert(nlh_scope() == NLH_UI);
    pres_open = 1;
    assert(nlh_scope() == NLH_PRESENT);
    pres_open = 0;
    render_rng_in_slot = 1;
    assert(nlh_scope() == NLH_RENDER);
    render_rng_in_slot = 0;
    uirep_dispatch_depth = 1;
    assert(nlh_scope() == NLH_DISPATCH);
    uirep_dispatch_depth = 0;
    rid_scope_thread = me;
    assert(nlh_scope() == NLH_VIEW);
    rid_scope_thread = me + 1;
    assert(nlh_scope() == NLH_UI);
    rid_scope_thread = 0;
    hitn_apply_depth = 1;
    assert(nlh_scope() == NLH_NONE);
    hitn_apply_depth = 0;
    ui_thread = me + 1;
    assert(nlh_scope() == NLH_NONE);
    ui_thread = me; /* any other thread: the simulation's workers */
    uirep_ui_depth = 0;
    assert(nlh_scope() == NLH_NONE);
    /* the decision: only a call that would refresh is held; counted by tick and phase; a row per new (owner, caller) */
    _Alignas(16) unsigned char nav[0x100], owner[0x10];
    memset(nav, 0, sizeof(nav));
    memset(owner, 0, sizeof(owner));
    const uint64_t id = 0x16663bull;
    memcpy(owner + 8, &id, 8);
    unsigned char *op = owner;
    memcpy(nav + NRW_OWNER, &op, 8);
    double stamp = 1050.6;
    uint32_t cursor = 1;
    memcpy(nav + NRW_STAMP, &stamp, 8);
    memcpy(nav + NRW_CURSOR, &cursor, 4);
    nlh_held = nlh_ticks = nlh_tick_last = nlh_first_tick = nlh_first_owner = nlh_last_owner = 0;
    nlh_pairs = 0;
    memset(nlh_scopes, 0, sizeof(nlh_scopes));
    nrw_sink = tnrw_sink;
    tnrw_length = 0;
    nrw_rows = 0;
    nrw_before b;
    assert(!nlh_hold(nav, NLH_NONE, 0, 1, 1050.7, 18440, 0x3df540, &b) && !nlh_held); /* not a local phase */
    assert(!nlh_hold(nav, NLH_UI, 1, 1, 1050.7, 18440, 0x3df540, &b) &&
           !nlh_held); /* the cursor is current */
    assert(!nlh_hold(nav, NLH_UI, 0, 1, 1050.6, 18440, 0x3df540, &b) && !nlh_held); /* not past the stamp */
    assert(!nlh_hold(nav, NLH_UI, 0, 0, 0.0, 18440, 0x3df540, &b) && !nlh_held); /* no TLS block */
    assert(!nlh_hold(nav, 6, 0, 1, 1050.7, 18440, 0x3df540, &b) && !nlh_held); /* no such phase */
    nlh_text_used = 0;
    assert(nlh_hold(nav, NLH_UI, 0, 1, 1050.7, 18440, 0x3df540, &b) && nlh_held == 1 && nlh_ticks == 1 &&
           nlh_first_tick == 18440 && nlh_first_owner == id && nlh_scopes[NLH_UI - 1] == 1 &&
           nlh_pairs == 1 && !nrw_rows && nlh_text_used);
    {
        double t;
        uint32_t c;
        memcpy(&t, nav + NRW_STAMP, 8);
        memcpy(&c, nav + NRW_CURSOR, 4);
        assert(t == 1050.6 && c == 1);
    } /* nothing written */
    const size_t one = nlh_text_used;
    assert(nlh_hold(nav, NLH_UI, 0, 1, 1050.7, 18440, 0x3df540, &b) && nlh_held == 2 && nlh_ticks == 1 &&
           nlh_pairs == 1 && nlh_text_used == one); /* same reader */
    assert(nlh_hold(nav, NLH_RENDER, 0, 1, 1050.74, 18441, 0x4a1c22, &b) && nlh_held == 3 && nlh_ticks == 2 &&
           nlh_tick_last == 18441 && nlh_scopes[NLH_RENDER - 1] == 1 && nlh_pairs == 2 &&
           nlh_text_used > one && !nrw_rows); /* another reader */
    { /* the probe's rows: one a line, without the log prefix (the probe's log adds it), taken once */
        static char rows[sizeof(nlh_text) + 1];
        const size_t n = nlh_take_rows(rows, sizeof(rows) - 1);
        rows[n] = 0;
        assert(n && !nlh_text_used && !nlh_take_rows(rows, sizeof(rows) - 1));
        assert(!strncmp(rows, "NAV_LOCAL_HOLD tick=18440 thread=", 33) &&
               strstr(rows, " caller=3df540 nav=000000000016663b sel=0 cursor_before=1 ") &&
               strstr(rows, " won=0 held=1 scope=ui") && strstr(rows, "\nNAV_LOCAL_HOLD tick=18441 ") &&
               strstr(rows, " held=1 scope=render") && rows[n - 1] == '\n' && !strchr(rows, '\r') &&
               !strstr(rows, "[X4LAN]"));
    }
    /* a watch window over the tick writes its own row, held=1 */
    tnrw_length = 0;
    tnrw_rows[0] = 0;
    nrw_watching = 1;
    nrw_from = 18440;
    nrw_to = 18450;
    nrw_owner_only = id;
    assert(nlh_hold(nav, NLH_PRESENT, 0, 1, 1050.77, 18442, 0x4a1c22, &b) && nlh_pairs == 2);
    nrw_flush();
    assert(strstr(tnrw_rows, "[X4LAN] NATIVE_GATE NAV_REFRESH tick=18442 ") &&
           strstr(tnrw_rows, " won=0 held=1 scope=present") && !strstr(tnrw_rows, "NAV_LOCAL_HOLD") &&
           !nlh_text_used);
    nrw_watching = 0;
    nrw_from = nrw_to = 0;
    nrw_owner_only = 0;
    {
        char out[400];
        assert(nlh_status(out, sizeof(out)) > 0 &&
               strstr(out,
                      "held=4 ticks=3 first=18440:16663b last=18442:16663b ui=2 dispatch=0 present=1 render=1 view=0 pairs=2"));
    }
    /* the pairs are bounded: NLH_ROWS rows at most */
    nrw_sink = NULL;
    for (unsigned i = 0; i < NLH_ROWS + 4; i++) {
        assert(nlh_hold(nav, NLH_UI, 0, 1, 1050.8, 18443, 0x500000 + i, &b));
    }
    {
        unsigned lines = 0;
        for (size_t i = 0; i < nlh_text_used; i++) {
            lines += nlh_text[i] == '\n';
        }
        assert(nlh_pairs == NLH_ROWS && lines == NLH_ROWS - 2);
    }
    nlh_text_used = 0;
    free(nrw_buffer);
    nrw_buffer = NULL;
    nrw_used = nrw_capacity = 0;
    nrw_rows = nrw_dropped = 0;
    /* The 19800 split, synthetic: three batched ships (saved IDs 990, 980, 970); the view of client B reads ship 1 between the
     * swap and the walk at its own time (6.25). Hold off: one more current, the stamp hash parts (as client 2 from 18440).
     * Hold on: B equals A. A reader in the step (not a local phase) or in the claims' damage still refreshes: that is the
     * simulation's, the same on every client. */
    static test_pd_ship ships[3];
    static unsigned char manager[0x220], batch[0x20], sentinel[0x18], tls[0x400];
    memset(manager, 0, sizeof(manager));
    memset(batch, 0, sizeof(batch));
    memset(sentinel, 0, sizeof(sentinel));
    memset(tls, 0, sizeof(tls));
    *(uint64_t *)(batch + 8) = 3;
    *(unsigned char **)(batch + 0x10) = sentinel;
    *(unsigned char **)(sentinel + 8) = ships[0].node;
    const uint64_t ids[3] = {10, 20, 30};
    for (unsigned i = 0; i < 3; i++) {
        test_pd_link(&ships[i], ids[i], sentinel, i + 1 < 3 ? ships[i + 1].node : sentinel);
    }
    *(unsigned char **)(manager + 0x180) = batch;
    *(unsigned char **)(manager + 0x188) = batch + 0x20;
    world_identity_entry *identities = calloc(WORLD_IDENTITY_CAPACITY, sizeof(*identities));
    assert(identities);
    world_identity_entry *prior = world_identities;
    LONG64 prior_count = world_identity_count;
    world_identities = identities;
    world_identity_count = 0;
    for (unsigned i = 0; i < 3; i++) {
        assert(world_identity_record(ids[i], 1000 - ids[i]));
    }
    stats.issued = 18440;
    nlh_held = 0;
    nlh_pairs = 0;
    nrw_sink = NULL;
    uint64_t current = 0;
    nlh_on = 0;
    const uint64_t a = tnlh_client(ships, 3, manager, tls, -1, 0.0, 0, 0, &current);
    assert(current == 0);
    const uint64_t b_off = tnlh_client(ships, 3, manager, tls, 1, 6.25, 1, 0, &current);
    assert(current == 1 && b_off != a);
    nlh_on = 1;
    const uint64_t b_on = tnlh_client(ships, 3, manager, tls, 1, 6.25, 1, 0, &current);
    assert(current == 0 && b_on == a && nlh_held == 1);
    {
        double t;
        memcpy(&t, ships[1].controller + 0xc0, 8);
        assert(t == 6.5 && *(uint32_t *)(ships[1].controller + 0xc8) == 0);
    } /* the walk's stamp */
    const uint64_t a_on = tnlh_client(ships, 3, manager, tls, -1, 0.0, 0, 0, &current);
    assert(current == 0 && a_on == a); /* the walk itself passes */
    const uint64_t step = tnlh_client(ships, 3, manager, tls, 1, 6.25, 0, 0, &current);
    assert(current == 1 && step == b_off && nlh_held == 1);
    const uint64_t damage = tnlh_client(ships, 3, manager, tls, 1, 6.25, 1, 1, &current);
    assert(current == 1 && damage == b_off && nlh_held == 1);
    nlh_on = 0;
    nlh_held = 0;
    nlh_pairs = 0;
    nlh_ticks = nlh_tick_last = nlh_first_tick = nlh_first_owner = nlh_last_owner = 0;
    memset(nlh_scopes, 0, sizeof(nlh_scopes));
    nlh_text_used = 0;
    world_identities = prior;
    world_identity_count = prior_count;
    free(identities);
    path_det_seq_valid = 0;
    path_det_items_valid = 0;
    stats.issued = si;
    ui_thread = su;
    printf("nav local hold: the client's own phases (slot 6, the dispatch, a presentation scope, the render, a view call; not the claims' damage, "
           "not another thread), only a refreshing call held and nothing written, counts and bounded reader rows, a watch row held=1; "
           "the 19800 split on synthetic controllers: a view reader between the swap and the walk parts the stamp hash with the hold off, "
           "equals the clean client's with it on, a step reader still refreshes PASS\n");
}

/* native_gate_nav_store_owner and native_gate_nav_stores (diagnostics/watches/nav_refresh_watch.h NAV_STORES): the per-thread counts
 * (slots, callers, batched split by the walk's set, rows, status), the owner's decision (the walk's thread stores, any
 * other is held; every call held before the first walk), and the 12600 split replayed on synthetic controllers: three
 * batched ships and one in no batch (attention 2); a pass thread reads the unbatched ship between two walks on one
 * client only, at its own time, one step ahead. Rule off: that ship's stamp differs between the clients (the census'
 * timing root), the walk's stamp hash does not see it (it is not walked). Rule on: held, nothing written, both equal;
 * the MoveWorker's own reader still stores, the same on both. No native code is executed. */
static DWORD tnst_thread;
static void tnst_entry(
        void *controller) { /* the hook's NAV_STORES part for thread tnst_thread, then the original's stamp rule */
    if ((nst_counting || nst_owner_on) && !nst_walk_call(tnst_thread)) {
        double now;
        memcpy(&now, test_pd_tls + 0x300, 8);
        nrw_before b;
        nrw_read_before((const unsigned char *)controller, test_pd_bank, 1, now, &b);
        if (b.ok && b.refresh) {
            const int held = nst_holds(tnst_thread);
            if (nst_counting) {
                nst_note(tnst_thread, 0x8c06d0, (uintptr_t)controller, held, stats.issued);
            }
            if (held) {
                return;
            }
        }
    }
    test_pd_refresh(controller);
}
/* One client: the walk at 6.0 (bank 1, the walk's thread), the swap (bank 0), then reader (pass: thread 7002 at 6.25;
 * step: the walk's thread at 6.25) on the unbatched ship, then the next walk (6.5). The unbatched ship's stamp and cursor. */
static void tnst_client(test_pd_ship *ships, test_pd_ship *lazy, unsigned char *manager, unsigned char *tls,
                        int reader, double *stamp, uint32_t *cursor) {
    for (unsigned i = 0; i < 3; i++) {
        double loaded = 1.0;
        memcpy(ships[i].controller + 0xc0, &loaded, 8);
        *(uint32_t *)(ships[i].controller + 0xc8) = 0;
    }
    {
        double loaded = 5.0;
        memcpy(lazy->controller + 0xc0, &loaded, 8);
        *(uint32_t *)(lazy->controller + 0xc8) = 1;
    }
    path_det_seq_valid = 0;
    path_det_items_valid = 0;
    test_pd_tls = tls;
    double before = 5.0;
    memcpy(tls + 0x300, &before, 8);
    test_pd_now = 6.0;
    test_pd_bank = 1;
    test_pd_calls = 0;
    path_det_walk_thread = 7001;
    path_det_walking = 1;
    tnst_thread = 7001;
    assert(path_det_refresh_frame(tnst_entry, test_pd_sync, manager, tls, X4P(PATH_DET_NAV_VTABLE),
                                  &test_pd_bank));
    path_det_walking = 0;
    test_pd_bank = 0; /* the swap */
    if (reader) {
        const double at = 6.25;
        memcpy(tls + 0x300, &at, 8);
        test_pd_calls = 0; /* the reader's own time, between the steps */
        tnst_thread = reader == 1 ? 7002 : 7001;
        tnst_entry(lazy->controller);
        memcpy(tls + 0x300, &before, 8);
    }
    test_pd_now = 6.5;
    test_pd_calls = 0;
    tnst_thread = 7001;
    path_det_walking = 1;
    assert(path_det_refresh_frame(tnst_entry, test_pd_sync, manager, tls, X4P(PATH_DET_NAV_VTABLE),
                                  &test_pd_bank));
    path_det_walking = 0;
    memcpy(stamp, lazy->controller + 0xc0, 8);
    *cursor = *(uint32_t *)(lazy->controller + 0xc8);
}
static void test_nav_store_owner(void) {
    const DWORD saved_walk = path_det_walk_thread;
    const uint64_t si = stats.issued;
    memset(nst_slots, 0, sizeof(nst_slots));
    nst_full = 0;
    /* the owner's decision: the walk's thread stores; any other thread is held; before the first walk, every thread */
    nst_owner_on = 1;
    path_det_walk_thread = 0;
    assert(nst_holds(5) && nst_holds(6));
    path_det_walk_thread = 5;
    assert(!nst_holds(5) && nst_holds(6));
    path_det_walking = 1;
    assert(nst_walk_call(5) && !nst_walk_call(6));
    path_det_walking = 0;
    assert(!nst_walk_call(5));
    nst_owner_on = 0;
    assert(!nst_holds(6));
    /* the counts: a slot per thread, stored or held, callers (four, then other), the batched split by the walk's set */
    static unsigned char a[8], b[8], c[8];
    path_det_set_on = 0;
    assert(path_det_set_has((uintptr_t)a) == -1);
    path_det_set_on = 1;
    {
        path_det_item items[2];
        memset(items, 0, sizeof(items));
        items[0].controller = b;
        items[1].controller = a;
        path_det_set_publish(items, 2);
    }
    assert(path_det_set_has((uintptr_t)a) == 1 && path_det_set_has((uintptr_t)b) == 1 &&
           path_det_set_has((uintptr_t)c) == 0);
    stats.issued = 12497;
    nst_note(7002, 0x8c06d0, (uintptr_t)c, 0, 12497);
    nst_note(7002, 0x8c06d0, (uintptr_t)a, 1, 12498);
    for (unsigned i = 0; i < 6; i++) {
        nst_note(7002, 0xef2e90 + i, (uintptr_t)c, 1, 12499);
    }
    nst_note(7003, 0xd8a680, (uintptr_t)c, 1, 0);
    const nst_slot *p = nst_slot_for(7002), *q = nst_slot_for(7003);
    assert(p && q && p != q && p->stores == 1 && p->held == 7 && p->batched == 1 && p->unbatched == 7 &&
           !p->unknown && p->first_tick == 12497 && p->last_tick == 12499);
    assert(p->caller[0] == 0x8c06d0 && p->caller_n[0] == 2 && p->caller[1] == 0xef2e90 &&
           p->caller_n[3] == 1 && p->caller_other == 3);
    assert(q->held == 1 && q->first_tick == 1 && !strcmp(q->name, "-"));
    {
        char rows[NST_THREADS * 360];
        const size_t n = nst_rows(rows, sizeof(rows), 12600);
        rows[n] = 0;
        assert(!strncmp(rows, "NAV_STORES_THREAD tick=12600 thread=7002 ", 41) &&
               strstr(rows,
                      "thread=7002 name=- role=- stores=1 held=7 batched=1 unbatched=7 unknown=0 first=12497 last=12499 callers=8c06d0:2,ef2e90:1,ef2e91:1,ef2e92:1 other=3\n") &&
               strstr(rows, "\nNAV_STORES_THREAD tick=12600 thread=7003 name=- role=- stores=0 held=1 ") &&
               rows[n - 1] == '\n');
    }
    path_det_walk_thread = 5;
    {
        char out[300];
        assert(nst_status(out, sizeof(out)) > 0 &&
               strstr(out, "walk_thread=5 threads=2 full=0 stores=1 held=8 unbatched=8"));
    }
    for (DWORD t = 9000; t < 9000 + NST_THREADS; t++) {
        nst_note(t, 1, (uintptr_t)c, 0, 1);
    }
    assert(nst_full == 2 &&
           !nst_slot_for(99999)); /* two threads past the table (7002 and 7003 hold two slots) */
    memset(nst_slots, 0, sizeof(nst_slots));
    nst_full = 0;
    path_det_set_on = 0;
    /* The 12600 split, synthetic: ships 10, 20, 30 batched; ship 40 in no batch (the walk never stamps it). */
    static test_pd_ship ships[3], lazy;
    static unsigned char manager[0x220], batch[0x20], sentinel[0x18], tls[0x400];
    memset(manager, 0, sizeof(manager));
    memset(batch, 0, sizeof(batch));
    memset(sentinel, 0, sizeof(sentinel));
    memset(tls, 0, sizeof(tls));
    *(uint64_t *)(batch + 8) = 3;
    *(unsigned char **)(batch + 0x10) = sentinel;
    *(unsigned char **)(sentinel + 8) = ships[0].node;
    const uint64_t ids[3] = {10, 20, 30};
    for (unsigned i = 0; i < 3; i++) {
        test_pd_link(&ships[i], ids[i], sentinel, i + 1 < 3 ? ships[i + 1].node : sentinel);
    }
    test_pd_link(&lazy, 40, NULL, NULL);
    *(unsigned char **)(manager + 0x180) = batch;
    *(unsigned char **)(manager + 0x188) = batch + 0x20;
    world_identity_entry *identities = calloc(WORLD_IDENTITY_CAPACITY, sizeof(*identities));
    assert(identities);
    world_identity_entry *prior = world_identities;
    LONG64 prior_count = world_identity_count;
    world_identities = identities;
    world_identity_count = 0;
    for (unsigned i = 0; i < 3; i++) {
        assert(world_identity_record(ids[i], 1000 - ids[i]));
    }
    assert(world_identity_record(40, 960));
    double sa, sb;
    uint32_t ca, cb;
    nst_owner_on = 0;
    nst_counting = 1;
    tnst_client(ships, &lazy, manager, tls, 0, &sa, &ca);
    const uint64_t walk_a = path_det_stamp_hash;
    tnst_client(ships, &lazy, manager, tls, 1, &sb, &cb);
    assert(sa == 5.0 && ca == 1 && sb == 6.25 && cb == 0 &&
           path_det_stamp_hash == walk_a); /* parted, and the walk does not see it */
    {
        const nst_slot *s = nst_slot_for(7002);
        assert(s->stores == 1 && !s->held && s->unknown == 1);
    }
    memset(nst_slots, 0, sizeof(nst_slots));
    nst_owner_on = 1;
    tnst_client(ships, &lazy, manager, tls, 1, &sb, &cb);
    assert(sb == sa && cb == ca && path_det_stamp_hash == walk_a); /* held: nothing written, equal */
    {
        const nst_slot *s = nst_slot_for(7002);
        assert(s->held == 1 && !s->stores);
    }
    tnst_client(ships, &lazy, manager, tls, 2, &sb, &cb);
    double sc;
    uint32_t cc;
    tnst_client(ships, &lazy, manager, tls, 2, &sc, &cc);
    assert(sb == 6.25 && cb == 0 && sc == sb && cc == cb); /* the MoveWorker's reader stores, alike */
    nst_owner_on = 0;
    nst_counting = 0;
    memset(nst_slots, 0, sizeof(nst_slots));
    nst_full = 0;
    world_identities = prior;
    world_identity_count = prior_count;
    free(identities);
    path_det_seq_valid = 0;
    path_det_items_valid = 0;
    path_det_walk_thread = saved_walk;
    path_det_walking = 0;
    stats.issued = si;
    printf("nav store owner: only the walk's thread stores (every thread held before the first walk), counts per thread (stored, held, "
           "batched split, callers, rows, status, a full table); the 12600 split on synthetic controllers: a pass thread's read of a "
           "ship in no batch parts its stamp with the rule off (the walk's hash blind to it), is held with it on, the MoveWorker's read "
           "stores alike PASS\n");
}
