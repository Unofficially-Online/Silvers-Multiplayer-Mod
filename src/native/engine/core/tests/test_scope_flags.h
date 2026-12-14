/* core/scope_flags.h on X4.exe (a mapped copy): the three entries' pins, the install with the pins' view, X4's own
 * render Move run through the wrapper and its trampoline, the counts, the questions, the comparison and the restore. */
static unsigned char *test_pmath_map(const char *path); /* determinism/float/tests/test_portable_math.h */
static LONG test_scf_seen[SCF_HOOKS];
static unsigned test_scf_calls[SCF_HOOKS], test_scf_nest, test_scf_throw;
static uint64_t test_scf_plain(unsigned i, void *a, void *b, void *c, uint64_t d) {
    assert(a == (void *)0x1111 && b == (void *)0x2222 && c == (void *)0x3333 && d == 0x4444u);
    test_scf_seen[i] = scf_depth[i];
    ++test_scf_calls[i];
    if (test_scf_throw) {
        RaiseException(0xe0000001u, 0, 0, NULL);
    }
    if (test_scf_nest) {
        --test_scf_nest;
        (i == SCF_CAMERA ? scf_camera : scf_render)(a, b, c, d);
    }
    return 0x9000u + i;
}
static uint64_t test_scf_camera(void *a, void *b, void *c, void *d) {
    return test_scf_plain(SCF_CAMERA, a, b, c, (uint64_t)(uintptr_t)d);
}
static uint64_t test_scf_render(void *a, void *b, void *c, void *d) {
    return test_scf_plain(SCF_RENDER, a, b, c, (uint64_t)(uintptr_t)d);
}
static uint64_t test_scf_cache(void *a, uint64_t b, double c, uint64_t d) {
    assert(a == (void *)0x1111 && b == 7u && c == 0.375 && d == 0x4444u);
    test_scf_seen[SCF_CACHE] = scf_depth[SCF_CACHE];
    ++test_scf_calls[SCF_CACHE];
    return 0x9000u + SCF_CACHE;
}
static void *test_scf_frames[SCF_TOP_FRAMES];
static USHORT test_scf_frame_count;
static USHORT test_scf_capture(void **frames, unsigned capacity) {
    const USHORT n = test_scf_frame_count < capacity ? test_scf_frame_count : (USHORT)capacity;
    memcpy(frames, test_scf_frames, n * sizeof(*frames));
    return n;
}
static DWORD WINAPI test_scf_other(void *unused) {
    (void)unused;
    assert(scf_camera((void *)0x1111, (void *)0x2222, (void *)0x3333, 0x4444u) ==
           0x9000u + SCF_CAMERA); /* another thread: through, no count */
    assert(scf_quick(SCF_Q_VIEW) == 0 && scf_quick(SCF_Q_CACHE) == 0); /* and its questions walk */
    return 0;
}
static void test_scope_flags_native_image(const char *path) {
    unsigned char *prior = image;
    const DWORD saved_ui = ui_thread;
    const uint32_t saved_active = stats.active;
    const uint64_t saved_issued = stats.issued;
    const int saved_uirep = uirep_installed, saved_animl = animl_installed, saved_rule = animl_cache_rule;
    const LONG saved_probe = rid_probe_frame, saved_ui_depth = uirep_ui_depth;
    image = test_pmath_map(path);
    unsigned char first[SCF_HOOKS][8];
    for (unsigned i = 0; i < SCF_HOOKS; i++) {
        assert(hash_ok(X4P(scf_hooks[i].rva), scf_hooks[i].pin, scf_hooks[i].sha) &&
               !memcmp(X4P(scf_hooks[i].rva), scf_hooks[i].bytes, scf_hooks[i].prefix));
        assert(scf_hooks[i].prefix >= 5 && scf_hooks[i].prefix <= 8 &&
               scf_hooks[i].prefix + 14u <= SCF_STUB && X4P(scf_hooks[i].end) > X4P(scf_hooks[i].rva));
        memcpy(first[i], X4P(scf_hooks[i].rva), 8);
    }
    /* Nothing installed: every question walks, the frame's top does nothing. */
    assert(scf_quick(SCF_Q_VIEW) == 0 && scf_quick(SCF_Q_CACHE) == 0 && !scf_installed);
    scf_frame_top();
    assert(!scf_ready);
    /* The arm: the frame thread of a running session, modes 1 and 2 alone. */
    stats.active = 1;
    stats.issued = 77;
    ui_thread = GetCurrentThreadId() + 1;
    assert(!scf_arm(SCF_OFF) && !scf_arm(SCF_WALK) && !scf_arm(SCF_ON) && !strcmp(scf_stage, "state") &&
           !scf_installed);
    ui_thread = GetCurrentThreadId();
    stats.active = 0;
    assert(!scf_arm(SCF_ON));
    stats.active = 1;
    X4P(scf_hooks[SCF_CACHE].rva)[4] ^= 1;
    assert(!scf_arm(SCF_ON) && !strcmp(scf_stage, "pins") &&
           pin_failed_rva == scf_hooks[SCF_CACHE].rva); /* a changed entry */
    X4P(scf_hooks[SCF_CACHE].rva)[4] ^= 1;
    X4P(scf_hooks[SCF_CAMERA].rva)[0x20] ^= 1;
    assert(!scf_arm(SCF_ON) && !strcmp(scf_stage, "pins"));
    X4P(scf_hooks[SCF_CAMERA].rva)[0x20] ^= 1; /* a changed body */
    assert(scf_arm(SCF_ON) && scf_installed && scf_intact && !scf_ready && scf_mode == SCF_ON &&
           scf_owned() && !strcmp(scf_stage, "armed"));
    for (unsigned i = 0; i < SCF_HOOKS; i++) {
        const unsigned char *at = X4P(scf_hooks[i].rva), *stride = scf_stride(i);
        int32_t rel;
        const void *to;
        assert(at[0] == 0xe9);
        memcpy(&rel, at + 1, 4);
        assert(at + 5 + rel == stride + SCF_STUB &&
               !memcmp(at + 5, first[i] + 5, 3)); /* five bytes, no more */
        assert(!memcmp(stride, scf_hooks[i].bytes, scf_hooks[i].prefix) &&
               stride[scf_hooks[i].prefix] == 0xff && stride[scf_hooks[i].prefix + 1] == 0x25);
        memcpy(&to, stride + scf_hooks[i].prefix + 6, 8);
        assert(to == at + scf_hooks[i].prefix); /* the trampoline goes on in X4 */
        memcpy(&to, stride + SCF_STUB + 6, 8);
        assert(to == scf_wrapper(i) && scf_original[i] == (scf_fn)(void *)stride);
        /* other modules' pins and reads see X4's bytes */
        unsigned char view[8];
        assert(hash_ok(at, scf_hooks[i].pin, scf_hooks[i].sha) && read_local(at, view, 8) &&
               !memcmp(view, first[i], 8));
        assert(read_local(at + 2, view, 2) && !memcmp(view, first[i] + 2, 2) && read_local(at - 3, view, 8) &&
               !memcmp(view + 3, first[i], 5));
    }
    assert(view_ui_camera_ok() && hash_ok(X4P(ANIML_CACHE_LO), ANIML_CACHE_SIZE, ANIML_CACHE_SHA));
    assert(scf_arm(SCF_VERIFY) && scf_mode == SCF_VERIFY && scf_arm(SCF_ON) &&
           scf_mode == SCF_ON); /* a reloaded UI state, either mode */
    /* X4's own render Move through the jump, the wrapper and the trampoline: a GameRender whose flag at +8 is off goes to
     * the release tail, which has nothing to release in a mapped copy. */
    {
        const unsigned char *load = X4P(0x121c239u);
        int32_t d;
        assert(load[0] == 0x48 && load[1] == 0x8b && load[2] == 0x0d);
        memcpy(&d, load + 3, 4);
        void **tail = (void **)(uintptr_t)(load + 7 + d);
        static unsigned char self[64];
        assert(!*tail);
        ((scf_plain_fn)(void *)X4P(0x121c1f0u))(self, NULL, NULL, 0);
        assert(scf_enters[SCF_RENDER] == 1 && !scf_depth[SCF_RENDER]);
    }
    /* The counts, with the tests' functions in the trampolines' place. */
    scf_fn kept[SCF_HOOKS];
    memcpy(kept, scf_original, sizeof(kept));
    scf_original[SCF_CAMERA] = test_scf_camera;
    scf_original[SCF_RENDER] = test_scf_render;
    scf_original[SCF_CACHE] = (scf_fn)(void *)test_scf_cache;
    memset(test_scf_seen, 0, sizeof(test_scf_seen));
    memset(test_scf_calls, 0, sizeof(test_scf_calls));
    const LONG64 enters = scf_enters[SCF_CAMERA];
    assert(scf_camera((void *)0x1111, (void *)0x2222, (void *)0x3333, 0x4444u) == 0x9000u + SCF_CAMERA &&
           test_scf_seen[SCF_CAMERA] == 1 && !scf_depth[SCF_CAMERA]);
    assert(scf_cache((void *)0x1111, 7u, 0.375, 0x4444u) == 0x9000u + SCF_CACHE &&
           test_scf_seen[SCF_CACHE] == 1 && !scf_depth[SCF_CACHE]);
    test_scf_nest = 2;
    assert(scf_render((void *)0x1111, (void *)0x2222, (void *)0x3333, 0x4444u) == 0x9000u + SCF_RENDER &&
           test_scf_seen[SCF_RENDER] == 3 && test_scf_calls[SCF_RENDER] == 3 &&
           !scf_depth[SCF_RENDER]); /* nested: a depth, not a flag */
    test_scf_throw = 1;
    int caught = 0;
    __try {
        scf_camera((void *)0x1111, (void *)0x2222, (void *)0x3333, 0x4444u);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        caught = 1;
    }
    test_scf_throw = 0;
    assert(caught && !scf_depth[SCF_CAMERA] &&
           scf_enters[SCF_CAMERA] == enters + 2); /* an unwind counts down too */
    /* Not ready yet: the questions walk. The frame's top: a stack that ends in X4, a full one, one with a body on it, then a clean one. */
    uirep_installed = 1;
    assert(scf_quick(SCF_Q_VIEW) == 0 && scf_quick(SCF_Q_CACHE) == 0);
    scf_capture_test = test_scf_capture;
    void *outside = (void *)test_scf_capture, *inside = X4P(0xef4681u);
    test_scf_frames[0] = inside;
    test_scf_frames[1] = inside;
    test_scf_frame_count = 2;
    scf_frame_top();
    assert(!scf_ready);
    for (unsigned i = 0; i < SCF_TOP_FRAMES; i++) {
        test_scf_frames[i] = outside;
    }
    test_scf_frame_count = SCF_TOP_FRAMES;
    scf_frame_top();
    assert(!scf_ready);
    for (unsigned i = 0; i < SCF_HOOKS; i++) {
        test_scf_frames[0] = inside;
        test_scf_frames[1] = X4P(scf_hooks[i].rva) + 0x30;
        test_scf_frames[2] = outside;
        test_scf_frame_count = 3;
        scf_frame_top();
        assert(!scf_ready);
        test_scf_frames[1] = X4P(scf_hooks[i].end);
        scf_frame_top();
        assert(!scf_ready); /* a return address at the body's end */
    }
    test_scf_frames[1] =
            X4P(scf_hooks[SCF_CAMERA].rva); /* the entry itself is no return address in the body */
    scf_depth[SCF_CACHE] = 1;
    scf_frame_top();
    assert(!scf_ready);
    scf_depth[SCF_CACHE] = 0; /* a counted activation: not now */
    ui_thread = GetCurrentThreadId() + 1;
    scf_frame_top();
    assert(!scf_ready);
    ui_thread = GetCurrentThreadId();
    scf_frame_top();
    assert(scf_ready == GetCurrentThreadId() && scf_thread() == GetCurrentThreadId() &&
           !strcmp(scf_stage, "ready") && scf_top_tries == 9);
    scf_frame_top();
    assert(scf_top_tries == 9); /* ready: no walk at the later tops */
    /* Another frame thread than the one that became ready: its questions walk until it has had a top of its own. */
    scf_ready = GetCurrentThreadId() + 1;
    assert(!scf_quick(SCF_Q_VIEW) && !scf_quick(SCF_Q_CACHE));
    scf_frame_top();
    assert(scf_ready == GetCurrentThreadId() && scf_top_tries == 10);
    /* The questions: spared while their functions are not active, every 256th compared. */
    for (unsigned q = 0; q < SCF_QUERIES; q++) {
        scf_asked[q] = scf_spared[q] = scf_compared[q] = 0;
    }
    for (unsigned n = 1; n <= 600; n++) {
        assert(scf_quick(SCF_Q_VIEW) == (n % SCF_CHECK_EVERY ? 1u : 2u));
    }
    assert(scf_asked[SCF_Q_VIEW] == 600 && scf_spared[SCF_Q_VIEW] == 600 && scf_compared[SCF_Q_VIEW] == 2 &&
           scf_quick(SCF_Q_CACHE) == 1);
    scf_depth[SCF_CAMERA] = 1;
    assert(!scf_quick(SCF_Q_VIEW) && scf_quick(SCF_Q_CACHE) == 1);
    scf_depth[SCF_CAMERA] = 0; /* in a camera event: the walk */
    scf_depth[SCF_RENDER] = 1;
    assert(!scf_quick(SCF_Q_VIEW) && scf_quick(SCF_Q_CACHE) == 1);
    scf_depth[SCF_RENDER] = 0;
    scf_depth[SCF_CACHE] = 2;
    assert(scf_quick(SCF_Q_VIEW) == 1 && !scf_quick(SCF_Q_CACHE));
    scf_depth[SCF_CACHE] = 0; /* in a cache build */
    uirep_installed = 0;
    assert(!scf_quick(SCF_Q_VIEW) && scf_quick(SCF_Q_CACHE) == 1);
    uirep_installed = 1; /* the UI's Move has no count */
    {
        HANDLE other = CreateThread(NULL, 0, test_scf_other, NULL, 0, NULL);
        assert(other && WaitForSingleObject(other, 5000) == WAIT_OBJECT_0);
        CloseHandle(other);
    }
    assert(scf_enters[SCF_CAMERA] == enters + 2 && test_scf_calls[SCF_CAMERA] == 3);
    assert(scf_asked[SCF_Q_VIEW] == 605 && scf_spared[SCF_Q_VIEW] == 601);
    /* The callers: the view scope and the listeners' context take the flags' answer without a walk. */
    {
        const LONG64 view = scf_spared[SCF_Q_VIEW], cache = scf_spared[SCF_Q_CACHE];
        const uint64_t walks = (uint64_t)InterlockedCompareExchange64(&unwind_captures, 0, 0);
        rid_probe_frame = 0;
        uirep_ui_depth = 0;
        assert(view_ui_scope() == VIEW_UI_NONE && scf_spared[SCF_Q_VIEW] == view + 1);
        uirep_ui_depth = 1;
        assert(view_ui_scope() == VIEW_UI_SLOT6);
        rid_probe_frame = 1;
        assert(view_ui_scope() == VIEW_UI_NONE);
        rid_probe_frame = 0;
        uirep_ui_depth = 0;
        animl_installed = 1;
        animl_cache_rule = 1;
        assert(animl_local_context() == 0 && scf_spared[SCF_Q_CACHE] == cache + 1 &&
               scf_spared[SCF_Q_VIEW] == view + 4);
        assert((uint64_t)InterlockedCompareExchange64(&unwind_captures, 0, 0) == walks); /* not one walk */
        /* 'verify': every question is walked and compared; this test's stack holds none of the bodies. */
        assert(scf_arm(SCF_VERIFY));
        assert(view_ui_scope() == VIEW_UI_NONE && animl_local_context() == 0 && !scf_failures);
        uirep_ui_depth = 1;
        assert(view_ui_scope() == VIEW_UI_SLOT6 && !scf_failures);
        uirep_ui_depth = 0;
        assert((uint64_t)InterlockedCompareExchange64(&unwind_captures, 0, 0) == walks + 4 &&
               scf_mode == SCF_VERIFY);
        animl_installed = saved_animl;
        animl_cache_rule = saved_rule;
    }
    /* 'active': while a cache build is active the count answers, without a walk; compared, this stack (no build) differs. */
    assert(scf_arm(SCF_ON) && !scf_active && scf_mode == SCF_ON);
    scf_depth[SCF_CACHE] = 1;
    assert(scf_quick(SCF_Q_CACHE) == 0 && !scf_active_yes);
    scf_active = 1;
    animl_installed = 1;
    animl_cache_rule = 1;
    {
        const uint64_t walks = (uint64_t)InterlockedCompareExchange64(&unwind_captures, 0, 0);
        assert(scf_quick(SCF_Q_CACHE) == 3 && animl_local_context() == VIEW_UI_SCOPES &&
               scf_active_yes == 2 && !scf_active_compared);
        assert((uint64_t)InterlockedCompareExchange64(&unwind_captures, 0, 0) == walks);
        scf_active_yes = SCF_CHECK_EVERY - 1;
        assert(scf_quick(SCF_Q_CACHE) == 4 && scf_active_compared == 1);
        scf_active_yes = 0;
        scf_depth[SCF_CACHE] = 0;
        assert(scf_quick(SCF_Q_CACHE) != 3 && !scf_active_yes);
        scf_depth[SCF_CACHE] = 1;
        assert(scf_arm(SCF_VERIFY) && animl_local_context() == 0 && scf_failures == 1 &&
               scf_mode == SCF_WALK && scf_quick(SCF_Q_CACHE) == 0);
    }
    scf_depth[SCF_CACHE] = 0;
    scf_active = 0;
    scf_active_yes = scf_active_compared = 0;
    scf_failures = 0;
    scf_mode = SCF_VERIFY;
    scf_stage = "ready";
    animl_installed = saved_animl;
    animl_cache_rule = saved_rule;
    /* A difference: counted, named, and the flags are not used again in the session. */
    assert(scf_quick(SCF_Q_CACHE) == 2);
    scf_compare(SCF_Q_CACHE, 0, 0);
    assert(!scf_failures && scf_mode == SCF_VERIFY);
    stats.issued = 4242;
    scf_compare(SCF_Q_CACHE, 1, 0);
    assert(scf_failures == 1 && scf_mode == SCF_WALK && !strcmp(scf_stage, "difference") &&
           !scf_quick(SCF_Q_VIEW) && !scf_quick(SCF_Q_CACHE));
    assert(scf_arm(SCF_ON) && scf_mode == SCF_WALK);
    char out[512];
    int n = scf_status(out, sizeof(out));
    assert(n > 0 && n < 460 &&
           strstr(out, "installed=1 mode=walk ready=1 intact=1 stage=difference camera=") &&
           strstr(out, " failures=1 last=1:1/0@4242 busy=0 top=10 restored=0"));
    scf_mode = SCF_ON;
    scf_failures = 0;
    /* A foreign change of an entry: no count there any more, so no flags; nothing is written over it. */
    scf_check();
    assert(scf_intact && !scf_failures);
    X4P(scf_hooks[SCF_RENDER].rva)[2] ^= 1;
    scf_check();
    assert(!scf_intact && scf_failures == 1 && !strcmp(scf_stage, "site_changed") && !scf_quick(SCF_Q_VIEW) &&
           !scf_owned());
    scf_check();
    assert(scf_failures == 1);
    scf_restore();
    assert(scf_installed && !strcmp(scf_stage, "restore_foreign") && !scf_ready);
    assert(!memcmp(X4P(scf_hooks[SCF_CAMERA].rva), first[SCF_CAMERA], 8) &&
           !memcmp(X4P(scf_hooks[SCF_CACHE].rva), first[SCF_CACHE], 8));
    X4P(scf_hooks[SCF_RENDER].rva)[2] ^= 1;
    scf_restore();
    assert(!scf_installed && scf_restored && !InterlockedCompareExchange(&scf_any, 0, 0) &&
           !strcmp(scf_stage, "restored"));
    for (unsigned i = 0; i < SCF_HOOKS; i++) {
        assert(!memcmp(X4P(scf_hooks[i].rva), first[i], 8));
    }
    assert(scf_quick(SCF_Q_VIEW) == 0);
    /* Armed again in the same process (a second session): the entries anew, not ready until the next frame's top. */
    memcpy(scf_original, kept, sizeof(kept));
    assert(scf_arm(SCF_ON) && scf_installed && !scf_ready && scf_intact && !scf_failures && scf_owned());
    scf_restore();
    assert(!scf_installed);
    for (unsigned i = 0; i < SCF_HOOKS; i++) {
        assert(!memcmp(X4P(scf_hooks[i].rva), first[i], 8));
    }
    VirtualFree(scf_page, 0, MEM_RELEASE);
    scf_page = NULL;
    memset(scf_original, 0, sizeof(scf_original));
    scf_capture_test = NULL;
    scf_mode = SCF_OFF;
    scf_restored = 0;
    scf_stage = "idle";
    scf_busy = 0;
    scf_top_tries = 0;
    scf_intact = 0;
    for (unsigned q = 0; q < SCF_QUERIES; q++) {
        scf_asked[q] = scf_spared[q] = scf_compared[q] = 0;
    }
    uirep_installed = saved_uirep;
    rid_probe_frame = saved_probe;
    uirep_ui_depth = saved_ui_depth;
    stats.active = saved_active;
    stats.issued = saved_issued;
    ui_thread = saved_ui;
    assert(VirtualFree(image, 0, MEM_RELEASE));
    image = prior;
    puts("scope flags on X4.exe: the three entries' pins, install and view, X4's render Move through the wrapper, counts, readiness, questions, comparison, tamper, restore PASS");
}
