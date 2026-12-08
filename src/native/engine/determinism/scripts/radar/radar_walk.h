/* Radar walk: the radar scan's search for its objects, the same answer in less time.
 * X4's walk over a zone's published children misses the cache at every child: half the radar thread's time.
 * Our copy of the walk fetches the next children ahead and asks X4's own filters in the same order, so the
 * scan gets the same objects in the same order. A client's own choice: nothing simulated depends on it.
 * Turn on: native_gate_radar_walk = true (on in every session) | 'check' (compares with X4's walk; a
 * difference turns it off for the session). History: docs/native/history/radar_walk.md */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/radar/lua/radar_walk_lua.h.
 *   rwalk_arm(mode)                  lua_radar_walk, UI thread before the first step: pins, page, the call
 *   rwalk_entry(...)                 called by X4 instead of its walk: the sector scan, radar thread
 *   rwalk_check()                    every gate tick: a changed site is counted once, ends nothing
 *   rwalk_restore()                  at the stop: X4's call back; the page stays
 *   rwalk_overlaps(source, bytes)    the gate's copy helpers: other modules' pins read X4's bytes
 *   rwalk_unpatch_copy(...)          the same helpers: X4's bytes back into a copy
 *   rwalk_status(out, capacity)      the RADAR_WALK row (lua_radar_walk_status) */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_radar_walk   true (default) | 'check': both walks compared, a difference turns it off */

/* ---- X4's walk and its site ---- */

/* the walk's call in the Gravidar's sector scan */
#define RWALK_SITE X4_RVA_GRAVIDAR_SCAN_SECTOR_WALK_CALL_SITE
#define RWALK_WALK X4_RVA_COMPONENT_COLLECT_DESCENDANTS
#define RWALK_WALK_SIZE 0x11eu
/* The SHA-256 of the walk with its three addresses (rwalk_masks) as zeros: the same in both X4 builds.
 * In two halves: the build table's tool takes a whole one for a pin of the image. */
#define RWALK_WALK_SHA                 \
    "4a0737f79264c5c94ce1b73ac75c37bb" \
    "08dd38a54b6e4b1b5cb1629c0f9fecae"
static const unsigned rwalk_masks[3] = {0x3c, 0x48, 0xc9};
#define RWALK_GROW X4_RVA_VECTOR_GROW_INSERT /* a vector of pointers, full: (vector, place, &value) */
#define RWALK_BANK X4_RVA_COMPONENT_VIEW_CACHE_INDEX /* g_ComponentViewCacheIndex, and the MoveWorker's own */
#define RWALK_BANK_MOVER 0x38f4ee0u
#define RWALK_CHILDREN X4_OFF_COMPONENT_VIEW_CHILDREN
#define RWALK_PAGE 0x1000u
#define RWALK_CHECK_MAX 65536u
enum {
    RWALK_OFF,
    RWALK_ON,
    RWALK_CHECK
};
typedef struct {
    void **begin, **end, **room;
} rwalk_vector;
/* after: 0 asks before the accept filter (and drops the child), else after it (its children only). */
typedef struct {
    void *filter;
    unsigned char after;
} rwalk_descend;
typedef unsigned char (*rwalk_filter_fn)(void *, void *);
typedef void (*rwalk_grow_fn)(rwalk_vector *, void **, void **);
typedef void (*rwalk_fn)(void *, rwalk_vector *, void *, rwalk_descend *, unsigned char);

/* State. The site and its stage: UI thread (arm, restore) and the gate tick (check). */
static unsigned char *rwalk_page;
static unsigned char rwalk_original[5], rwalk_patched[5];
/* Interlocked: arm and restore write them, the radar thread turns the mode off in check mode. */
static volatile LONG rwalk_any, rwalk_mode;
static int rwalk_installed, rwalk_restored, rwalk_intact;
static const char *rwalk_stage = "idle";
/* Counters of the status row: the radar thread's walks. */
static volatile LONG64 rwalk_walks, rwalk_children, rwalk_taken, rwalk_checked, rwalk_bad;
static uint64_t rwalk_failures;
static rwalk_grow_fn rwalk_grow_test; /* tests only: in place of X4's growth */
static rwalk_fn rwalk_native_test; /* tests only: in place of X4's walk */
static int rwalk_bank_test = -1; /* tests only: the bank */
static void *rwalk_own[RWALK_CHECK_MAX]; /* check mode: this walk's vector (the radar thread's alone) */

