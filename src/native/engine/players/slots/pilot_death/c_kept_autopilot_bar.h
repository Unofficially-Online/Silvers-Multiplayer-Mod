/* Pilot death, part: the autopilot's bar and its hold on this client's flight input, for this client's own
 * player only, and the hand-over at an autopilot's stop. Installed with the ship computer's sites. */

/* ---- The autopilot's bar ---- */

/* AutopilotStart and AutopilotStop tell this client's HUD (the UI controller's slots 84 and 17). They are
 * replayed for every player on every client, so every start showed the bar on every screen. X4's call is made
 * only when the bar is this client's player's; the autopilot word, the sound and the rest stay X4's. Pinned:
 * both routines whole.
 * Status: bar=installed/shown/hidden/kept (in the computer's fields). */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_BAR_SHOW_FN 0xd9c920u /* the HUD's autopilot on: the word, the bar, the sound */
#define PVEHK_BAR_SHOW_FN_SIZE 0x175u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_BAR_SHOW_FN_SHA "48784e562f75db370e27850022b5a8fb6cd21d724203859f8b408ebcbe60c720"
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_BAR_HIDE_FN 0xd9caa0u /* the HUD's autopilot off: the word, the bar */
#define PVEHK_BAR_HIDE_FN_SIZE 0x181u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_BAR_HIDE_FN_SHA "384cdc709c6133db87332d426748b07d21b85c655d2c36aa33f415cf25cc286d"
#endif
/* mov rcx,[rcx]; test rcx,rcx; je 0xd9c987; mov rax,[rcx]; call [rax+0x2a0] */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_BAR_SHOW 0xd9c976u
#endif
/* mov rcx,[rcx]; test rcx,rcx; je 0xd9cae5; mov rax,[rcx]; call [rax+0x88] */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_BAR_HIDE 0xd9cad4u
#define PVEHK_BAR_CALL 0xbu /* X4's call (ff 90 disp32) from the site */
#define PVEHK_BAR_PAST 0x11u /* the instruction after X4's call, from the site */
#define PVEHK_BAR_SHOW_STUB 0xea0u /* on the slots' near page */
#define PVEHK_BAR_HIDE_STUB 0xec0u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static const unsigned char pvehk_bar_original[8] = {
        0x48, 0x8b, 0x09, 0x48, 0x85, 0xc9, 0x74, 0x09}; /* mov rcx,[rcx]; test rcx,rcx; je +9 */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static int pvehk_bar_pins_ok, pvehk_bar_installed;
static unsigned char pvehk_bar_show_patched[8], pvehk_bar_hide_patched[8];
static int32_t pvehk_bar_show_disp, pvehk_bar_hide_disp; /* X4's calls' vtable offsets (0x2a0, 0x88) */
static volatile LONG64 pvehk_bar_shown, pvehk_bar_hidden, pvehk_bar_kept;
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (bar_sites.rs) */
static int pvehk_bar_pins(void) {
    return hash_ok(X4P(PVEHK_BAR_SHOW_FN), PVEHK_BAR_SHOW_FN_SIZE, PVEHK_BAR_SHOW_FN_SHA) &&
           hash_ok(X4P(PVEHK_BAR_HIDE_FN), PVEHK_BAR_HIDE_FN_SIZE, PVEHK_BAR_HIDE_FN_SHA);
}
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (autopilot_bar) */
/* Whether the bar X4 is about to show or hide belongs to this client's own player. */
static int pvehk_bar_own(void) {
    if (GetCurrentThreadId() != ui_thread) {
        return 1;
    }
    const unsigned own = pstk_capture_slot ? pstk_capture_slot : 1u, scope = pstk_scope_slot;
    if (scope >= 2 && scope <= PILOT_SLOTS) {
        return scope == own;
    }
    if (InterlockedCompareExchange(&pres_open, 0, 0)) {
        return 1;
    }
    return own == 1u;
}
static void pvehk_bar_call(void **holder, int32_t disp, volatile LONG64 *done) {
    void *ui = holder ? *holder : NULL;
    if (!ui) {
        return; /* X4's je: no UI controller, no call */
    }
    if (pvehk_bar_installed && !pvehk_bar_own()) {
        InterlockedIncrement64(&pvehk_bar_kept);
        return;
    }
    InterlockedIncrement64(done);
    void (*const fn)(void *) = *(void (**)(void *))(*(unsigned char **)ui + disp);
    fn(ui);
}
static void pvehk_bar_show(void **holder) {
    pvehk_bar_call(holder, pvehk_bar_show_disp, &pvehk_bar_shown);
}
static void pvehk_bar_hide(void **holder) {
    pvehk_bar_call(holder, pvehk_bar_hide_disp, &pvehk_bar_hidden);
}
#endif

