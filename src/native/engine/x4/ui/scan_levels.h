/* Show the local scan result during the UI scope only. The original getter still supplies
 * the level of the first player, and all other threads see the original answer. */
#define SCM_LEVEL_GET 0x72a530u
#define SCM_LEVEL_GET_SIZE 0x92u
#define SCM_LEVEL_GET_SHA "7db443e3d9768a6a9916878acaa14819b28ec0893ab48fd3120ecc2bdc77a4a2"
#define SCM_LEVEL_TRAMPOLINE 0x20u
static const unsigned char scm_level_head[5] = {0x48, 0x89, 0x5c, 0x24, 0x08};
typedef int (*scm_level_fn)(void *player, void *component);
typedef struct {
    unsigned char *page, patched[5];
    int installed;
    scm_level_fn original;
    unsigned char *volatile own;
    volatile LONG64 asks, raised;
} scm_level_data;
static scm_level_data *scm_level_state(void) {
    static scm_level_data state;
    return &state;
}
#define scm_levels (*scm_level_state())
#ifndef X4MP_RUST_SCAN_MODE
static int scm_level_result(int prior, int own) {
    InterlockedIncrement64(&scm_levels.asks);
    if (own > prior) {
        InterlockedIncrement64(&scm_levels.raised);
        return own;
    }
    return prior;
}
#endif
static __attribute__((noinline)) int scm_level(unsigned char *player, void *component) {
    const scm_level_fn original = scm_levels.original
                                          ? scm_levels.original
                                          : (scm_level_fn)(void *)(scm_levels.page + SCM_LEVEL_TRAMPOLINE);
    int level = original(player, component);
    unsigned char *const own = scm_levels.own;
    if (own && player && player == pslot_p1 && own != player && GetCurrentThreadId() == ui_thread) {
        return scm_level_result(level, original(own, component));
    }
    return level;
}
static int scm_level_install(void) {
    DWORD old, ignored;
    int32_t rel = 0;
    if (scm_levels.installed) {
        return 1;
    }
    if (!pnat_base || !hash_ok(X4B(pnat_base, SCM_LEVEL_GET), SCM_LEVEL_GET_SIZE, SCM_LEVEL_GET_SHA) ||
        memcmp(X4B(pnat_base, SCM_LEVEL_GET), scm_level_head, sizeof(scm_level_head))) {
        return 0;
    }
    if (!scm_levels.page && !(scm_levels.page = pslot_alloc_page())) {
        return 0;
    }
    if (!VirtualProtect(scm_levels.page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return 0;
    }
    pview_abs_jump(scm_levels.page, (void *)scm_level);
    memcpy(scm_levels.page + SCM_LEVEL_TRAMPOLINE, scm_level_head, sizeof(scm_level_head));
    pview_abs_jump(scm_levels.page + SCM_LEVEL_TRAMPOLINE + sizeof(scm_level_head),
                   X4B(pnat_base, SCM_LEVEL_GET) + sizeof(scm_level_head));
    if (!VirtualProtect(scm_levels.page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), scm_levels.page, PVIEW_PAGE);
    rel = (int32_t)((intptr_t)scm_levels.page - (intptr_t)(X4B(pnat_base, SCM_LEVEL_GET) + 5));
    scm_levels.patched[0] = 0xe9;
    memcpy(scm_levels.patched + 1, &rel, 4);
    if (!pview_cas(SCM_LEVEL_GET, scm_level_head, scm_levels.patched, 5)) {
        return 0;
    }
    scm_levels.installed = 1;
    return 1;
}
static void scm_level_restore(void) {
    if (scm_levels.installed && pview_cas(SCM_LEVEL_GET, scm_levels.patched, scm_level_head, 5)) {
        scm_levels.installed = 0;
    }
    scm_levels.own = NULL;
}