/* ---- Copies of X4's bytes ---- */

static int rwalk_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&rwalk_any || !image || !source || !bytes) {
        return 0;
    }
    const unsigned char *p = source, *at = X4P(RWALK_SITE);
    return p < at + 5 && p + bytes > at;
}
static void rwalk_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!rwalk_overlaps(source, bytes)) {
        return;
    }
    const unsigned char *p = source, *at = X4P(RWALK_SITE);
    const size_t lo = at < p ? (size_t)(p - at) : 0, hi = at + 5 > p + bytes ? (size_t)(p + bytes - at) : 5;
    unsigned char *c = (unsigned char *)copy + (at + lo - p);
    if (!memcmp(c, rwalk_patched + lo, hi - lo)) {
        memcpy(c, rwalk_original + lo, hi - lo);
    }
}

/* ---- The walk with prefetch ---- */

static inline unsigned char rwalk_ask(void *filter, void *object) {
    return ((rwalk_filter_fn)(*(void ***)filter)[3])(filter, object);
}
static inline void rwalk_push(rwalk_vector *v, void *object, int own) {
    if (v->end != v->room) {
        *v->end++ = object;
        return;
    }
    if (own) {
        ++v->end;
        return;
    } /* check mode past its own room: counted by the difference */
    void *value = object;
    (rwalk_grow_test ? rwalk_grow_test : (rwalk_grow_fn)(void *)(X4P(RWALK_GROW)))(v, v->end, &value);
}
/* The children ahead of place i: the object's two lines, its vector's first entries, the first of those.
 * Every load here is one the walk makes itself a moment later, and only of lines already asked for. */
static inline void rwalk_ahead(void **at, void **end, size_t bank) {
    if (at + 8 < end && at[8]) {
        __builtin_prefetch(at[8]);
        __builtin_prefetch((unsigned char *)at[8] + RWALK_CHILDREN + bank);
    }
    if (at + 4 < end && at[4]) {
        __builtin_prefetch(*(void **)((unsigned char *)at[4] + RWALK_CHILDREN + bank));
    }
    if (at + 2 < end && at[2]) {
        void **const b = *(void ***)((unsigned char *)at[2] + RWALK_CHILDREN + bank),
                     **const e = *(void ***)((unsigned char *)at[2] + RWALK_CHILDREN + 8 + bank);
        /* The vector's first entry is read only when it has one. */
        if (b != e && b[0]) {
            __builtin_prefetch(b[0]);
            __builtin_prefetch((unsigned char *)b[0] + RWALK_CHILDREN + bank);
        }
    }
}
static void rwalk_run(void *component, rwalk_vector *out, void *accept, rwalk_descend *descend, size_t bank,
                      int own, LONG64 *children, LONG64 *taken) {
    void **at = *(void ***)((unsigned char *)component + RWALK_CHILDREN + bank),
         **const end = *(void ***)((unsigned char *)component + RWALK_CHILDREN + 8 + bank);
    for (void **p = at; p < end && p < at + 8; p++) {
        if (*p) {
            __builtin_prefetch(*p);
            __builtin_prefetch((unsigned char *)*p + RWALK_CHILDREN + bank);
        }
    }
    for (; at != end; at++) {
        void *const child = *at;
        rwalk_ahead(at, end, bank);
        if (!child) {
            continue;
        }
        ++*children;
        if (descend && !descend->after && rwalk_ask(descend->filter, child)) {
            continue;
        }
        if (rwalk_ask(accept, *at)) {
            rwalk_push(out, *at, own);
            ++*taken;
        }
        if (descend && descend->after && rwalk_ask(descend->filter, *at)) {
            continue;
        }
        rwalk_run(*at, out, accept, descend, bank, own, children, taken);
    }
}
/* The view cache bank this thread reads: the MoveWorker has its own. */
static size_t rwalk_bank(void) {
    if (rwalk_bank_test >= 0) {
        return (size_t)rwalk_bank_test << 7;
    }
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    const uint32_t mover = *(uint32_t *)((unsigned char *)tls[0] + X4_OFF_THREAD_STATE_VIEW_SELECTOR);
    return (size_t)*(volatile uint32_t *)(X4P(mover ? RWALK_BANK_MOVER : RWALK_BANK)) << 7;
}

