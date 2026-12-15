/* Pilot death, part: a slot's ship computer's signals for the scripts nobody owns
 * (native_gate_computer_forward), and the gate tick's check of the player sound sites. */

/* ---- A slot's ship computer ---- */

/* X4's ship computer speaks through a script nobody owns, listening on player 1's computer. Slot k's
 * autopilot start and stop, its hazard and atmosphere checks signal P_k's computer, where nothing listens.
 * Those four posts are answered before X4's post: inside slot k's scope the event goes to player 1's
 * computer's listeners nobody owns, so the cue's frame is slot k's and its line is voiced on client k only.
 * Every client alike.
 * Status: computer=on/installed/seen/forwarded/unscoped/hazard atmosphere click/clicks moved/kept. */
/* mov rdx,rsi; mov rcx,rdi before the hazard post's call at 0x711e5e */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_COMPUTER_HAZARD 0x711e58u
#define PVEHK_COMPUTER_HAZARD_RESUME 0x711e5eu
#define PVEHK_COMPUTER_HAZARD_NAME 0x2b4a9f0u /* "entering_hazardous_region" (its lea at 0x711ded) */
#define PVEHK_COMPUTER_ATMOSPHERE 0x711bd4u /* call 0x99a3f0: the atmosphere post */
#define PVEHK_COMPUTER_ATMOSPHERE_PIN 0x711b45u
#define PVEHK_COMPUTER_ATMOSPHERE_PIN_SIZE 0x94u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_COMPUTER_ATMOSPHERE_SHA "95f5ba39f7188e21d174782baa19b1451270fcd3f4d2238011cde5d9e6a96092"
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_COMPUTER_ATMOSPHERE_NAME 0x2b4aa10u /* "entering_atmosphere" (its lea at 0x711b63) */
#endif
/* on the slots' near page (PSND_STUB_ROOM) */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_COMPUTER_HAZARD_STUB 0xb00u
#define PVEHK_COMPUTER_ATMOSPHERE_STUB 0xbc0u /* ...and the 0x20 after it */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static const unsigned char pvehk_computer_hazard_movs[6] = {0x48, 0x8b, 0xd6,
                                                            0x48, 0x8b, 0xcf}; /* mov rdx,rsi; mov rcx,rdi */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static int pvehk_computer_player_pins_ok, pvehk_computer_hazard_installed,
        pvehk_computer_atmosphere_installed, pvehk_hazard_click_installed;
static unsigned char pvehk_computer_hazard_patched[6], pvehk_computer_atmosphere_patched[5],
        pvehk_hazard_click_patched[5];
#endif
/* The hazard warning's click: X4 plays it at the universe's player's sound interface, so player k's clicks
 * sounded at player 1's place. While a slot k's player's Move runs (hzc_moving) the emitter is that player's
 * own. */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_HAZARD_CLICK HZC_CLICK_CALL /* call 0x14e94f0 */