/* ---- The hold on this client's flight input ---- */

/* With the flight control on, AutopilotStart calls the release (0xd9c250) and AutopilotStop the take
 * (0xd9c590). Both write this client's own input object: +0x9062, the switch of its flight input, and
 * +0x9064. So another player's start turned this player's mouse steering off. For another player's start or
 * stop both bytes are put back after X4's call; a change of the steering bytes is counted. Installed, checked
 * and restored with the bar.
 * The hand-over at the stop: AutopilotStop asks whether the Agent flew only after it cleared the autopilot
 * word, so the autopilot's model stayed on the Agent. The stop hands over for every player alike; on a
 * highway X4's answer stays.
 * Status: hold=installed/own/kept/steer, handover=on/done, input=a.m.n.d.x.f.g (this client's bytes). */
/* call 0xd9c250 (the flight control's release) in the HUD's autopilot on */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_HOLD_RELEASE 0xd9ca77u
#endif
/* call 0xd8dd50; movzx edx,al; mov rcx,rbx; call 0xd9c590 (the take), to 0xd9cc11 */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_HOLD_STOP 0xd9cc01u
#define PVEHK_HOLD_RELEASE_FN 0xd9c250u
#define PVEHK_HOLD_TAKE_FN 0xd9c590u
#define PVEHK_HOLD_AUTHORITY_FN 0xd8dd50u
#define PVEHK_HOLD_TAKE_CALL 0xbu /* X4's call of the take, from the stop's site */
#define PVEHK_HOLD_STOP_PAST 0x10u /* the instruction after it */
#define PVEHK_HOLD_RELEASE_STUB 0xcc0u /* on the slots' near page */
#define PVEHK_HOLD_TAKE_STUB 0xce0u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static const unsigned short pvehk_hold_steer_at[5] = {0x9053, 0x9056, 0x9057, 0x9058, 0x9059};
static const unsigned char pvehk_hold_stop_middle[6] = {0x0f, 0xb6, 0xd0,
                                                        0x48, 0x8b, 0xcb}; /* movzx edx,al; mov rcx,rbx */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static int pvehk_hold_installed;
