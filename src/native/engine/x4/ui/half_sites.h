/* Keep running all managers that can dispatch Lua. Check both original targets and the scene
 * guard before installing. If the second change fails, roll back the first. */
static void uhf_scene(void *scene, void *root, int time) {
    uint64_t *slot;
    if (uhf_skip(scene, &slot)) {
        ++uhf.scene_skips;
        return;
    }
    ((uhf_scene_fn)(void *)(X4P(UHF_SCENE)))(scene, root, time);
    if (slot) {
        *slot = uhf_now_us();
        ++uhf.scene_runs;
    }
}
/* 1 when the manager's script engine list holds a Lua engine, or cannot be read (then it runs
 * as X4 runs it). */
static int uhf_has_lua(const unsigned char *manager) {
    void **list = NULL;
    uint64_t count = 0;
    if (!read_local(manager + UHF_LIST, &list, 8) || !read_local(manager + UHF_COUNT, &count, 8) ||
        count > UHF_LIST_MAX) {
        return 1;
    }
    for (uint64_t i = 0; i < count; i++) {
        void *engine = NULL, *vt = NULL;
        if (!read_local(list + i, &engine, 8) || !engine || !read_local(engine, &vt, 8)) {
            return 1;
        }
        if (vt == (void *)(X4P(UHF_LUA_VT))) {
            return 1;
        }
    }
    return 0;
}
static void uhf_engines(void *manager) {
    uint64_t *slot = NULL;
    if (uhf.hz && uhf_has_lua(manager)) {
        ++uhf.engine_lua;
    } else if (uhf_skip(manager, &slot)) {
        ++uhf.engine_skips;
        return;
    }
    ((uhf_manager_fn)(void *)(X4P(UHF_ENGINES)))(manager);
    if (slot) {
        *slot = uhf_now_us();
        ++uhf.engine_runs;
    }
}