#define PVEHK_HAZARD_SOUND 0x14e94f0u
#define PVEHK_HAZARD_SOUND_SIZE 0x9au
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_HAZARD_SOUND_SHA "c6341a89f5403d65aaacf6aa1cf3f56a5f7b77c4328eef78a0b4f826722565bb"
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_HAZARD_CLICK_STUB 0xbe0u /* on the slots' near page, after the atmosphere's */
#define PVEHK_PLAYER_SOUND_INTERFACE 0x30u /* a player's sound interface (0x9f7de0's +0x30) */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: callbacks.rs (the shell defines it) */
typedef uintptr_t (*pvehk_sound_fn)(void *, void *, void *, void *, void *, void *, int, float, float, short,
                                    double, int, void *, void *);
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static volatile LONG64 pvehk_clicks_moved, pvehk_clicks_kept, pvehk_clicks_played, pvehk_clicks_dropped;
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: callbacks.rs (the shell defines it) */
static pvehk_sound_fn pvehk_sound_test; /* tests: in place of 0x14e94f0 */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (computer_forward) */
static uintptr_t pvehk_hazard_click(void *manager, void *sound, void *emitter, void *r9, void *a5, void *a6,
                                    int a7, float a8, float a9, short a10, double a11, int a12, void *a13,
                                    void *a14) {
    unsigned char *const moving = (unsigned char *)hzc_moving;
    unsigned slot = moving && moving == pslot_p1 ? 1u : 0u;
    int moved = 0;
    for (unsigned k = 2; moving && !moved && k <= PILOT_SLOTS; k++) {
        if (pslots[k].player == moving) {
            emitter = moving + PVEHK_PLAYER_SOUND_INTERFACE;
            slot = k;
            moved = 1;
        }
    }
    if (slot && stats.active && slot != stats.slot) {
        InterlockedIncrement64(&pvehk_clicks_dropped);
        return 0;
    }
    if (slot) {
        InterlockedIncrement64(&pvehk_clicks_played);
    }
    InterlockedIncrement64(moved ? &pvehk_clicks_moved : &pvehk_clicks_kept);
    return (pvehk_sound_test ? pvehk_sound_test
                             : (pvehk_sound_fn)(void *)(X4B(pnat_base, PVEHK_HAZARD_SOUND)))(
            manager, sound, emitter, r9, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14);
}
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_COMPUTER_ENGAGED 0x72c0a6u /* mov rdx,r14; mov rcx,rsi before the engaged post at 0x72c0ac */
#define PVEHK_COMPUTER_ENGAGED_RESUME 0x72c0acu
#define PVEHK_COMPUTER_ENGAGED_PIN 0x72bf40u
#define PVEHK_COMPUTER_ENGAGED_PIN_SIZE 0x171u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_COMPUTER_ENGAGED_SHA "b80da66133fb3a0946916ecba2d8541ba67b340aa2eb7f42c1fef77464652302"
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_COMPUTER_DISENGAGED 0x72bcabu /* call 0x99a3f0: the disengaged post */
#define PVEHK_COMPUTER_DISENGAGED_PIN 0x72bb20u
#define PVEHK_COMPUTER_DISENGAGED_PIN_SIZE 0x190u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_COMPUTER_DISENGAGED_SHA "fdfffadae05bce9a6e09eef0b206bb169860c7c96df7f2b50216d791807c6ec2"
#endif
/* on the slots' near page (PSND_STUB_ROOM) */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_COMPUTER_ENGAGED_STUB 0xdc0u
#define PVEHK_COMPUTER_DISENGAGED_STUB 0xe80u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static const unsigned char pvehk_computer_movs[6] = {0x49, 0x8b, 0xd6,
                                                     0x48, 0x8b, 0xce}; /* mov rdx,r14; mov rcx,rsi */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static int pvehk_computer_on, pvehk_computer_installed;
