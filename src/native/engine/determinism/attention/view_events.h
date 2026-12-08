/* View events: a client's own view keys post no view event into the simulation.
 * X4 posts an event on the player at each switch of view, so MD ran on one client alone.
 * The cockpit, external, target and floating view events are dropped for every player alike.
 * Turn on: native_gate_view_events = true; on in every session.
 * Limits: a pin that does not match refuses the arming, and the session stops before its first tick.
 * History: docs/native/history/view_events.md */

/* How it works.
 * The four PostEvent calls of X4's view switches point at vev_post. While the module is on, an event of
 * one of the four kinds is released as PostEvent releases a dispatched one, through its deleting
 * destructor, and not posted. Any other event goes to X4's PostEvent unchanged. */

/* Entry points (callers in core/gate.c; the lua_* ones in lua/view_events_lua.h).
 *   vev_arm()              lua_view_events, from the probe before the first tick: pins, then the four calls
 *   vev_post(...)          called by X4: the four re-pointed PostEvent calls, when a player switches view
 *   vev_restore()          finish, at the stop: X4's calls back
 *   vev_status(out, size)  lua_view_events_status: the VIEW_EVENTS status row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_view_events  true (default): drop the four view events
 * No stop reason; the status row's why= names a refused arming. */

/* ---- X4's code and data (9.00 addresses; the build table maps later builds) ---- */

#define VEV_POST X4_RVA_EVENT_SOURCE_POST_EVENT
#define VEV_POST_SIZE 807u
#define VEV_POST_SHA "5ca12a5d17041238645af6d6028c718bb3714cc53e9dd6963769d51827087c0d"
#define VEV_DTOR 0xf04b0u /* the four events' vtable slot 0: their deleting destructor (this, flags) */
#define VEV_STUB 0xfc0u /* on the slots' near page, after the door trampoline (0xfa0 + 19) */
#define VEV_KINDS 4u
/* each site's pinned window: 0x70 bytes before the call to 0x10 after its start */
#define VEV_PIN_BEFORE 0x70u
#define VEV_PIN_SIZE 0x80u
static const struct {
    uint32_t site, vtable;
    const char *sha, *name;
} vev_sites[VEV_KINDS] = {{0x9fa361u, 0x2baf538u,
                           "f38c6f23589c3e27a1759e08233775f0eec27e6db40ab6760f78b1ac3dcabe16", "cockpit"},
                          {0x9fa8d8u, 0x2baf420u,
                           "3d0d2e9a398971dcbfeaa2e80fb8ec73b25d305a23ae9005388c14c44d2e233c", "external"},
                          {0x9fafc1u, 0x2baf3e8u,
                           "5d1abfb14d091b387e74cbb25d2a08e2178ed46b65ff57b16a85274ab5c20c6f",
                           "external_target"},
                          {0x9fb636u, 0x2baf490u,
                           "ab21b35a48344086cb549844cb2245d516f234d65a7516d10332ec65fc540b27", "floating"}};

/* ---- State ---- */

/* X4's PostEvent and the events' destructor, set by the arm (the tests set their own). */
typedef uintptr_t (*vev_post_fn)(unsigned char *, unsigned char *, double, unsigned char);
typedef void *(*vev_dtor_fn)(void *, unsigned);
static vev_post_fn vev_native_post;
static vev_dtor_fn vev_native_dtor;
/* The image the vtables are compared in (pnat_base; a fake image in the tests). */
static unsigned char *vev_base;
/* 1 while events are dropped: written by the arm and the stop, read by vev_post on X4's thread. */
static volatile LONG vev_on;
static int vev_installed;
static const char *vev_why = "-";
static unsigned char vev_patched[VEV_KINDS][5]; /* each site's original call bytes */
static volatile LONG64 vev_dropped[VEV_KINDS], vev_passed;

/* ---- The wrapper ---- */

