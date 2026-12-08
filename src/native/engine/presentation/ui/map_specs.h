/* Map specs: a client's map and radar ask the simulation for no view-cache refresh of their own.
 * X4 republishes the poses a map shows, and the simulation reads those poses (the radar's scan, for one),
 * so a look at a far place on one client changed what that client's simulation saw.
 * Here the map's cache requests from a client-local scope are refused; map_fresh refreshes on every client.
 * Turn on: native_gate_map_specs (on in every session); 'observe' only counts. Stop 255: the hook was lost.
 * Limits: a far object on the map shows the pose the simulation last published for it.
 * History: docs/native/history/map_specs.md */

/* Entry points (callers in core/gate.c unless named; the Lua surface is presentation/ui/lua/map_specs_lua.h).
 *   mspec_arm(mode)              gate.map_specs(1 block | 2 observe): before the first tick (frame thread)
 *   mspec_add(component, ...)    called by X4: AddCacheSpecification's entry jumps here, any thread
 *   mspec_intact()               every gate tick: the entry still jumps to us, else stop MSPEC_STOP_REASON
 *   mspec_restore()              at the stop
 *   mspec_status(out, capacity)  gate.map_specs_status: the MAP_SPECS row
 *   mspec_wants[], mspec_asked_*, mspec_wants_full
 *                                presentation/ui/map_fresh.h: what this client's map asked for */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_map_specs   'block' (default, true) | 'observe': the calls are counted and pass */

/* ---- The entry hook ---- */

#define MSPEC_FN 0x3d5180u
#define MSPEC_SIZE 0x2beu
#define MSPEC_SHA "17388f6d9addb32bb2d58a5e8bfd300095e3130a026538c3d99bcd7231d2698a"
#define MSPEC_STOP_REASON 255u
#define MSPEC_KIND_VIEW 8u /* the map behaviours' kind (and the HUD radar's, a RadarBehavior too) */
#define MSPEC_STUB 0x00u /* on this module's own near page */
#define MSPEC_TRAMPOLINE 0x40u
enum {
    MSPEC_OFF = 0,
    MSPEC_BLOCK = 1,
    MSPEC_OBSERVE = 2
};
typedef void (*mspec_fn)(void *, uint32_t, const uint32_t *, uint32_t, double);
static const unsigned char mspec_head[5] = {0x44, 0x89, 0x4c, 0x24, 0x20}; /* mov [rsp+0x20],r9d */

/* ---- State ---- */

/* The hook: the main thread at arming and at the stop. */
static unsigned char mspec_patched[5];
static unsigned char *mspec_page;
static int mspec_installed, mspec_mode;
static const char *mspec_why = "-";
/* Counters of the calls, any thread (interlocked). */
static volatile LONG64 mspec_calls, mspec_views, mspec_local, mspec_refused, mspec_scope[VIEW_UI_SCOPES];
static volatile LONG64 mspec_last; /* tick << 8 | scope of the last local kind 8 call */
static mspec_fn mspec_original_test; /* tests: X4's function */
static unsigned (*mspec_scope_test)(void); /* tests: the scope */

/* ---- What the map asked for ---- */

/* What this client's map and radar asked for (frame thread; presentation/ui/map_fresh.h sends it). */
#define MSPEC_MAP_FLAGS 9u /* the cached parent and the pose */
#define MSPEC_MAP_TRUNCATION 0x49u /* class 'object': nothing below an object */
#define MSPEC_CLASS_SECTOR 0x58u
#define MSPEC_CLASS_HIGHWAY 0x33u
#define MSPEC_WANTS 64u
typedef struct {
    uint64_t runtime, tick;
} mspec_want;
static mspec_want mspec_wants[MSPEC_WANTS];
static volatile LONG64 mspec_asked_sector, mspec_asked_highway, mspec_asked_other, mspec_wants_full;
static unsigned (*mspec_class_test)(const void *component); /* tests */
static unsigned mspec_class(unsigned char *component) {
    if (mspec_class_test) {
        return mspec_class_test(component);
    }
    return tz_is_class(component, MSPEC_CLASS_SECTOR)    ? MSPEC_CLASS_SECTOR
           : tz_is_class(component, MSPEC_CLASS_HIGHWAY) ? MSPEC_CLASS_HIGHWAY
                                                         : 0u;
}
static void mspec_note(unsigned char *component, uint32_t flags, uint32_t truncation) {
    uint64_t runtime = 0;
    const unsigned klass = component && flags == MSPEC_MAP_FLAGS && truncation == MSPEC_MAP_TRUNCATION
                                   ? mspec_class(component)
                                   : 0u;
    InterlockedIncrement64(klass == MSPEC_CLASS_SECTOR    ? &mspec_asked_sector
                           : klass == MSPEC_CLASS_HIGHWAY ? &mspec_asked_highway
                                                          : &mspec_asked_other);
    if (!klass || !read_local(component + 8, &runtime, 8) || !runtime) {
        return;
    }
    mspec_want *oldest = &mspec_wants[0];
    for (unsigned i = 0; i < MSPEC_WANTS; i++) {
        mspec_want *w = &mspec_wants[i];
        if (w->runtime == runtime) {
            w->tick = stats.issued;
            return;
        }
        if (w->tick < oldest->tick || (!w->runtime && oldest->runtime)) {
            oldest = w;
        }
    }
    if (oldest->runtime && oldest->tick + 30u >= stats.issued) {
        InterlockedIncrement64(&mspec_wants_full);
        return;
    } /* every place is recent */
    oldest->runtime = runtime;
    oldest->tick = stats.issued;
}

/* ---- One call ---- */

/* 1: the call runs X4's function (the simulation's, another kind, or 'observe'). Only a kind 8 call asks for
 * the scope, a stack walk: the simulation's own calls, about 60 a tick, pass at once. */
