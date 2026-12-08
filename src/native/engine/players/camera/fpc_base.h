/* FPC base: a seated player's eye base is its seat on every PC, not the local camera.
 * X4 copies each PC's own camera into a player's first-person base, so the distances and ranges the
 * simulation reads from a player's entity differed per PC. Here a seated player's base is its seat's
 * UI anchor, for player 1 and every slot k; the UI's camera then leaves out the head and shake links.
 * Turn on: native_gate_fpc_base = true (on by default) | 'observe'.
 * Limits: player 1 at a bridge seat with no anchor still follows the local camera.
 * History: docs/native/history/fpc_base.md */

/* How it works.
 * A jump at the entry of X4's base copy (FPCB_FN) leads to fpcb_copy. For player 1's controller at its seat,
 * and for slot k's at its seat, the base becomes X4's own seat anchor for that seat (FPCB_SEAT), with the
 * simulation's random word held. Anything else runs X4's copy through a trampoline on a private near page.
 * With the base at the seat, the UI's camera would take the head's and shakes' poses off a still eye and so
 * move the UI: slot 49 of those two link classes leaves their pose out for the UI's camera only. */

/* Entry points (Lua methods in players/camera/lua/fpc_base_lua.h; other callers named).
 *   fpcb_arm(mode)                     gate.fpc_base(1|2): the probe, before the first tick
 *   fpcb_copy(fpc)                     called by X4 through the entry's jump: a first update, a seated
 *                                      update, a view switch; simulation thread and presentation scopes
 *   fpcb_head_pose, fpcb_shake_pose    called by X4: slot 49 of the head and shake links (the UI's camera)
 *   fpcb_intact()                      core/gate.c, every gate tick
 *   fpcb_restore()                     core/gate.c, at the stop
 *   fpcb_pin_hash(base, rva, ...)      other modules' pins: X4's own bytes where this module patched
 *   fpcb_status(out, size)             gate.fpc_base_status(): the probe's FPC_BASE row
 *   fpcb_uiw_*, fpcb_at_seat           read and zeroed by diagnostics/watches/map_watch.h's rows */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_fpc_base    true (default) | 'observe': counts the same calls and lets them through
 *   Stop reason: FPCB_STOP_REASON, the entry's jump was lost (checked every gate tick).
 *   Status: fpcb_status, the FPC_BASE row; tools parse its keys. */

/* ---- X4 facts ---- */

#define FPCB_FN 0xd83220u
#define FPCB_SIZE 0xfdu
#define FPCB_SHA "53a8b16b72bb867d2eb6a54d59ea18a15bd1c623533de2237c6418a550c10582"
#define FPCB_RESUME 0xd8322bu /* after sub rsp,0x28 and mov rax,[rip+0x2f966cd] (the universe) */
#define FPCB_SEAT 0x75d110u /* (component, out PosRot, relative to, &control position) -> found */
#define FPCB_SEAT_SIZE 0x142u
#define FPCB_SEAT_SHA "5dda1ded31999c6c7984952e2fef76d8d458d3571186e2e78740e8a3f3180c57"
#define FPCB_STOP_REASON 247u
#define FPCB_MOVEMENT 0x200u /* Component: movement controller */
#define FPCB_BASE 0x2a0u /* FPC: base pose, 64 bytes */
#define FPCB_PARENT 0x70u
#define FPCB_POSITION 0x6ab8u /* Player: control position */
#define FPCB_STUB 0x00u /* on this module's own near page */
#define FPCB_TRAMPOLINE 0x40u
#define FPCB_UI_VTABLE 0x2bae138u /* U::Camera::UICameraBridge */
#define FPCB_UI_PLACE 0x9784f0u /* its slot 2: the UI camera's place */
#define FPCB_UI_TURN 0x978750u /* its slot 3: the UI camera's turn */
#define FPCB_UI_PLACE_BACK 0x978699u /* where each comes back to from a link's slot 49 */
#define FPCB_UI_TURN_BACK 0x9789edu
#define FPCB_HEAD_POSE 0x988af0u /* U::CockpitHeadCameraMovementController slot 49 */
#define FPCB_SHAKE_POSE 0x989310u /* U::ShakingCameraMovementController slot 49 */
#define FPCB_POSE_SLOT 49u /* (link, out PosRot, time, replace): the link's own pose onto out */
#define FPCB_UNIVERSE_PLAYER 0x230u
#define FPCB_UNIVERSE_SHOWN 0x3c8u /* the camera of the picture */
#define FPCB_UNIVERSE_CAMERA 0x3d0u /* the player's camera */
#define FPCB_CAMERA_MODE 0x868u /* 0: the cockpit or on foot */
enum {
    FPCB_OFF = 0,
    FPCB_ON = 1,
    FPCB_OBSERVE = 2
};
typedef void (*fpcb_fn)(void *);
typedef unsigned char (*fpcb_seat_fn)(void *, float *, void *, const int *);
static const unsigned char fpcb_head[5] = {0x48, 0x83, 0xec, 0x28,
                                           0x48}; /* sub rsp,0x28; the first byte of the load */