static int32_t uhf_rel_to(const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(UHF_SITE) + 5));
}
/* 0 original, 1 ours, -1 anything else. */
static int uhf_call_state(void) {
    unsigned char now[5];
    int32_t d;
    if (!read_local(X4P(UHF_SITE), now, 5) || now[0] != 0xe8) {
        return -1;
    }
    memcpy(&d, now + 1, 4);
    if (d == uhf_rel_to(X4P(UHF_SCENE))) {
        return 0;
    }
    return uhf.stub && d == uhf_rel_to(uhf.stub) ? 1 : -1;
}
/* 0 original, 1 ours, -1 anything else. */
static int uhf_slot_state(void) {
    void *now = NULL;
    if (!read_local(X4P(UHF_MANAGER_VT) + 8u * UHF_ENGINES_SLOT, &now, 8)) {
        return -1;
    }
    return now == (void *)(X4P(UHF_ENGINES)) ? 0 : now == (void *)uhf_engines ? 1 : -1;
}
static int uhf_pins_ok(void) {
    unsigned char block[UHF_SITE_BLOCK_SIZE];
    if (!image || uhf_call_state() < 0 || !read_local(X4P(UHF_SITE_BLOCK), block, sizeof(block))) {
        return 0;
    }
    {
        const int32_t d = uhf_rel_to(X4P(UHF_SCENE));
        memcpy(block + (UHF_SITE - UHF_SITE_BLOCK) + 1, &d, 4);
    }
    return hash_ok(block, sizeof(block), UHF_SITE_BLOCK_SHA) &&
           hash_ok(X4P(UHF_SCENE), UHF_SCENE_PIN, UHF_SCENE_SHA) &&
           hash_ok(X4P(UHF_ENGINES), UHF_ENGINES_PIN, UHF_ENGINES_SHA) &&
           hash_ok(X4P(UIF_MENU_SHOWN), UIF_MENU_SHOWN_SIZE, UIF_MENU_SHOWN_SHA) && uhf_slot_state() >= 0;
}
static unsigned char *uhf_alloc_near(void) {
    const uintptr_t at = (uintptr_t)(X4P(UHF_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), UHF_STUB_SIZE,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            const intptr_t lo = (intptr_t)p - (intptr_t)(X4P(UHF_SITE) + 5),
                           hi = (intptr_t)(p + UHF_STUB_SIZE) - (intptr_t)(X4P(UHF_SITE) + 5);
            if (lo >= INT32_MIN && hi <= INT32_MAX) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int uhf_stub_owned(void) {
    void *t = NULL;
    return uhf.stub && uhf.stub[0] == 0xff && uhf.stub[1] == 0x25 && read_local(uhf.stub + 6, &t, 8) &&
           t == (void *)uhf_scene;
}
static int uhf_cas_call(int32_t expected, int32_t value) {
    unsigned char e[4], v[4];
    memcpy(e, &expected, 4);
    memcpy(v, &value, 4);
    return view_cas_bytes(UHF_SITE + 1, e, v, 4);
}
static int uhf_cas_slot(const void *expected, const void *value) {
    unsigned char e[8], v[8];
    memcpy(e, &expected, 8);
    memcpy(v, &value, 8);
    return view_cas_bytes(UHF_MANAGER_VT + 8u * UHF_ENGINES_SLOT, e, v, 8);
}
static int uhf_fail(const char *stage) {
    uhf.stage = stage;
    return 0;
}
/* gate.ui_half(H): before the first issued step, on the UI thread; H updates a second
 * (1..120); the same H again: 1. */
static int uhf_install(unsigned hz) {
    if (uhf.installed) {
        return hz == uhf.hz;
    }
    if (hz < 1 || hz > 120) {
        return uhf_fail("value");
    }
    if (!stats.active || (boot_mode && boot_phase) || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (uhf_call_state() != 0 || uhf_slot_state() != 0) {
        return uhf_fail("site");
    }
    if (!uhf_pins_ok()) {
        return uhf_fail("pins");
    }
    if (!uhf.stub) {
        uhf.stub = uhf_alloc_near();
    }
    if (!uhf.stub) {
        return uhf_fail("memory");
    }
    DWORD old, ignored;
    if (!VirtualProtect(uhf.stub, UHF_STUB_SIZE, PAGE_READWRITE, &old)) {
        return uhf_fail("stub");
    }
    {
        static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
        void *target = (void *)uhf_scene;
        memset(uhf.stub, 0xcc, 64);
        memcpy(uhf.stub, jump, 6);
        memcpy(uhf.stub + 6, &target, 8);
    }
    if (!VirtualProtect(uhf.stub, UHF_STUB_SIZE, PAGE_EXECUTE_READ, &ignored)) {
        return uhf_fail("stub");
    }
    FlushInstructionCache(GetCurrentProcess(), uhf.stub, UHF_STUB_SIZE);
    uhf.menu_shown = (uhf_menu_fn)(void *)(X4P(UIF_MENU_SHOWN));
    uhf.hz = hz;
    uhf.interval_us = 1000000u / hz;
    memset(uhf.last, 0, sizeof(uhf.last));
    if (!uhf_cas_slot((void *)(X4P(UHF_ENGINES)), (void *)uhf_engines)) {
        uhf.hz = 0;
        return uhf_fail("cas");
    }
    if (!uhf_cas_call(uhf_rel_to(X4P(UHF_SCENE)), uhf_rel_to(uhf.stub))) {
        uhf_cas_slot((void *)uhf_engines, (void *)(X4P(UHF_ENGINES)));
        uhf.hz = 0;
        return uhf_fail("cas");
    }
    uhf.installed = 1;
    uhf.restored = 0;
    uhf.stage = "armed";
    return 1;
}

static void uhf_restore(void) {
    if (!uhf.installed) {
        return;
    }
    int ok = 1;
    if (uhf_call_state() == 1) {
        ok &= uhf_cas_call(uhf_rel_to(uhf.stub), uhf_rel_to(X4P(UHF_SCENE)));
    }
    if (uhf_slot_state() == 1) {
        ok &= uhf_cas_slot((void *)uhf_engines, (void *)(X4P(UHF_ENGINES)));
    }
    if (ok) {
        uhf.installed = 0;
        uhf.restored = 1;
        uhf.hz = 0;
    }
}
