/* UI holds: what one client's UI shows never keeps a temporary ship alive in the simulation.
 * X4 lets a component its UI refers to (a HUD target, a menu) hold mass traffic ships and their sources, and
 * a held traffic ship ends differently. Here the UI's two hold calls reach nothing of the simulation;
 * holds X4 took before the arming are given back as X4 took them.
 * Turn on: native_gate_ui_holds (on in every session). When X4's code differs it stays off and says so.
 * Limits: a traffic ship a player targets can leave while shown; a camera anchored to one is not covered.
 * History: docs/native/history/ui_holds.md */

/* Entry points (the Lua surface is presentation/ui/replay/lua/ui_holds_lua.h).
 *   uih_arm()                     gate.ui_holds(1), the probe: before the first tick
 *   uih_keep_add, uih_keep_drop   called by X4 from the two re-pointed sites, on X4's UI thread
 *   uih_restore()                 core/gate.c finish, at the stop
 *   uih_status(out, capacity)     gate.ui_holds_status: the UI_HOLDS row and UI_HOLDS_ARMED */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_ui_holds   default on; needs native_gate_pilot_foot_bodies. No stop reason: a pin that
 *                          does not match leaves X4 as it is, and the status says so. */

/* ---- X4 code: the hold function, its two UI callers, their call sites ---- */

#define UIH_KEEP 0x6e54c0u
#define UIH_KEEP_SIZE 0x142u
#define UIH_KEEP_SHA "5945adcf1a71df19845afecb5b40d9b0046dda6c2e505ab9d8d1d046eede0840"
#define UIH_ADD 0x8e8070u
#define UIH_ADD_SIZE 0x19cu
#define UIH_ADD_SHA "9158d38d408675e7c23b75c7bc9e71eb43f71553d1d7a2ce59dca218e08c7162"
#define UIH_DROP 0x8e8210u
#define UIH_DROP_SIZE 0x23du
#define UIH_DROP_SHA "0b492ddbbb23b0e0545c09d9cdb7904c836393ab47dd49dd8209f6b1aea91942"
#define UIH_SITE_ADD 0x8e81c9u
#define UIH_SITE_DROP 0x8e829bu
#define UIH_STUB_ADD 0xf00u /* on the slots' near page, far behind the others */
#define UIH_STUB_DROP 0xf20u
#define UIH_MAP 0x430u /* Universe: the UI's counted map of components (node +0x20 component, +0x28 count) */
#define UIH_NATIVE 256u
typedef uint64_t (*uih_keep_fn)(void *, unsigned char);

/* ---- State ---- */

/* The install: written on the UI thread at the arming and the stop; uih_on is interlocked. */
static uih_keep_fn uih_native_keep; /* the image's 0x6e54c0, a test's */
static int uih_installed;
static volatile LONG uih_on;
static unsigned char uih_patched[2][5];
static struct {
    void *component;
    unsigned count;
} uih_held[UIH_NATIVE]; /* holds X4 took natively before the arming */
/* The spin lock over uih_held. */
static volatile LONG uih_lock;
/* Calls kept from the simulation, and calls passed to X4: interlocked. */
static volatile LONG64 uih_adds, uih_drops, uih_passed_adds, uih_passed_drops;
static unsigned uih_native_count; /* components found in the UI's map at the arming */

/* ---- Holds X4 took before the arming ---- */

static void uih_enter(void) {
    while (InterlockedCompareExchange(&uih_lock, 1, 0)) {
        YieldProcessor();
    }
}
static void uih_leave(void) {
    InterlockedExchange(&uih_lock, 0);
}
/* A hold X4 took natively for this component is given back natively; 1 when there was one. */
static int uih_take_native(void *component) {
    int found = 0;
    uih_enter();
    for (unsigned i = 0; i < UIH_NATIVE; i++) {
        if (uih_held[i].component == component && uih_held[i].count) {
            if (!--uih_held[i].count) {
                uih_held[i].component = NULL;
            }
            found = 1;
            break;
        }
    }
    uih_leave();
    return found;
}
/* Remembers a hold X4 took natively, so that it is given back natively. */
static void uih_note_native(void *component, unsigned count) {
    if (!component || !count) {
        return;
    }
    uih_enter();
    unsigned free_at = UIH_NATIVE;
    for (unsigned i = 0; i < UIH_NATIVE; i++) {
        if (uih_held[i].component == component) {
            uih_held[i].count += count;
            free_at = UIH_NATIVE + 1;
            break;
        }
        if (!uih_held[i].component && free_at == UIH_NATIVE) {
            free_at = i;
        }
    }
    if (free_at < UIH_NATIVE) {
        uih_held[free_at].component = component;
        uih_held[free_at].count = count;
    }
    uih_leave();
}
/* The UI's map as it is at the arming: every component it holds, with its count. A bounded in-order walk. */
static void uih_read_map(unsigned char *node, unsigned char *head, unsigned depth) {
    unsigned char *left = NULL, *right = NULL, *component = NULL;
    int count = 0;
    if (!node || node == head || depth > 48 || uih_native_count >= 4096) {
        return;
    }
    if (!read_local(node + 8, &left, 8) || !read_local(node + 0x10, &right, 8) ||
        !read_local(node + 0x20, &component, 8) || !read_local(node + 0x28, &count, 4)) {
        return;
    }
    uih_read_map(left, head, depth + 1);
    if (component && count > 0) {
        uih_note_native(component, (unsigned)count);
        ++uih_native_count;
    }
    uih_read_map(right, head, depth + 1);
}