static unsigned char pvehk_computer_engaged_patched[6], pvehk_computer_disengaged_patched[5];
static volatile LONG64 pvehk_computer_seen, pvehk_computer_forwarded, pvehk_computer_unscoped;
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: callbacks.rs (the shell defines it) */
static void *(*pvehk_computer_fn)(void *player, void **out); /* tests: in place of 0x703ac0 */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (computer_pins.rs) */
static int pvehk_computer_pins(void) {
    return hash_ok(X4P(PVEHK_COMPUTER_ENGAGED_PIN), PVEHK_COMPUTER_ENGAGED_PIN_SIZE,
                   PVEHK_COMPUTER_ENGAGED_SHA) &&
           hash_ok(X4P(PVEHK_COMPUTER_DISENGAGED_PIN), PVEHK_COMPUTER_DISENGAGED_PIN_SIZE,
                   PVEHK_COMPUTER_DISENGAGED_SHA) &&
           hash_ok(X4P(SPL_SPEAKER), SPL_SPEAKER_SIZE,
                   SPL_SPEAKER_SHA); /* 0x703ac0, the player's computer among its children */
}
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (computer_forward) */
/* A player's ship computer (0x703ac0), NULL none. */
static unsigned char *pvehk_computer_of(unsigned char *player) {
    void *entity = NULL;
    if (!player || !pvehk_computer_on) {
        return NULL;
    }
    __try {
        (pvehk_computer_fn
                 ? pvehk_computer_fn
                 : (void *(*)(void *, void **))(void *)(X4B(pnat_base, SPL_SPEAKER)))(player, &entity);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        entity = NULL;
    }
    return entity;
}
/* The seated slot (2..N) whose player's computer this is; 0 none. */
static unsigned pvehk_computer_slot(const unsigned char *computer) {
    if (!computer) {
        return 0;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (pslots[k].seated && pslots[k].player && pvehk_computer_of(pslots[k].player) == computer) {
            return k;
        }
    }
    return 0;
}
/* The slot (1..N) whose player's computer has this runtime ID; 0 none or the rule off (mission_owners). */
static unsigned pvehk_computer_slot_by_id(uint64_t id) {
    if (!pvehk_computer_installed || !id) {
        return 0;
    }
    for (unsigned k = 1; k <= PILOT_SLOTS; k++) {
        unsigned char *const player = k == 1 ? pslot_p1 : pslots[k].player, *computer = NULL;
        uint64_t at = 0;
        if (!player || (k >= 2 && !pslots[k].seated) || !(computer = pvehk_computer_of(player))) {
            continue;
        }
        if (read_local(computer + 8, &at, 8) && at == id) {
            return k;
        }
    }
    return 0;
}
/* Before X4's post of a computer's signal: slot k's event to the cues nobody owns on player 1's computer. */
static void pvehk_computer_note(unsigned char *source, unsigned char *event, double now) {
    if (!pvehk_computer_installed || !pvehk_forward_on || !source || !event ||
        GetCurrentThreadId() != ui_thread) {
        return;
    }
    InterlockedIncrement64(&pvehk_computer_seen);
    const unsigned k = pvehk_computer_slot(source);
    unsigned char *const first = k ? pvehk_computer_of(pslot_p1) : NULL;
    if (!k || !first || first == source) {
        return;
    }
    const int entered = pstk_scope_slot == k ? 0 : pslot_enter(k);
    if (pstk_scope_slot != k) {
        InterlockedIncrement64(&pvehk_computer_unscoped);
        return;
    }
    InterlockedIncrement64(&pvehk_computer_forwarded);
    pvehk_forward_from(k, first, NULL, event, now);
    if (entered) {
        (void)pslot_leave(k);
    }
}
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: callbacks.rs (the shell defines it) */
static uintptr_t (*pvehk_computer_post_test)(void *source, void *event, double time,
                                             unsigned char immediate); /* tests: X4's post */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (computer_forward) */