/* The hook: written at arming and restore, frame thread. */
static unsigned char fpcb_patched[5];
static unsigned char *fpcb_page;
static int fpcb_installed, fpcb_mode;
static const char *fpcb_why = "-";
/* Counters of the status: the simulation thread and presentation scopes, interlocked. */
static volatile LONG64 fpcb_calls, fpcb_p1, fpcb_seated, fpcb_original, fpcb_slots, fpcb_slot_seated,
        fpcb_slot_target, fpcb_kept;
static fpcb_seat_fn fpcb_seat;
static fpcb_fn fpcb_original_test; /* tests: X4's function */
static void *(*fpcb_target_of)(const pslot_slot *s) =
        peye_seat_target; /* the seat's own target (players/camera/pilot_eye.h); tests: theirs */

/* ---- The canonical player's place ---- */

/* The canonical player's parent and control position as the simulation has them (a scope holds slot k's). */
static int fpcb_canonical_place(unsigned char *p1, unsigned char **parent, int *position) {
    if (InterlockedCompareExchange(&pres_open, 0, 0)) {
        *parent = pres_parent_saved;
        memcpy(position, &pres_position_saved, 4);
        return *parent != NULL;
    }
    return read_local(p1 + FPCB_PARENT, parent, 8) && *parent && read_local(p1 + FPCB_POSITION, position, 4);
}
/* X4's seat anchor of `component` relative to `parent` for `position`, into base (identity first); 1 found
 * and finite. The caller holds the simulation's random word. */
