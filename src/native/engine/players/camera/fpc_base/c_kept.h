/* FPC base, part kept in C: the UI camera's head and shake links (slot 49 swapped in X4's vtables, the
 * hooks telling the UI camera's calls apart by their return address: no core form yet, CORE-REQUESTS.md).
 * Included by the umbrella at this spot. */

/* ---- The UI's camera: head and shake left out ---- */

typedef void *(*fpcb_pose_fn)(void *link, float *out, double time, unsigned char replace);
static const struct {
    unsigned vtable, pose;
} fpcb_ui_links[2] = {{PWCAM_HEAD_VTABLE, FPCB_HEAD_POSE}, {PWCAM_SHAKE_VTABLE, FPCB_SHAKE_POSE}};
/* Set at arming on the frame thread. */
static fpcb_pose_fn fpcb_pose_of[2]; /* X4's slot 49 of the two classes */
static uintptr_t fpcb_ui_back[2]; /* the UI camera's two calls of it: where they come back to */
static unsigned char *const volatile *fpcb_ui_universe;
static const int *fpcb_ui_none; /* X4's universe, no control position */
static int fpcb_ui_installed;
/* Written by the canonical player's update, read by the UI thread (interlocked). */
static volatile LONG fpcb_at_seat; /* the canonical player's base is its seat (its last call) */
static volatile LONG64 fpcb_ui_kept, fpcb_ui_now, fpcb_ui_max;
/* Diagnostic, read and zeroed by diagnostics/watches/map_watch.h: calls, the largest move
 * (micrometres) and turn (microradians) a link's pose gave the UI's camera, the largest move left out. */
