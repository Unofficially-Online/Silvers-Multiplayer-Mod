/* Region camera, part: passes idle, the page's camera slots, the world going, the stand-ins as read. */
#ifndef X4MP_RUST_REGION_CAMERA /* this part's C; Rust: src/native/rust/engine (world) */

/* No pass that reads a patched site can be running (region: the region pass,
 * traffic: the mass traffic pass; fields run on the simulation thread): no task
 * yet, or its last pass done (the next kick comes from the MoveWorker's frame end). */
static int rc_passes_idle(void) {
    unsigned char *task;
    const unsigned context = rc_armed_groups & (1u << RC_CONTEXT); /* SetParent runs in both passes too */
    if ((context || (rc_armed_groups & (1u << RC_REGION))) && (task = mt_task(&mt_region)) &&
        !mt_pass_idle(&mt_region, task)) {
        return 0;
    }
    if ((context || (rc_armed_groups & (1u << RC_TRAFFIC))) && (task = mt_task(&mt_traffic)) &&
        !mt_ready(&mt_traffic, task)) {
        return 0;
    }
    return 1;
}
static void *volatile *rc_manager_camera(void) {
    return (void *volatile *)(rc_page + RC_MANAGER + 0xb0);
}
static void *volatile *rc_shadow_player(void) {
    return (void *volatile *)(rc_page + RC_SHADOW + 0x230);
}
static void *volatile *rc_shadow_camera(void) {
    return (void *volatile *)(rc_page + RC_SHADOW + 0x3d0);
}
static void *volatile *rc_manager2_camera(void) {
    return (void *volatile *)(rc_page + RC_MANAGER2 + 0xb0);
}
static void *volatile *rc_k_manager_camera(unsigned k) {
    return (void *volatile *)(rc_page + rc_k_manager[k] + 0xb0);
}
/* The world going or gone: X4's teardown under way (determinism/physics/mass_traffic.h MT_TEARDOWN), or
 * g_Universe no longer the universe the stand-ins were latched in. From the first sight until the next
 * install no stand-in answers: every stub asks X4, and the shadow universes hold X4's own player and camera
 * again (rc_standins_off). The main thread's frame wait, every stub read and every frame look
 * (rc_teardown_watch). */
static volatile LONG rc_gone; /* the world went: the stand-ins are off until the next install */
static void *volatile rc_universe; /* g_Universe when the stand-ins were first latched (rc_frame_body) */
static volatile LONG64 rc_gone_asks,
        rc_gone_offs; /* stub reads answered by X4 since; times the stand-ins went off */
static void rc_standins_off(void);
static int rc_world_gone(void) {
    if (InterlockedCompareExchange(&rc_gone, 0, 0)) {
        return 1;
    }
    if (!rc_installed) {
        return 0;
    }
    void *const latched = rc_universe, *const now = image ? *(void *volatile *)(X4P(RC_UNIVERSE)) : NULL;
    if (!mt_world_going() && (!latched || now == latched)) {
        return 0;
    }
    if (!InterlockedExchange(&rc_gone, 1)) {
        InterlockedIncrement64(&rc_gone_offs);
        rc_standins_off();
    }
    return 1;
}
/* The main thread's frame wait (presentation/render/render_midstep.h rmid_wait): a teardown seen while it
 * runs. */
static void rc_teardown_watch(void) {
    if (rc_installed && rc_page) {
        rc_world_gone();
    }
}
/* A stand-in camera as the stubs read it: none once the world went. */
static void *rc_standin(void *volatile *slot) {
    if (!rc_page) {
        return NULL;
    }
    if (rc_world_gone()) {
        InterlockedIncrement64(&rc_gone_asks);
        return NULL;
    }
    return *slot;
}
/* Stand-ins 2..7 (k): the first view point of each sector neither view point 1 nor 2 is in, slot order, while
 * native_gate_viewpoint_standins allows (rc_standins_max, 2..VIEW_MAX); rc_more of them are set. */
static unsigned rc_standins_max = 2u, rc_standins_armed, rc_k_next[VIEW_MAX];
static volatile LONG rc_more;
static void *volatile rc_k_sector[VIEW_MAX], *volatile rc_k_cluster[VIEW_MAX], *volatile rc_k_zone[VIEW_MAX];
#endif
/* policy.h: answers.h asks it first. */
static void *rc_k_cluster_of(unsigned k);