static int fpcb_anchor(void *component, float *base, void *parent, const int *position) {
    unsigned char found = 0;
    int fault = 0;
    memset(base, 0, 64);
    base[4] = base[9] = base[14] = 1.0f;
    __try {
        found = fpcb_seat(component, base, parent, position);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (fault || !found) {
        return 0;
    }
    for (unsigned i = 0; i < 16; i++) {
        if (!isfinite(base[i])) {
            return 0;
        }
    }
    return 1;
}

/* ---- Slots 2..N ---- */

/* The slot k (2..N) whose player owns this controller, or 0. A player owns its movement controller
 * and the one its stand-up made. */
static unsigned fpcb_slot_of(const unsigned char *fpc) {
    for (unsigned k = 2; fpc && k <= PILOT_SLOTS; k++) {
        const pslot_slot *s = &pslots[k];
        unsigned char *ctl = NULL;
        if (s->player &&
            (pfslots[k].fpc == fpc || (read_local(s->player + FPCB_MOVEMENT, &ctl, 8) && ctl == fpc))) {
            return k;
        }
    }
    return 0;
}
static void *fpcb_target(const pslot_slot *s) {
    void *target = NULL;
    if (!fpcb_target_of) {
        return NULL;
    }
    __try {
        target = fpcb_target_of(s);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        target = NULL;
    }
    return target;
}
/* Slot k's controller: 1 its seat's UI anchor is its base; -1 its base stays (off its seat, no seat,
 * a fault); 0 X4's copy (observe). Never this client's camera when on. */
static int fpcb_slot_base(unsigned char *fpc, unsigned k) {
    const pslot_slot *s = &pslots[k];
    unsigned char *parent = NULL, *cockpit = NULL;
    int position = 0, found = 0, target = 0;
    InterlockedIncrement64(&fpcb_slots);
    if (fpcb_mode != FPCB_ON || !fpcb_seat) {
        return 0;
    }
    if (!s->seated || s->walking || !s->ship || !read_local(s->player + FPCB_PARENT, &parent, 8) || !parent ||
        !read_local(s->player + FPCB_POSITION, &position, 4)) {
        return -1;
    }
    if (!read_local(s->ship + PSLOT_ROOM, &cockpit, 8)) {
        cockpit = NULL;
    }
    if (parent != s->ship && parent != s->room && parent != cockpit) {
        return -1; /* not at its seat */
    }
    __attribute__((aligned(16))) float base[16];
    uint64_t word = 0, *rng = pres_rng_hold(&word);
    found = fpcb_anchor(s->ship, base, parent, &position);
    if (!found) { /* the seat's own target (an L or XL bridge) */
        void *at = fpcb_target(s);
        if (at && at != (void *)s->ship) {
            found = fpcb_anchor(at, base, parent, &position);
            target = found;
        }
    }
    pres_rng_back(rng, word);
    if (!found) {
        return -1;
    }
    memcpy(fpc + FPCB_BASE, base, 64);
    InterlockedIncrement64(&fpcb_slot_seated);
    if (target) {
        InterlockedIncrement64(&fpcb_slot_target);
    }
    return 1;
}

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

/* ---- Player 1 and the entry ---- */

/* The canonical player's base: 1 its seat, 0 X4's copy. */
static int fpcb_p1_base(unsigned char *fpc, unsigned char *p1) {
    unsigned char *ship = pilot_slots[0].object, *parent = NULL, *cockpit = NULL;
    int position = 0;
    if (fpcb_mode != FPCB_ON || !fpcb_seat || !ship || !fpcb_canonical_place(p1, &parent, &position)) {
        return 0;
    }
    if (!read_local(ship + PSLOT_ROOM, &cockpit, 8)) {
        cockpit = NULL;
    }
    if (parent != ship && parent != cockpit) {
        return 0; /* not at its seat (on foot, docked elsewhere) */
    }
    __attribute__((aligned(16))) float base[16];
    uint64_t word = 0, *rng = pres_rng_hold(&word);
    const int found = fpcb_anchor(ship, base, parent, &position);
    pres_rng_back(rng, word);
    if (!found) {
        return 0;
    }
    memcpy(fpc + FPCB_BASE, base, 64);
    InterlockedIncrement64(&fpcb_seated);
    return 1;
}
/* 1: the FPC got its seat as its base (the canonical player's or slot k's); -1: a slot's, kept; 0: X4's copy. */
static int fpcb_seat_base(unsigned char *fpc) {
    unsigned char *p1 = pslot_p1, *ctl = NULL;
    InterlockedIncrement64(&fpcb_calls);
    if (!p1 || !fpc || !read_local(p1 + FPCB_MOVEMENT, &ctl, 8) || ctl != fpc) {
        const unsigned k = fpcb_slot_of(fpc);
        return k ? fpcb_slot_base(fpc, k) : 0;
    }
    InterlockedIncrement64(&fpcb_p1);
    const int seated = fpcb_p1_base(fpc, p1);
    InterlockedExchange(&fpcb_at_seat, seated); /* stored once, after: the UI may ask on another thread */
    return seated;
}
static __attribute__((noinline)) void fpcb_copy(unsigned char *fpc) {
    const int seat = fpcb_seat_base(fpc);
    if (seat > 0) {
        return;
    }
    if (seat < 0) {
        InterlockedIncrement64(&fpcb_kept);
        return;
    }
    InterlockedIncrement64(&fpcb_original);
    fpcb_fn original =
            fpcb_original_test ? fpcb_original_test : (fpcb_fn)(void *)(fpcb_page + FPCB_TRAMPOLINE);
    original(fpc);
}

/* ---- Pins seen as X4 has them ---- */

/* Another module's pin of the hooked function sees the entry's five stock bytes in place of the jump.
 * The same for the camera's head functions under presentation/render/head_own.h's hooks. */
static int hown_pin_view(const unsigned char *base, unsigned rva, unsigned size, const char *sha, int *ok);
static int fpcb_pin_hash(const unsigned char *base, unsigned rva, unsigned size, const char *sha) {
    int seen = 0;
    if (hown_pin_view(base, rva, size, sha, &seen)) {
        return seen;
    }
    if (rva != FPCB_FN || !fpcb_installed || base != pnat_base || size > FPCB_SIZE) {
        return hash_ok(X4B(base, rva), size, sha);
    }
    unsigned char copy[FPCB_SIZE];
    memcpy(copy, X4B(base, rva), size);
    memcpy(copy, fpcb_head, sizeof(fpcb_head));
    return hash_ok(copy, size, sha);
}

/* ---- Install, check, restore ---- */

/* gate.fpc_base(1) on, (2) observe: before the first tick, on the frame thread. */
static int fpcb_arm(int mode) {
    DWORD old, ignored;
    int32_t rel;
    if (fpcb_installed) {
        if (mode == FPCB_ON || mode == FPCB_OBSERVE) {
            fpcb_mode = mode;
        }
        return fpcb_mode == mode;
    }
    if (mode != FPCB_ON && mode != FPCB_OBSERVE) {
        fpcb_why = "mode";
        return 0;
    }
    if (stats.issued || !pnat_base) {
        fpcb_why = stats.issued ? "late" : "no_image";
        return 0;
    }
    if (!hash_ok(X4B(pnat_base, FPCB_FN), FPCB_SIZE, FPCB_SHA) ||
        memcmp(X4B(pnat_base, FPCB_FN), fpcb_head, sizeof(fpcb_head)) ||
        !hash_ok(X4B(pnat_base, FPCB_SEAT), FPCB_SEAT_SIZE, FPCB_SEAT_SHA)) {
        fpcb_why = "pins";
        return 0;
    }
    if (!fpcb_page && !(fpcb_page = pslot_alloc_page())) {
        fpcb_why = "page";
        return 0;
    }
    if (!VirtualProtect(fpcb_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        fpcb_why = "protect";
        return 0;
    }
    pview_abs_jump(fpcb_page + FPCB_STUB, (void *)fpcb_copy);
    {
        unsigned char *t = fpcb_page + FPCB_TRAMPOLINE;
        static const unsigned char sub[4] = {0x48, 0x83, 0xec, 0x28},
                                   load[3] = {0x48, 0x8b, 0x00}; /* sub rsp,0x28 / mov rax,[rax] */
        memcpy(t, sub, 4);
        t += 4;
        t += pview_mov_rax(t, X4B(pnat_base, VPL_UNIVERSE)); /* mov rax,&universe */
        memcpy(t, load, 3);
        t += 3;
        pview_abs_jump(t, X4B(pnat_base, FPCB_RESUME));
    }
    if (!VirtualProtect(fpcb_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        fpcb_why = "protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), fpcb_page, PVIEW_PAGE);
    fpcb_seat = (fpcb_seat_fn)(void *)(X4B(pnat_base, FPCB_SEAT));
    rel = (int32_t)((intptr_t)(fpcb_page + FPCB_STUB) - (intptr_t)(X4B(pnat_base, FPCB_FN) + 5));
    fpcb_patched[0] = 0xe9;
    memcpy(fpcb_patched + 1, &rel, 4);
    fpcb_mode = mode;
    if (!pview_cas(FPCB_FN, fpcb_head, fpcb_patched, 5)) {
        fpcb_mode = FPCB_OFF;
        fpcb_why = "entry";
        return 0;
    }
    fpcb_installed = 1;
    fpcb_why = "-";
    fpcb_ui_arm();
    return 1;
}
/* Every gate tick: the entry still jumps to us (0: lost, stop FPCB_STOP_REASON). */
static int fpcb_intact(void) {
    return !fpcb_installed || !memcmp(X4B(pnat_base, FPCB_FN), fpcb_patched, 5);
}
static void fpcb_restore(void) {
    fpcb_ui_restore();
    InterlockedExchange(&fpcb_at_seat, 0);
    if (fpcb_installed && pview_cas(FPCB_FN, fpcb_patched, fpcb_head, 5)) {
        fpcb_installed = 0;
    }
    fpcb_mode = FPCB_OFF;
}

/* ---- Status ---- */

static int fpcb_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", fpcb_installed);
    status_int(&row, "on", fpcb_mode != FPCB_OFF);
    status_text(&row, "mode", fpcb_mode == FPCB_ON ? "on" : fpcb_mode == FPCB_OBSERVE ? "observe" : "off");
    status_i64(&row, "calls", fpcb_calls);
    status_i64(&row, "p1", fpcb_p1);
    status_i64(&row, "seated", fpcb_seated);
    status_i64(&row, "original", fpcb_original);
    status_i64(&row, "slots", fpcb_slots);
    status_i64(&row, "slot_seated", fpcb_slot_seated);
    status_i64(&row, "slot_target", fpcb_slot_target);
    status_i64(&row, "kept", fpcb_kept);
    status_text(&row, "why", fpcb_why);
    status_key(&row, "ui");
    status_append_int(&row, fpcb_ui_installed);
    status_append_text(&row, "/");
    status_append_i64(&row, fpcb_ui_kept);
    status_append_text(&row, "/");
    status_append_i64(&row, fpcb_ui_now);
    status_append_text(&row, "/");
    status_append_i64(&row, fpcb_ui_max);
    return status_end(&row);
}