static unsigned char pvehk_hold_release_patched[5], pvehk_hold_stop_original[7], pvehk_hold_stop_patched[7];
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: callbacks.rs (the shell defines it) */
static uint64_t (*pvehk_hold_release_fn)(void *);
static uint64_t (*pvehk_hold_take_fn)(void *, unsigned char);
static unsigned char (*pvehk_hold_authority_fn)(void *);
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static volatile LONG64 pvehk_hold_own, pvehk_hold_kept, pvehk_hold_steer;
static int pvehk_handover_on;
static volatile LONG64 pvehk_handovers;
static const unsigned char *pvehk_handover_highway_test; /* tests: in place of the highway byte */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (autopilot_bar) */
/* X4's call; another player's leaves this client's flight input switch as it found it. */
static uint64_t pvehk_hold_call(void *controller, unsigned char flight, int take) {
    volatile unsigned char *const input = pnat_input;
    const int other = pvehk_hold_installed && input && !pvehk_bar_own();
    unsigned char keep62 = 0, keep64 = 0, steer[5] = {0};
    if (other) {
        keep62 = input[0x9062];
        keep64 = input[0x9064];
        for (unsigned i = 0; i < 5; i++) {
            steer[i] = input[pvehk_hold_steer_at[i]];
        }
    }
    const uint64_t out = take ? pvehk_hold_take_fn(controller, flight) : pvehk_hold_release_fn(controller);
    if (!other) {
        InterlockedIncrement64(&pvehk_hold_own);
        return out;
    }
    input[0x9062] = keep62;
    input[0x9064] = keep64;
    InterlockedIncrement64(&pvehk_hold_kept);
    for (unsigned i = 0; i < 5; i++) {
        if (input[pvehk_hold_steer_at[i]] != steer[i]) {
            InterlockedIncrement64(&pvehk_hold_steer);
            break;
        }
    }
    return out;
}
static uint64_t pvehk_hold_release(void *controller) {
    return pvehk_hold_call(controller, 0, 0);
}
static uint64_t pvehk_hold_take(void *controller, unsigned char flight) {
    return pvehk_hold_call(controller, flight, 1);
}
/* At 0xd9cc01 (rcx = rbx = the PlayerController): X4's authority test, then its take with that answer. */
static uint64_t pvehk_hold_stop(void *controller) {
    unsigned char flown = pvehk_hold_authority_fn(controller);
    if (!flown && pvehk_handover_on &&
        !(pvehk_handover_highway_test ? *pvehk_handover_highway_test : *PNAT_U8(PNAT_HIGHWAY))) {
        flown = 1;
        InterlockedIncrement64(&pvehk_handovers);
    }
    return pvehk_hold_take(controller, flown);
}
/* gate.autopilot_handover(1): before the first tick, the stop's site ours by then or at the seats' start. */
static int pvehk_handover_arm(void) {
    if (!stats.active || stats.issued) {
        return 0;
    }
    pvehk_handover_on = 1;
    return 1;
}
#endif
/* The stop's site by CAS: call stub; jmp short past the take (the stub's jump written first). 1 done. */
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (bar_sites.rs) */
static uint32_t pvehk_hold_target(unsigned site) {
    int32_t rel;
    memcpy(&rel, X4B(pnat_base, site) + 1, 4);
    return X4REL(site + 5u, rel);
}
static int pvehk_hold_stop_install(void) {
    unsigned char *const at = X4B(pnat_base, PVEHK_HOLD_STOP);
    if (at[0] != 0xe8 || pvehk_hold_target(PVEHK_HOLD_STOP) != PVEHK_HOLD_AUTHORITY_FN ||
        memcmp(at + 5, pvehk_hold_stop_middle, 6) || at[PVEHK_HOLD_TAKE_CALL] != 0xe8 ||
        pvehk_hold_target(PVEHK_HOLD_STOP + PVEHK_HOLD_TAKE_CALL) != PVEHK_HOLD_TAKE_FN) {
        return 0;
    }
    DWORD old, ignored;
    unsigned char *const stub = pslot_page + PVEHK_HOLD_TAKE_STUB;
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(stub, 0xcc, 0x20);
    pview_abs_jump(stub, (void *)pvehk_hold_stop);
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    memcpy(pvehk_hold_stop_original, at, 7);
    const int32_t rel = (int32_t)((intptr_t)stub - (intptr_t)(at + 5));
    pvehk_hold_stop_patched[0] = 0xe8;
    memcpy(pvehk_hold_stop_patched + 1, &rel, 4);
    pvehk_hold_stop_patched[5] = 0xeb;
    pvehk_hold_stop_patched[6] = (unsigned char)(PVEHK_HOLD_STOP_PAST - 7u); /* jmp short 0xd9cc11 */
    return pview_cas(PVEHK_HOLD_STOP, pvehk_hold_stop_original, pvehk_hold_stop_patched, 7);
}
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (autopilot_bar) */
/* Both sites ours, or neither. */
static void pvehk_hold_install(void) {
    if (pvehk_hold_installed || !pslot_page) {
        return;
    }
    pvehk_hold_release_fn = (uint64_t (*)(void *))(X4B(pnat_base, PVEHK_HOLD_RELEASE_FN));
    pvehk_hold_take_fn = (uint64_t (*)(void *, unsigned char))(X4B(pnat_base, PVEHK_HOLD_TAKE_FN));
    pvehk_hold_authority_fn = (unsigned char (*)(void *))(X4B(pnat_base, PVEHK_HOLD_AUTHORITY_FN));
    if (!pres_site_install(PVEHK_HOLD_RELEASE, PVEHK_HOLD_RELEASE_FN, PVEHK_HOLD_RELEASE_STUB,
                           (void *)pvehk_hold_release, pvehk_hold_release_patched)) {
        return;
    }
    if (!pvehk_hold_stop_install()) {
        (void)pres_site_uninstall(PVEHK_HOLD_RELEASE, PVEHK_HOLD_RELEASE_FN, pvehk_hold_release_patched);
        return;
    }
    pvehk_hold_installed = 1;
}
static int pvehk_hold_intact(void) {
    return !pvehk_hold_installed ||
           (!memcmp(X4B(pnat_base, PVEHK_HOLD_RELEASE), pvehk_hold_release_patched, 5) &&
            !memcmp(X4B(pnat_base, PVEHK_HOLD_STOP), pvehk_hold_stop_patched, 7));
}
static int pvehk_hold_restore(void) {
    if (!pvehk_hold_installed) {
        return 1;
    }
    pvehk_hold_installed = 0; /* the wrappers make X4's calls alone from here on */
    const int a = pres_site_uninstall(PVEHK_HOLD_RELEASE, PVEHK_HOLD_RELEASE_FN, pvehk_hold_release_patched);
    const int b = pview_cas(PVEHK_HOLD_STOP, pvehk_hold_stop_patched, pvehk_hold_stop_original, 7);
    if (!a || !b) {
        pvehk_hold_installed = 1; /* not ours any more: the check names it */
    }
    return a && b;
}
/* This client's flight input bytes, a.m.n.d.x.f.g = +0x9053 (aim by mouse), +0x9056 (mouse steering),
 * +0x9057, +0x9058 (direct mouse steering), +0x9059, +0x9062 (the flight input's switch), +0x9064; '-'
 * without the input object. */