/* ---- The wrapper ---- */

/* On: a hold of the UI reaches nothing; a release gives back only a hold X4 took natively. */
static uint64_t uih_keep(void *component, unsigned char on) {
    if (!InterlockedCompareExchange(&uih_on, 0,
                                    0)) { /* off: X4's own, and remembered so it is given back as taken */
        if (on) {
            uih_note_native(component, 1);
            InterlockedIncrement64(&uih_passed_adds);
        } else {
            (void)uih_take_native(component);
            InterlockedIncrement64(&uih_passed_drops);
        }
        return uih_native_keep ? uih_native_keep(component, on) : 0;
    }
    if (on) {
        InterlockedIncrement64(&uih_adds);
        return 0;
    }
    if (uih_take_native(component)) {
        InterlockedIncrement64(&uih_passed_drops);
        return uih_native_keep ? uih_native_keep(component, 0) : 0;
    }
    InterlockedIncrement64(&uih_drops);
    return 0;
}
/* The targets of the add site's stub and the drop site's stub. */
static uint64_t uih_keep_add(void *component, unsigned char on) {
    return uih_keep(component, on);
}
static uint64_t uih_keep_drop(void *component, unsigned char on) {
    return uih_keep(component, on);
}

/* ---- Arm and restore ---- */

/* On the UI thread before the first tick: the pins, the UI's map read, both sites made ours. */
static int uih_arm(void) {
    if (uih_installed) {
        InterlockedExchange(&uih_on, 1);
        return 1;
    }
    if (stats.issued || GetCurrentThreadId() != ui_thread || !pnat_base) {
        return 0;
    }
    if (!hash_ok(X4P(UIH_KEEP), UIH_KEEP_SIZE, UIH_KEEP_SHA) ||
        !hash_ok(X4P(UIH_ADD), UIH_ADD_SIZE, UIH_ADD_SHA) ||
        !hash_ok(X4P(UIH_DROP), UIH_DROP_SIZE, UIH_DROP_SHA)) {
        return 0;
    }
    if (!pslot_page && !(pslot_page = pslot_alloc_page())) {
        return 0;
    }
    uih_native_keep = (uih_keep_fn)(X4P(UIH_KEEP));
    memset(uih_held, 0, sizeof(uih_held));
    uih_native_count = 0;
    uih_adds = uih_drops = uih_passed_adds = uih_passed_drops = 0;
    {
        unsigned char *universe = NULL, *root = NULL;
        if (read_local(X4B(pnat_base, VPL_UNIVERSE), &universe, 8) && universe &&
            read_local(universe + UIH_MAP + 8, &root, 8)) {
            uih_read_map(root, universe + UIH_MAP, 0);
        }
    }
    if (!pres_site_install(UIH_SITE_ADD, UIH_KEEP, UIH_STUB_ADD, (void *)uih_keep_add, uih_patched[0])) {
        return 0;
    }
    if (!pres_site_install(UIH_SITE_DROP, UIH_KEEP, UIH_STUB_DROP, (void *)uih_keep_drop, uih_patched[1])) {
        (void)pres_site_uninstall(UIH_SITE_ADD, UIH_KEEP, uih_patched[0]);
        return 0;
    }
    uih_installed = 1;
    InterlockedExchange(&uih_on, 1);
    return 1;
}
/* The sites stay ours when X4's calls cannot be put back (the wrapper then passes everything through). */
static void uih_restore(void) {
    InterlockedExchange(&uih_on, 0);
    if (!uih_installed) {
        return;
    }
    if (pres_site_uninstall(UIH_SITE_ADD, UIH_KEEP, uih_patched[0]) &&
        pres_site_uninstall(UIH_SITE_DROP, UIH_KEEP, uih_patched[1])) {
        uih_installed = 0;
    }
}
/* ---- Status ---- */

/* "holds=installed/on/adds/drops/passed_adds/passed_drops/native"; the length, 0 when it does not fit. */
static int uih_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_key(&row, "holds");
    status_append_int(&row, uih_installed);
    status_append_text(&row, "/");
    status_append_int(&row, uih_on);
    status_append_text(&row, "/");
    status_append_i64(&row, uih_adds);
    status_append_text(&row, "/");
    status_append_i64(&row, uih_drops);
    status_append_text(&row, "/");
    status_append_i64(&row, uih_passed_adds);
    status_append_text(&row, "/");
    status_append_i64(&row, uih_passed_drops);
    status_append_text(&row, "/");
    status_append_uint(&row, uih_native_count);
    return status_end(&row);
}