/* ---- The scan's call ---- */

/* 'check': X4's walk fills the scan's vector, ours its own, and the two are compared. */
static __attribute__((noinline)) void rwalk_entry(void *component, rwalk_vector *out, void *accept,
                                                  rwalk_descend *descend, unsigned char clear) {
    const rwalk_fn native = rwalk_native_test ? rwalk_native_test : (rwalk_fn)(void *)(X4P(RWALK_WALK));
    const LONG mode = rwalk_mode;
    LONG64 children = 0, taken = 0;
    if (mode == RWALK_OFF) {
        native(component, out, accept, descend, clear);
        return;
    }
    InterlockedIncrement64(&rwalk_walks);
    if (mode == RWALK_ON) {
        if (clear) {
            out->end = out->begin;
        }
        rwalk_run(component, out, accept, descend, rwalk_bank(), 0, &children, &taken);
    } else {
        rwalk_vector mine = {rwalk_own, rwalk_own, rwalk_own + RWALK_CHECK_MAX};
        rwalk_run(component, &mine, accept, descend, rwalk_bank(), 1, &children, &taken);
        const size_t had = clear ? 0 : (size_t)(out->end - out->begin);
        native(component, out, accept, descend, clear);
        const size_t n = (size_t)(out->end - out->begin) - had;
        InterlockedIncrement64(&rwalk_checked);
        if ((LONG64)n != taken ||
            (n <= RWALK_CHECK_MAX && memcmp(out->begin + had, rwalk_own, n * sizeof(void *)))) {
            InterlockedIncrement64(&rwalk_bad);
            InterlockedExchange(&rwalk_mode, RWALK_OFF);
            rwalk_stage = "differs";
            ++rwalk_failures;
        }
    }
    InterlockedExchangeAdd64(&rwalk_children, children);
    InterlockedExchangeAdd64(&rwalk_taken, taken);
}

/* ---- Install, check, restore ---- */