static int pvehk_input_text(char *out, size_t capacity) {
    volatile unsigned char *const input = pnat_input;
    const int n = input ? snprintf(out, capacity, "%u.%u.%u.%u.%u.%u.%u", input[0x9053], input[0x9056],
                                   input[0x9057], input[0x9058], input[0x9059], input[0x9062], input[0x9064])
                        : snprintf(out, capacity, "-");
    return n > 0 && (size_t)n < capacity ? n : 0;
}
#endif
/* One site by CAS: call stub; jmp short past X4's call (the stub's jump written first). 1 done. */
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (bar_sites.rs) */
static int pvehk_bar_site_install(unsigned site, unsigned stub_offset, void *wrapper, int32_t *disp,
                                  unsigned char patched[8]) {
    const unsigned char *const at = X4B(pnat_base, site);
    if (!pslot_page || memcmp(at, pvehk_bar_original, 8) || at[8] != 0x48 || at[9] != 0x8b ||
        at[10] != 0x01 || at[PVEHK_BAR_CALL] != 0xff || at[PVEHK_BAR_CALL + 1] != 0x90) {
        return 0;
    }
    memcpy(disp, at + PVEHK_BAR_CALL + 2, 4);
    if (*disp < 0 || *disp > 0x2000 || (*disp & 7)) {
        return 0;
    }
    DWORD old, ignored;
    unsigned char *const stub = pslot_page + stub_offset;
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(stub, 0xcc, 0x20);
    pview_abs_jump(stub, wrapper);
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    const int32_t rel = (int32_t)((intptr_t)stub - (intptr_t)(at + 5));
    patched[0] = 0xe8;
    memcpy(patched + 1, &rel, 4);
    patched[5] = 0xeb;
    patched[6] = (unsigned char)(PVEHK_BAR_PAST - 7u);
    patched[7] = pvehk_bar_original[7]; /* jmp short past X4's call */
    return pview_cas(site, pvehk_bar_original, patched, 8);
}
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (autopilot_bar) */
static void pvehk_bar_install(void) {
    if (!pvehk_bar_pins_ok || pvehk_bar_installed || !pslot_page) {
        return;
    }
    if (!pvehk_bar_site_install(PVEHK_BAR_SHOW, PVEHK_BAR_SHOW_STUB, (void *)pvehk_bar_show,
                                &pvehk_bar_show_disp, pvehk_bar_show_patched)) {
        return;
    }
    if (!pvehk_bar_site_install(PVEHK_BAR_HIDE, PVEHK_BAR_HIDE_STUB, (void *)pvehk_bar_hide,
                                &pvehk_bar_hide_disp, pvehk_bar_hide_patched)) {
        (void)pview_cas(PVEHK_BAR_SHOW, pvehk_bar_show_patched, pvehk_bar_original, 8);
        return;
    }
    pvehk_bar_installed = 1;
    pvehk_hold_install(); /* the flight input's switch: this client's own player's only */
}
static int pvehk_bar_intact(void) {
    return (!pvehk_bar_installed || (!memcmp(X4B(pnat_base, PVEHK_BAR_SHOW), pvehk_bar_show_patched, 8) &&
                                     !memcmp(X4B(pnat_base, PVEHK_BAR_HIDE), pvehk_bar_hide_patched, 8))) &&
           pvehk_hold_intact();
}
/* 1 when nothing of the bar's (and the hold's) is in X4's code any more. */
static int pvehk_bar_restore(void) {
    const int held = pvehk_hold_restore();
    if (!pvehk_bar_installed) {
        return held;
    }
    pvehk_bar_installed = 0; /* the wrappers make X4's call from here on */
    const int a = pview_cas(PVEHK_BAR_SHOW, pvehk_bar_show_patched, pvehk_bar_original, 8);
    const int b = pview_cas(PVEHK_BAR_HIDE, pvehk_bar_hide_patched, pvehk_bar_original, 8);
    if (!a || !b) {
        pvehk_bar_installed = 1; /* not ours any more: the check names it */
    }
    return a && b && held;
}
#endif