/* Which of the four view events `event` is (-1: another event, or unreadable). */
static int vev_kind(const unsigned char *event) {
    uintptr_t vt = 0;
    if (!event || !vev_base || !read_local(event, &vt, 8)) {
        return -1;
    }
    for (unsigned i = 0; i < VEV_KINDS; i++) {
        if (vt == (uintptr_t)(X4B(vev_base, vev_sites[i].vtable))) {
            return (int)i;
        }
    }
    return -1;
}
/* X4's PostEvent at the four view switches: a view event is released, anything else posted. */
static uintptr_t vev_post(unsigned char *source, unsigned char *event, double time, unsigned char immediate) {
    const int k = vev_on ? vev_kind(event) : -1;
    if (k >= 0) {
        InterlockedIncrement64(&vev_dropped[k]);
        (void)vev_native_dtor(event, 1);
        return 0;
    }
    InterlockedIncrement64(&vev_passed);
    return vev_native_post(source, event, time, immediate);
}

/* ---- Arm and restore ---- */

static int vev_refuse(const char *why) {
    vev_why = why;
    return 0;
}
/* Once, on the UI thread before the first tick: PostEvent, the call sites and the destructor as pinned. */
static int vev_arm(void) {
    if (vev_installed) {
        InterlockedExchange(&vev_on, 1);
        return 1;
    }
    if (stats.issued || GetCurrentThreadId() != ui_thread || !pnat_base) {
        return 0;
    }
    if (!hash_ok(X4B(pnat_base, VEV_POST), VEV_POST_SIZE, VEV_POST_SHA)) {
        return vev_refuse("post");
    }
    for (unsigned i = 0; i < VEV_KINDS; i++) {
        uintptr_t slot0 = 0;
        if (!hash_ok(X4B(pnat_base, vev_sites[i].site) - VEV_PIN_BEFORE, VEV_PIN_SIZE, vev_sites[i].sha)) {
            return vev_refuse("site");
        }
        if (!read_local(X4B(pnat_base, vev_sites[i].vtable), &slot0, 8) ||
            slot0 != (uintptr_t)(X4B(pnat_base, VEV_DTOR))) {
            return vev_refuse("destructor");
        }
    }
    if (!pslot_page && !(pslot_page = pslot_alloc_page())) {
        return vev_refuse("page");
    }
    vev_base = pnat_base;
    vev_native_post = (vev_post_fn)(void *)(X4B(pnat_base, VEV_POST));
    vev_native_dtor = (vev_dtor_fn)(void *)(X4B(pnat_base, VEV_DTOR));
    for (unsigned i = 0; i < VEV_KINDS; i++) {
        if (pres_site_install(vev_sites[i].site, VEV_POST, VEV_STUB, (void *)vev_post, vev_patched[i])) {
            continue;
        }
        while (i--) {
            (void)pres_site_uninstall(vev_sites[i].site, VEV_POST, vev_patched[i]);
        }
        return vev_refuse("install");
    }
    vev_installed = 1;
    vev_why = "-";
    InterlockedExchange(&vev_on, 1);
    return 1;
}
/* The sites stay ours when X4's calls cannot be put back (vev_post then passes everything through). */
static void vev_restore(void) {
    InterlockedExchange(&vev_on, 0);
    if (!vev_installed) {
        return;
    }
    unsigned back = 0;
    for (unsigned i = 0; i < VEV_KINDS; i++) {
        back += pres_site_uninstall(vev_sites[i].site, VEV_POST, vev_patched[i]) != 0;
    }
    if (back == VEV_KINDS) {
        vev_installed = 0;
    }
}

/* ---- Status row ---- */

/* dropped= counts cockpit/external/external_target/floating. */
static int vev_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", vev_installed);
    status_int(&row, "on", vev_on);
    status_key(&row, "dropped");
    status_append_i64(&row, vev_dropped[0]);
    status_append_text(&row, "/");
    status_append_i64(&row, vev_dropped[1]);
    status_append_text(&row, "/");
    status_append_i64(&row, vev_dropped[2]);
    status_append_text(&row, "/");
    status_append_i64(&row, vev_dropped[3]);
    status_i64(&row, "passed", vev_passed);
    status_text(&row, "why", vev_why);
    return status_end(&row);
}