static int mspec_decide(uint32_t kind) {
    InterlockedIncrement64(&mspec_calls);
    if (mspec_mode == MSPEC_OFF || kind != MSPEC_KIND_VIEW) {
        return 1;
    }
    InterlockedIncrement64(&mspec_views);
    const unsigned scope = mspec_scope_test ? mspec_scope_test() : view_ui_scope();
    if (scope == VIEW_UI_NONE || scope >= VIEW_UI_SCOPES) {
        return 1;
    }
    InterlockedIncrement64(&mspec_local);
    InterlockedIncrement64(&mspec_scope[scope]);
    InterlockedExchange64(&mspec_last, (LONG64)((stats.issued << 8) | scope));
    if (mspec_mode == MSPEC_OBSERVE) {
        return 1;
    }
    InterlockedIncrement64(&mspec_refused);
    return 0;
}
static __attribute__((noinline)) void mspec_add(void *component, uint32_t kind, const uint32_t *flags,
                                                uint32_t truncation, double interval) {
    if (!mspec_decide(kind)) {
        mspec_note(component, flags ? *flags : 0u, truncation);
        return;
    }
    mspec_fn original =
            mspec_original_test ? mspec_original_test : (mspec_fn)(void *)(mspec_page + MSPEC_TRAMPOLINE);
    original(component, kind, flags, truncation, interval);
}

/* ---- Arming, tick check, stop ---- */

/* gate.map_specs(1) block, (2) observe: before the first tick, on the frame thread. */
static int mspec_arm(int mode) {
    DWORD old, ignored;
    int32_t rel;
    if (mspec_installed) {
        if (mode == MSPEC_BLOCK || mode == MSPEC_OBSERVE) {
            mspec_mode = mode;
        }
        return mspec_mode == mode;
    }
    if (mode != MSPEC_BLOCK && mode != MSPEC_OBSERVE) {
        mspec_why = "mode";
        return 0;
    }
    if (stats.issued || !pnat_base) {
        mspec_why = stats.issued ? "late" : "no_image";
        return 0;
    }
    if (!hash_ok(X4B(pnat_base, MSPEC_FN), MSPEC_SIZE, MSPEC_SHA) ||
        memcmp(X4B(pnat_base, MSPEC_FN), mspec_head, sizeof(mspec_head))) {
        mspec_why = "pins";
        return 0;
    }
    if (!mspec_page && !(mspec_page = pslot_alloc_page())) {
        mspec_why = "page";
        return 0;
    }
    if (!VirtualProtect(mspec_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        mspec_why = "protect";
        return 0;
    }
    pview_abs_jump(mspec_page + MSPEC_STUB, (void *)mspec_add);
    memcpy(mspec_page + MSPEC_TRAMPOLINE, mspec_head, sizeof(mspec_head));
    pview_abs_jump(mspec_page + MSPEC_TRAMPOLINE + sizeof(mspec_head),
                   X4B(pnat_base, MSPEC_FN) + sizeof(mspec_head));
    if (!VirtualProtect(mspec_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        mspec_why = "protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), mspec_page, PVIEW_PAGE);
    rel = (int32_t)((intptr_t)(mspec_page + MSPEC_STUB) - (intptr_t)(X4B(pnat_base, MSPEC_FN) + 5));
    mspec_patched[0] = 0xe9;
    memcpy(mspec_patched + 1, &rel, 4);
    mspec_mode = mode;
    if (!pview_cas(MSPEC_FN, mspec_head, mspec_patched, 5)) {
        mspec_mode = MSPEC_OFF;
        mspec_why = "entry";
        return 0;
    }
    mspec_installed = 1;
    mspec_why = "-";
    return 1;
}
/* Every gate tick: the entry still jumps to us (0: lost, stop MSPEC_STOP_REASON). */
static int mspec_intact(void) {
    return !mspec_installed || !memcmp(X4B(pnat_base, MSPEC_FN), mspec_patched, 5);
}
static void mspec_restore(void) {
    if (mspec_installed && pview_cas(MSPEC_FN, mspec_patched, mspec_head, 5)) {
        mspec_installed = 0;
    }
    mspec_mode = MSPEC_OFF;
}

/* ---- Status ---- */

static int mspec_status(char *out, size_t capacity) {
    const uint64_t last = (uint64_t)mspec_last;
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", mspec_installed);
    status_int(&row, "on", mspec_mode != MSPEC_OFF);
    status_text(&row, "mode",
                mspec_mode == MSPEC_BLOCK     ? "block"
                : mspec_mode == MSPEC_OBSERVE ? "observe"
                                              : "off");
    status_i64(&row, "calls", mspec_calls);
    status_i64(&row, "views", mspec_views);
    status_i64(&row, "local", mspec_local);
    status_i64(&row, "refused", mspec_refused);
    status_key(&row, "scopes");
    status_append_i64(&row, mspec_scope[VIEW_UI_PRESENT]);
    status_append_text(&row, "/");
    status_append_i64(&row, mspec_scope[VIEW_UI_VIEW]);
    status_append_text(&row, "/");
    status_append_i64(&row, mspec_scope[VIEW_UI_DISPATCH]);
    status_append_text(&row, "/");
    status_append_i64(&row, mspec_scope[VIEW_UI_RENDER]);
    status_append_text(&row, "/");
    status_append_i64(&row, mspec_scope[VIEW_UI_SLOT6]);
    status_append_text(&row, "/");
    status_append_i64(&row, mspec_scope[VIEW_UI_CAMERA]);
    status_key(&row, "last");
    status_append_u64(&row, last >> 8);
    status_append_text(&row, ":");
    status_append_uint(&row, last & 0xffu);
    status_text(&row, "why", mspec_why);
    return status_end(&row);
}