static uintptr_t pvehk_computer_post(unsigned char *source, unsigned char *event, double time,
                                     unsigned char immediate) {
    pvehk_computer_note(source, event, time);
    if (pvehk_computer_post_test) {
        return pvehk_computer_post_test(source, event, time, immediate);
    }
    return ((uintptr_t (*)(void *, void *, double, unsigned char))(
            void *)(X4B(pnat_base, PVEHK_EVENT_POST_NOW)))(source, event, time, immediate);
}
#endif
/* The player update's two posts: each a call of the immediate post with its signal's name; the hazard check's
 * block as X4 shipped it (its hash reads this module's patch as X4's bytes). */
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (computer_pins.rs) */
static uint32_t pvehk_call_target(unsigned site) {
    int32_t rel;
    memcpy(&rel, X4P(site) + 1, 4);
    return X4REL(site + 5u, rel);
}
static uint32_t pvehk_lea_target(unsigned site) {
    int32_t rel;
    memcpy(&rel, X4P(site) + 3, 4);
    return X4REL(site + 7u, rel);
}
static int pvehk_computer_player_pins(void) {
    static const char hazard[] = "entering_hazardous_region", atmosphere[] = "entering_atmosphere";
    return hzc_block_ok() && X4P(PVEHK_COMPUTER_HAZARD_RESUME)[0] == 0xe8 &&
           pvehk_call_target(PVEHK_COMPUTER_HAZARD_RESUME) == PVEHK_EVENT_POST_NOW &&
           !memcmp(X4P(0x711dedu), "\x48\x8d\x05", 3) &&
           pvehk_lea_target(0x711dedu) == PVEHK_COMPUTER_HAZARD_NAME && X4P(PVEHK_HAZARD_CLICK)[0] == 0xe8 &&
           pvehk_call_target(PVEHK_HAZARD_CLICK) == PVEHK_HAZARD_SOUND &&
           hash_ok(X4P(PVEHK_HAZARD_SOUND), PVEHK_HAZARD_SOUND_SIZE, PVEHK_HAZARD_SOUND_SHA) &&
           !memcmp(X4P(PVEHK_COMPUTER_HAZARD_NAME), hazard, sizeof(hazard)) &&
           hash_ok(X4P(PVEHK_COMPUTER_ATMOSPHERE_PIN), PVEHK_COMPUTER_ATMOSPHERE_PIN_SIZE,
                   PVEHK_COMPUTER_ATMOSPHERE_SHA) &&
           X4P(PVEHK_COMPUTER_ATMOSPHERE)[0] == 0xe8 &&
           pvehk_call_target(PVEHK_COMPUTER_ATMOSPHERE) == PVEHK_EVENT_POST_NOW &&
           pvehk_lea_target(0x711b63u) == PVEHK_COMPUTER_ATMOSPHERE_NAME &&
           !memcmp(X4P(PVEHK_COMPUTER_ATMOSPHERE_NAME), atmosphere, sizeof(atmosphere));
}
#endif

/* ---- Arming, install, check, restore ---- */

#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (computer_sites) */
/* gate.computer_forward(1): before the first tick, with the forward armed; installed at this module's first
 * pass. */