/* X4's walk as it was read: its code, and that its three addresses are the ones this module uses. */
static int rwalk_pinned(void) {
    unsigned char copy[RWALK_WALK_SIZE];
    char hex[65];
    const unsigned char *const at = X4P(RWALK_WALK);
    const unsigned char *const target[3] = {X4P(RWALK_BANK), X4P(RWALK_BANK_MOVER), X4P(RWALK_GROW)};
    memcpy(copy, at, sizeof(copy));
    for (unsigned i = 0; i < 3; i++) {
        int32_t d;
        memcpy(&d, copy + rwalk_masks[i], 4);
        if (at + rwalk_masks[i] + 4 + d != target[i]) {
            return 0;
        }
        memset(copy + rwalk_masks[i], 0, 4);
    }
    return digest_hex(copy, sizeof(copy), hex) && !strcmp(hex, RWALK_WALK_SHA);
}
/* A page within 2 GB of the site, for the call's rel32. */
static unsigned char *rwalk_alloc_page(void) {
    const uintptr_t at = (uintptr_t)(X4P(RWALK_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), RWALK_PAGE,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            const intptr_t d = (intptr_t)p - (intptr_t)(X4P(RWALK_SITE) + 5);
            if (d > INT32_MIN + 0x10000 && d < INT32_MAX - 0x10000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int rwalk_arm(int mode) {
    if (rwalk_installed) {
        if (mode != RWALK_ON && mode != RWALK_CHECK) {
            return 0;
        }
        if (!rwalk_failures) {
            InterlockedExchange(&rwalk_mode, mode);
        }
        return 1;
    }
    if ((mode != RWALK_ON && mode != RWALK_CHECK) || !stats.active || !image ||
        GetCurrentThreadId() != ui_thread) {
        rwalk_stage = "state";
        return 0;
    }
    int32_t rel = (int32_t)((intptr_t)(X4P(RWALK_WALK)) - (intptr_t)(X4P(RWALK_SITE) + 5));
    rwalk_original[0] = 0xe8;
    memcpy(rwalk_original + 1, &rel, 4);
    if (memcmp(X4P(RWALK_SITE), rwalk_original, 5) || !rwalk_pinned()) {
        pin_failed_rva = RWALK_SITE;
        rwalk_stage = "pins";
        return 0;
    }
    DWORD old;
    if (!rwalk_page && !(rwalk_page = rwalk_alloc_page())) {
        rwalk_stage = "page";
        return 0;
    }
    if (!VirtualProtect(rwalk_page, RWALK_PAGE, PAGE_READWRITE, &old)) {
        rwalk_stage = "page";
        return 0;
    }
    void *entry = (void *)rwalk_entry;
    static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0}; /* jmp [rip]: no frame of its own */
    memset(rwalk_page, 0xcc, 0x40);
    memcpy(rwalk_page, jump, 6);
    memcpy(rwalk_page + 6, &entry, 8);
    if (!VirtualProtect(rwalk_page, RWALK_PAGE, PAGE_EXECUTE_READ, &old)) {
        rwalk_stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), rwalk_page, 0x40);
    rel = (int32_t)((intptr_t)rwalk_page - (intptr_t)(X4P(RWALK_SITE) + 5));
    rwalk_patched[0] = 0xe8;
    memcpy(rwalk_patched + 1, &rel, 4);
    rwalk_failures = 0;
    rwalk_restored = 0;
    InterlockedExchange(&rwalk_mode, mode);
    InterlockedExchange(&rwalk_any, 1);
    if (!view_cas_bytes(RWALK_SITE, rwalk_original, rwalk_patched, 5)) {
        InterlockedExchange(&rwalk_any, 0);
        rwalk_stage = "cas";
        return 0;
    }
    rwalk_installed = rwalk_intact = 1;
    rwalk_stage = "armed";
    return 1;
}
/* Every gate tick: a site that is no longer ours is counted once. */
static void rwalk_check(void) {
    if (!rwalk_installed || !rwalk_intact || !memcmp(X4P(RWALK_SITE), rwalk_patched, 5)) {
        return;
    }
    rwalk_intact = 0;
    rwalk_stage = "site_changed";
    ++rwalk_failures;
}
/* The stop: X4's call back; the page stays (the radar thread may be in the walk). */
static void rwalk_restore(void) {
    if (!rwalk_installed) {
        return;
    }
    InterlockedExchange(&rwalk_mode, RWALK_OFF);
    if (memcmp(X4P(RWALK_SITE), rwalk_original, 5) &&
        !view_cas_bytes(RWALK_SITE, rwalk_patched, rwalk_original, 5)) {
        rwalk_stage = "restore_foreign";
        rwalk_intact = 0;
        return;
    }
    InterlockedExchange(&rwalk_any, 0);
    rwalk_installed = 0;
    rwalk_restored = 1;
    rwalk_stage = "restored";
}

/* ---- Status row ---- */

static int rwalk_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", rwalk_installed);
    status_text(&row, "mode", rwalk_mode == RWALK_ON ? "on" : rwalk_mode == RWALK_CHECK ? "check" : "off");
    status_int(&row, "intact", rwalk_intact);
    status_text(&row, "stage", rwalk_stage);
    status_i64(&row, "walks", rwalk_walks);
    status_i64(&row, "children", rwalk_children);
    status_i64(&row, "taken", rwalk_taken);
    status_i64(&row, "checked", rwalk_checked);
    status_i64(&row, "bad", rwalk_bad);
    status_u64(&row, "failures", rwalk_failures);
    status_int(&row, "restored", rwalk_restored);
    return status_end(&row);
}