static volatile LONG64 fpcb_uiw_calls, fpcb_uiw_um, fpcb_uiw_urad, fpcb_uiw_kept_um;
static void fpcb_uiw_max(volatile LONG64 *at, double value) {
    const LONG64 v = value >= 0 && value < 1e12 ? (LONG64)value : -1;
    if (v > InterlockedCompareExchange64(at, 0, 0)) {
        InterlockedExchange64(at, v);
    }
}
/* The turn between two poses' rotations (rows out[4..6], [8..10], [12..14]), microradians. */
static double fpcb_turn_urad(const float *a, const float *b) {
    double trace = 0;
    for (unsigned r = 1; r <= 3; r++) {
        for (unsigned c = 0; c < 3; c++) {
            trace += (double)a[4 * r + c] * (double)b[4 * r + c];
        }
    }
    double cosine = (trace - 1.0) / 2.0;
    if (cosine > 1.0) {
        cosine = 1.0;
    }
    if (cosine < -1.0) {
        cosine = -1.0;
    }
    return acos(cosine) * 1e6;
}
/* The eye has no head movement: the canonical player's base is its seat and the picture is from there. */
static int fpcb_ui_still(void) {
    if (fpcb_mode != FPCB_ON || !InterlockedCompareExchange(&fpcb_at_seat, 0, 0) || !fpcb_ui_universe) {
        return 0;
    }
    const unsigned char *const universe = *fpcb_ui_universe, *player, *camera, *shown;
    int position, mode;
    if (!universe) {
        return 0;
    }
    memcpy(&player, universe + FPCB_UNIVERSE_PLAYER, 8);
    memcpy(&camera, universe + FPCB_UNIVERSE_CAMERA, 8);
    memcpy(&shown, universe + FPCB_UNIVERSE_SHOWN, 8);
    if (!player || !camera || shown != camera) {
        return 0;
    }
    memcpy(&position, player + FPCB_POSITION, 4);
    memcpy(&mode, camera + FPCB_CAMERA_MODE, 4);
    return !mode && position != *fpcb_ui_none;
}
static __attribute__((noinline)) void *fpcb_ui_pose(unsigned which, void *link, float *out, double time,
                                                    unsigned char replace, uintptr_t caller) {
    const fpcb_pose_fn pose = fpcb_pose_of[which];
    float kept[16];
    if (caller != fpcb_ui_back[0] && caller != fpcb_ui_back[1]) {
        return pose(link, out, time, replace);
    }
    const int still = fpcb_ui_still();
    memcpy(kept, out, sizeof(kept));
    void *const answer = pose(link, out, time, replace);
    const double x = (double)out[0] - kept[0], y = (double)out[1] - kept[1], z = (double)out[2] - kept[2],
                 moved = sqrt(x * x + y * y + z * z) * 1e6;
    InterlockedIncrement64(&fpcb_uiw_calls);
    if (!still) {
        fpcb_uiw_max(&fpcb_uiw_um, moved);
        fpcb_uiw_max(&fpcb_uiw_urad, fpcb_turn_urad(out, kept));
        return answer;
    }
    fpcb_uiw_max(&fpcb_uiw_kept_um, moved);
    memcpy(out, kept, sizeof(kept));
    const LONG64 um = moved >= 0 && moved < 1e12 ? (LONG64)moved : -1;
    InterlockedExchange64(&fpcb_ui_now, um);
    if (um > InterlockedCompareExchange64(&fpcb_ui_max, 0, 0)) {
        InterlockedExchange64(&fpcb_ui_max, um);
    }
    InterlockedIncrement64(&fpcb_ui_kept);
    return answer;
}
static void *fpcb_head_pose(void *link, float *out, double time, unsigned char replace) {
    return fpcb_ui_pose(0, link, out, time, replace, (uintptr_t)__builtin_return_address(0));
}
static void *fpcb_shake_pose(void *link, float *out, double time, unsigned char replace) {
    return fpcb_ui_pose(1, link, out, time, replace, (uintptr_t)__builtin_return_address(0));
}
static void *const fpcb_ui_hooks[2] = {(void *)fpcb_head_pose, (void *)fpcb_shake_pose};
static int fpcb_ui_swap(unsigned which, void *from, void *to) {
    void *volatile *const slot =
            (void *volatile *)(void *)(X4B(pnat_base, fpcb_ui_links[which].vtable) + FPCB_POSE_SLOT * 8u);
    DWORD old, ignored;
    if (!VirtualProtect((void *)slot, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    const int ok = InterlockedCompareExchangePointer(slot, to, from) == from;
    VirtualProtect((void *)slot, 8, old, &ignored);
    return ok;
}
/* The two functions in the bridge's table, and in each the load of slot 49 and its call. No address in these
 * bytes: the same in every build. */
static int fpcb_ui_pins(unsigned char *base) {
    static const unsigned char load[7] = {0x48, 0x8b, 0xb8, 0x88, 0x01, 0x00, 0x00},
                               call[8] = {0x45, 0x33, 0xc9, 0x48, 0x8b, 0xcb, 0xff, 0xd7};
    void *const *const bridge = (void *const *)(void *)(X4B(base, FPCB_UI_VTABLE));
    return bridge[2] == (void *)(X4B(base, FPCB_UI_PLACE)) &&
           bridge[3] == (void *)(X4B(base, FPCB_UI_TURN)) && !memcmp(X4B(base, 0x97866fu), load, 7) &&
           !memcmp(X4B(base, 0x9789beu), load, 7) && !memcmp(X4B(base, FPCB_UI_PLACE_BACK) - 8, call, 8) &&
           !memcmp(X4B(base, FPCB_UI_TURN_BACK) - 8, call, 8);
}
static void fpcb_ui_restore(void) {
    if (!fpcb_ui_installed) {
        return;
    }
    for (unsigned i = 0; i < 2; i++) {
        fpcb_ui_swap(i, fpcb_ui_hooks[i], (void *)fpcb_pose_of[i]);
    }
    fpcb_ui_installed = 0;
}
/* With the base's hook in: presentation only, so what does not hold leaves the UI as X4 has it. */
static void fpcb_ui_arm(void) {
    if (fpcb_ui_installed || !fpcb_ui_pins(pnat_base)) {
        return;
    }
    fpcb_ui_universe = (unsigned char *const volatile *)(void *)(X4B(pnat_base, VPL_UNIVERSE));
    fpcb_ui_none = (const int *)(void *)(X4B(pnat_base, PEYE_POSITION_NONE));
    fpcb_ui_back[0] = (uintptr_t)(X4B(pnat_base, FPCB_UI_PLACE_BACK));
    fpcb_ui_back[1] = (uintptr_t)(X4B(pnat_base, FPCB_UI_TURN_BACK));
    for (unsigned i = 0; i < 2; i++) {
        fpcb_pose_of[i] = (fpcb_pose_fn)(void *)(X4B(pnat_base, fpcb_ui_links[i].pose));
    }
    if (!fpcb_ui_swap(0, (void *)fpcb_pose_of[0], fpcb_ui_hooks[0])) {
        return;
    }
    if (!fpcb_ui_swap(1, (void *)fpcb_pose_of[1], fpcb_ui_hooks[1])) {
        fpcb_ui_swap(0, fpcb_ui_hooks[0], (void *)fpcb_pose_of[0]);
        return;
    }
    fpcb_ui_installed = 1;
}