static int pvehk_computer_arm(void) {
    if (pvehk_computer_on) {
        return 1;
    }
    if (!pvehk_forward_on || !stats.active || stats.issued || GetCurrentThreadId() != ui_thread ||
        !pvehk_computer_pins() || memcmp(X4P(PVEHK_COMPUTER_ENGAGED), pvehk_computer_movs, 6)) {
        return 0;
    }
    pvehk_computer_player_pins_ok = pvehk_computer_player_pins() &&
                                    !memcmp(X4P(PVEHK_COMPUTER_HAZARD), pvehk_computer_hazard_movs, 6);
    pvehk_bar_pins_ok = pvehk_bar_pins() && !memcmp(X4P(PVEHK_BAR_SHOW), pvehk_bar_original, 8) &&
                        !memcmp(X4P(PVEHK_BAR_HIDE), pvehk_bar_original, 8);
    pvehk_bar_shown = pvehk_bar_hidden = pvehk_bar_kept = 0;
    pvehk_computer_seen = pvehk_computer_forwarded = pvehk_computer_unscoped = 0;
    pvehk_computer_on = 1;
    return 1;
}
/* The player update's two sites (with the autopilot's, after them): each ours by CAS, or neither. */
static void pvehk_computer_player_install(void) {
    static const unsigned char load[] = {
            0x48, 0x89, 0xf9, 0x48, 0x89, 0xf2}; /* mov rcx,rdi; mov rdx,rsi (the time is in xmm2 already) */
    if (!pvehk_computer_player_pins_ok || pvehk_computer_hazard_installed ||
        pvehk_computer_atmosphere_installed || !pslot_page) {
        return;
    }
    if (!pres_site_install(PVEHK_COMPUTER_ATMOSPHERE, PVEHK_EVENT_POST_NOW, PVEHK_COMPUTER_ATMOSPHERE_STUB,
                           (void *)pvehk_computer_post, pvehk_computer_atmosphere_patched)) {
        return;
    }
    pvehk_computer_atmosphere_installed = 1;
    if (!psnd_site_install(PVEHK_COMPUTER_HAZARD, pvehk_computer_hazard_movs, 6, PVEHK_COMPUTER_HAZARD_STUB,
                           load, sizeof(load), (const void *)pvehk_computer_note, PSND_OUT_NONE, 0,
                           pvehk_computer_hazard_movs, 6, PVEHK_COMPUTER_HAZARD_RESUME,
                           pvehk_computer_hazard_patched)) {
        if (pres_site_uninstall(PVEHK_COMPUTER_ATMOSPHERE, PVEHK_EVENT_POST_NOW,
                                pvehk_computer_atmosphere_patched)) {
            pvehk_computer_atmosphere_installed = 0;
        }
        return;
    }
    memcpy(hzc_post_patched, pvehk_computer_hazard_patched, 6);
    hzc_post_ours = 1; /* the hazard check's hash reads it as X4's */
    pvehk_computer_hazard_installed = 1;
    {
        const int32_t rel = X4D(PVEHK_HAZARD_SOUND, PVEHK_HAZARD_CLICK + 5u);
        hzc_click_original[0] = 0xe8;
        memcpy(hzc_click_original + 1, &rel, 4);
    }
    if (pres_site_install(PVEHK_HAZARD_CLICK, PVEHK_HAZARD_SOUND, PVEHK_HAZARD_CLICK_STUB,
                          (void *)pvehk_hazard_click, pvehk_hazard_click_patched)) {
        memcpy(hzc_click_patched, pvehk_hazard_click_patched, 5);
        hzc_click_ours = 1;
        pvehk_hazard_click_installed = 1;
    }
}
static void pvehk_computer_install(void) {
    static const unsigned char load[] = {
            0x48, 0x89, 0xf1, 0x4c, 0x89, 0xf2}; /* mov rcx,rsi; mov rdx,r14 (the time is in xmm2 already) */
    if (pvehk_computer_installed || !pvehk_computer_on || !pslot_page) {
        return;
    }
    if (!pres_site_install(PVEHK_COMPUTER_DISENGAGED, PVEHK_EVENT_POST_NOW, PVEHK_COMPUTER_DISENGAGED_STUB,
                           (void *)pvehk_computer_post, pvehk_computer_disengaged_patched)) {
        return;
    }
    if (!psnd_site_install(PVEHK_COMPUTER_ENGAGED, pvehk_computer_movs, 6, PVEHK_COMPUTER_ENGAGED_STUB, load,
                           sizeof(load), (const void *)pvehk_computer_note, PSND_OUT_NONE, 0,
                           pvehk_computer_movs, 6, PVEHK_COMPUTER_ENGAGED_RESUME,
                           pvehk_computer_engaged_patched)) {
        (void)pres_site_uninstall(PVEHK_COMPUTER_DISENGAGED, PVEHK_EVENT_POST_NOW,
                                  pvehk_computer_disengaged_patched);
        return;
    }
    pvehk_computer_installed = 1;
    pvehk_computer_player_install();
    pvehk_bar_install(); /* the autopilot's bar: this client's own player's only */
}
static int pvehk_computer_intact(void) {
    return !pvehk_computer_installed ||
           (!memcmp(X4B(pnat_base, PVEHK_COMPUTER_ENGAGED), pvehk_computer_engaged_patched, 6) &&
            !memcmp(X4B(pnat_base, PVEHK_COMPUTER_DISENGAGED), pvehk_computer_disengaged_patched, 5) &&
            (!pvehk_computer_hazard_installed ||
             !memcmp(X4B(pnat_base, PVEHK_COMPUTER_HAZARD), pvehk_computer_hazard_patched, 6)) &&
            (!pvehk_computer_atmosphere_installed ||
             !memcmp(X4B(pnat_base, PVEHK_COMPUTER_ATMOSPHERE), pvehk_computer_atmosphere_patched, 5)) &&
            (!pvehk_hazard_click_installed ||
             !memcmp(X4B(pnat_base, PVEHK_HAZARD_CLICK), pvehk_hazard_click_patched, 5)) &&
            pvehk_bar_intact());
}
static void pvehk_computer_restore(void) {
    if (!pvehk_computer_installed) {
        return;
    }
    pvehk_computer_installed = 0; /* the note does nothing from here on */
    const int a = pview_cas(PVEHK_COMPUTER_ENGAGED, pvehk_computer_engaged_patched, pvehk_computer_movs, 6);
    const int b = pres_site_uninstall(PVEHK_COMPUTER_DISENGAGED, PVEHK_EVENT_POST_NOW,
                                      pvehk_computer_disengaged_patched);
    int c = 1, d = 1;
    if (pvehk_computer_hazard_installed &&
        (c = pview_cas(PVEHK_COMPUTER_HAZARD, pvehk_computer_hazard_patched, pvehk_computer_hazard_movs,
                       6))) {
        pvehk_computer_hazard_installed = 0;
        hzc_post_ours = 0;
    }
    if (pvehk_computer_atmosphere_installed &&
        (d = pres_site_uninstall(PVEHK_COMPUTER_ATMOSPHERE, PVEHK_EVENT_POST_NOW,
                                 pvehk_computer_atmosphere_patched))) {
        pvehk_computer_atmosphere_installed = 0;
    }
    int e = 1;
    if (pvehk_hazard_click_installed &&
        (e = pres_site_uninstall(PVEHK_HAZARD_CLICK, PVEHK_HAZARD_SOUND, pvehk_hazard_click_patched))) {
        pvehk_hazard_click_installed = 0;
        hzc_click_ours = 0;
    }
    const int f = pvehk_bar_restore();
    if (!a || !b || !c || !d || !e || !f) {
        pvehk_computer_installed = 1; /* not ours any more: the check names it */
    }
}
/* The computer's fields of the PLAYER_SOUND row and of PILOT_DEATH_STATUS. */
static int pvehk_computer_status(char *out, size_t capacity) {
    const int n =
            snprintf(out, capacity, " computer=%d/%d/%lld/%lld/%lld/%d%d%d/%lld/%lld bar=%d/%lld/%lld/%lld",
                     pvehk_computer_on, pvehk_computer_installed, (long long)pvehk_computer_seen,
                     (long long)pvehk_computer_forwarded, (long long)pvehk_computer_unscoped,
                     pvehk_computer_hazard_installed, pvehk_computer_atmosphere_installed,
                     pvehk_hazard_click_installed, (long long)pvehk_clicks_moved,
                     (long long)pvehk_clicks_kept, pvehk_bar_installed, (long long)pvehk_bar_shown,
                     (long long)pvehk_bar_hidden, (long long)pvehk_bar_kept);
    if (n <= 0 || (size_t)n >= capacity) {
        return 0;
    }
    char input[40];
    if (!pvehk_input_text(input, sizeof(input))) {
        strcpy(input, "-");
    }
    const int m = snprintf(out + n, capacity - (size_t)n,
                           " hold=%d/%lld/%lld/%lld handover=%d/%lld input=%s click_owner=%lld/%lld",
                           pvehk_hold_installed, (long long)pvehk_hold_own, (long long)pvehk_hold_kept,
                           (long long)pvehk_hold_steer, pvehk_handover_on, (long long)pvehk_handovers, input,
                           (long long)pvehk_clicks_played, (long long)pvehk_clicks_dropped);
    return m > 0 && (size_t)m < capacity - (size_t)n ? n + m : 0;
}
#endif

/* ---- Player sound: the gate tick's check (stop 221) ---- */

/* The player sound sites: pilot_present's sound entry and source, the computer's sites, ship_open's slot. */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: state.rs sound_why */
static const char *psnd_why = "-";
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (computer_forward) */
static int psnd_installed(void) {
    return pres_sound_installed || pres_source_installed || pvehk_computer_installed || sopen_installed;
}
static int psnd_check(void) {
    const char *why = !pres_sound_intact()       ? "sound_entry_lost"
                      : !pres_source_intact()    ? "source_entry_lost"
                      : !pvehk_computer_intact() ? "computer_site_lost"
                      : !sopen_intact()          ? "open_slot_lost"
                                                 : NULL;
    if (!why) {
        return 1;
    }
    if (!strcmp(psnd_why, "-")) {
        psnd_why = why;
    }
    return 0;
}
#endif
