/* Pilot present, part: a sound's emitter for this client's own player, the voice stop that goes with it, and
 * player 1's enemy warning kept off clients 2..N. */

/* ---- The sound's source (native_gate_sound_source) ---- */

/* A sound whose emitter is slot k's player P_k, or something it holds, has no place: P_k has no published
 * view cache, so its voice is parked far away. The sound start's entry jumps to a stub: an emitter of this
 * client's own slot player becomes X4's player's, which stands where the listener is. Slot 1's player as the
 * emitter of a sound started outside every scope gets this slot player's (no place), so it is not heard as
 * this client's own. A voice line is left to the speech module. Client 1 never installs it. */
#define PRES_SOURCE 0x14e8ec0u /* the sound start (manager, out, sound id, emitter, ...) */
#define PRES_SOURCE_SIZE 0x622u
#define PRES_SOURCE_SHA "6287e9144c2ac433c5697ced8b2529761e784e2fa1974244441e707c304155aa"
#define PRES_SOURCE_HEAD 7u
/* on the slots' near page (free from 0xaa0 to 0xeff, 24 Nov), PSND_STUB_ROOM */
#define PRES_SOURCE_STUB 0xd00u
/* the return address of SpeakNextLine's sound start (call at 0x561799) */
#define PRES_SOURCE_SPEECH 0x56179eu
#define PRES_SOURCE_DEPTH 16u
static const unsigned char pres_source_head[PRES_SOURCE_HEAD] = {
        0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x10}; /* mov rax,rsp; mov [rax+0x10],rbx */
static int pres_source, pres_source_installed;
static unsigned char pres_source_patched[PRES_SOURCE_HEAD];
static volatile LONG64 pres_source_starts, pres_source_moved, pres_source_kept, pres_source_parked;
static int pres_stop_pins(void); /* the sound's stop, below: installed with the source */
static int pres_source_pins(void) {
    const int32_t rel = X4D(PRES_SOURCE, PRES_SOURCE_SPEECH);
    return hash_ok(X4P(PRES_SOURCE), PRES_SOURCE_SIZE, PRES_SOURCE_SHA) &&
           !memcmp(X4P(PRES_SOURCE), pres_source_head, PRES_SOURCE_HEAD) &&
           X4P(PRES_SOURCE_SPEECH - 5u)[0] == 0xe8 && !memcmp(X4P(PRES_SOURCE_SPEECH) - 4u, &rel, 4) &&
           pres_stop_pins();
}
/* The slot whose player this object is or lies below (+0x70 parents): 2..N, 1 for X4's own player, 0 none. */
static unsigned pres_source_slot(const unsigned char *object) {
    for (unsigned depth = 0; object && depth < PRES_SOURCE_DEPTH; depth++) {
        for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
            if (pslots[k].player && pslots[k].player == object) {
                return k;
            }
        }
        if (pslot_p1 && object == pslot_p1) {
            return 1;
        }
        if (!read_local(object + 0x70, &object, 8)) {
            return 0;
        }
    }
    return 0;
}
/* The emitter a sound starts with (`from` its call's return address): X4's own player's for one of this
 * client's own slot player; this slot player's (no place) for slot 1's player outside every scope but a
 * voice line; else as it came. */
static uintptr_t pres_source_rule(uintptr_t emitter, uintptr_t from) {
    InterlockedIncrement64(&pres_source_starts);
    if (!pres_source_installed || !pres_slot || !pslot_p1 || emitter <= 0x30u) {
        return emitter;
    }
    const unsigned k = pres_source_slot((const unsigned char *)(emitter - 0x30u));
    if (!k) {
        return emitter;
    }
    if (k == 1) {
        unsigned char *const own = pslots[pres_slot].player;
        if (!own || !pres_active || !pslots[pres_slot].seated || pstk_scope_slot || pres_open ||
            from == (uintptr_t)(X4B(pnat_base, PRES_SOURCE_SPEECH))) {
            return emitter;
        }
        InterlockedIncrement64(&pres_source_parked);
        return (uintptr_t)(own + 0x30);
    }
    if (k != pres_slot) {
        InterlockedIncrement64(&pres_source_kept);
        return emitter;
    }
    InterlockedIncrement64(&pres_source_moved);
    return (uintptr_t)(pslot_p1 + 0x30);
}
/* Arguments: mov rcx,r9 (the emitter); mov rdx,[rsp+0xc8] (the return address: 0x40 pushes + 0x88 frame) */
static const unsigned char pres_source_load[11] = {0x4c, 0x89, 0xc9, 0x48, 0x8b, 0x94, 0x24, 0xc8, 0, 0, 0};

/* ---- The voice stop, for a source the rule changed ---- */

/* X4 stops a voice only with the emitter it started with, and the callers hand their own: a voice the rule
 * moved would never stop. The stop's entry goes through ours (its first instruction on a trampoline): a stop
 * whose emitter is the one the rule replaced gets the voice's own emitter. Every other stop as it came. */
#define PRES_END 0x14ef7b0u /* the voice's stop (voice, emitter, flag, flag) */
#define PRES_END_SIZE 0x176u
#define PRES_END_SHA "37f28726ffb93d2a12ecb51e3a5220fefba301fbdc8b11e8e688010c8b7f9d40"
#define PRES_END_HEAD 5u
#define PRES_END_JUMP 0x00u /* on this module's own near page: jmp [rip] to pres_stop_own */
#define PRES_END_TRAMPOLINE 0x20u /* mov [rsp+8],rbx; then on at +5 */
static const unsigned char pres_stop_head[PRES_END_HEAD] = {0x48, 0x89, 0x5c, 0x24, 0x08};
typedef void (*pres_stop_fn)(void *voice, uintptr_t emitter, uintptr_t flag, uintptr_t now);
static unsigned char *pres_stop_page;
static int pres_stop_installed;
static unsigned char pres_stop_patched[PRES_END_HEAD];
static volatile LONG64 pres_stop_calls, pres_stop_moved, pres_stop_parked;
static pres_stop_fn pres_stop_test; /* tests: X4's stop */
static int pres_stop_pins(void) {
    return hash_ok(X4P(PRES_END), PRES_END_SIZE, PRES_END_SHA) &&
           !memcmp(X4P(PRES_END), pres_stop_head, PRES_END_HEAD) && !(PRES_END & 15u) &&
           !memcmp(X4P(PRES_END) + 0x7d, "\x48\x8b\x83\x80\x00\x00\x00", 7) &&
           !memcmp(X4P(PRES_END) + 0x8b, "\x48\x3b\xf0", 3); /* mov rax,[rbx+0x80]; cmp rsi,rax */
}
/* The emitter a stop goes on with: the voice's own when the rule gave the voice that one in place of this. */
static uintptr_t pres_stop_rule(const unsigned char *voice, uintptr_t emitter) {
    InterlockedIncrement64(&pres_stop_calls);
    if (!pres_stop_installed || !pres_slot || !pslot_p1 || !voice || emitter <= 0x30u) {
        return emitter;
    }
    uintptr_t own = 0;
    if (!read_local(voice + 0x80, &own, 8) || !own || own == emitter) {
        return emitter;
    }
    unsigned char *const player = pslots[pres_slot].player;
    if (own == (uintptr_t)(pslot_p1 + 0x30) &&
        pres_source_slot((const unsigned char *)(emitter - 0x30u)) == pres_slot) {
        InterlockedIncrement64(&pres_stop_moved);
        return own;
    }
    if (player && own == (uintptr_t)(player + 0x30) &&
        pres_source_slot((const unsigned char *)(emitter - 0x30u)) == 1) {
        InterlockedIncrement64(&pres_stop_parked);
        return own;
    }
    return emitter;
}
static __attribute__((noinline)) void pres_stop_own(void *voice, uintptr_t emitter, uintptr_t flag,
                                                    uintptr_t now) {
    emitter = pres_stop_rule((const unsigned char *)voice, emitter);
    (pres_stop_test ? pres_stop_test : (pres_stop_fn)(void *)(pres_stop_page + PRES_END_TRAMPOLINE))(
            voice, emitter, flag, now);
}
static int pres_stop_install(void) {
    DWORD old, ignored;
    if (pres_stop_installed) {
        return 1;
    }
    if (memcmp(X4B(pnat_base, PRES_END), pres_stop_head, PRES_END_HEAD)) {
        return 0;
    }
    if (!pres_stop_page && !(pres_stop_page = pslot_alloc_page())) {
        return 0;
    }
    if (!VirtualProtect(pres_stop_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(pres_stop_page, 0xcc, 0x40);
    pview_abs_jump(pres_stop_page + PRES_END_JUMP, (void *)pres_stop_own);
    memcpy(pres_stop_page + PRES_END_TRAMPOLINE, pres_stop_head, PRES_END_HEAD);
    pview_abs_jump(pres_stop_page + PRES_END_TRAMPOLINE + PRES_END_HEAD,
                   X4B(pnat_base, PRES_END) + PRES_END_HEAD);
    if (!VirtualProtect(pres_stop_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pres_stop_page, PVIEW_PAGE);
    const int32_t rel =
            (int32_t)((intptr_t)(pres_stop_page + PRES_END_JUMP) - (intptr_t)(X4B(pnat_base, PRES_END) + 5));
    pres_stop_patched[0] = 0xe9;
    memcpy(pres_stop_patched + 1, &rel, 4);
    pres_stop_installed = 1; /* before the entry: a stop through it from here on is ours */
    if (!pview_cas(PRES_END, pres_stop_head, pres_stop_patched, PRES_END_HEAD)) {
        pres_stop_installed = 0;
        return 0;
    }
    return 1;
}
static void pres_stop_uninstall(void) {
    if (!pres_stop_installed) {
        return;
    }
    if (pview_cas(PRES_END, pres_stop_patched, pres_stop_head, PRES_END_HEAD)) {
        pres_stop_installed = 0; /* else not ours: the check names it */
    }
}

/* ---- Player 1's enemy warning on clients 2..N ---- */

/* X4 plays its "enemy nearby" alert for its own player, slot 1 on every client. On client k that one call
 * goes to a stub that counts it and returns; everything around it runs as on client 1, the cooldown
 * included. A pin mismatch leaves the call as X4 has it (warn=-1). */
#define PRES_WARN_CALL 0x707b68u /* in 0x7075d0: call 0x14e8ec0, the enemy warning's sound start */
#define PRES_WARN_RET 0x707b6du
#define PRES_WARN_GETTER_CALL 0x7076d0u /* in 0x7075d0: call 0x707da0, the "enemywarning_nearby" sound */
#define PRES_WARN_GETTER 0x707da0u
#define PRES_WARN_STUB_BYTES 9u /* lock inc qword [rip+d]; ret */
static int pres_warn_installed, pres_warn_refused;
static unsigned char *pres_warn_page;
static volatile LONG64 *pres_warn_count; /* on a near data page: the stub counts the starts it took */
static unsigned char pres_warn_original[5], pres_warn_patched[5];
static int pres_warn_pins(void) {
    const unsigned char *call = X4P(PRES_WARN_CALL), *get = X4P(PRES_WARN_GETTER_CALL);
    const int32_t rel = X4D(PRES_SOURCE, PRES_WARN_RET),
                  grel = X4D(PRES_WARN_GETTER, PRES_WARN_GETTER_CALL + 5u);
    return call[0] == 0xe8 && !memcmp(call + 1, &rel, 4) && get[0] == 0xe8 && !memcmp(get + 1, &grel, 4) &&
           (PRES_WARN_CALL & ~15u) ==
                   ((PRES_WARN_CALL + 4u) & ~15u); /* one 16-byte block: one compare-and-swap */
}
/* The stub at `at`: lock inc qword [counter]; ret (a leaf: no frame, no call, no unwind entry needed). */
static int pres_warn_stub(unsigned char *at, volatile LONG64 *counter) {
    const intptr_t d = (intptr_t)counter - (intptr_t)(at + 8);
    if (d < INT32_MIN || d > INT32_MAX) {
        return 0;
    }
    const int32_t rel = (int32_t)d;
    at[0] = 0xf0;
    at[1] = 0x48;
    at[2] = 0xff;
    at[3] = 0x05;
    memcpy(at + 4, &rel, 4);
    at[8] = 0xc3;
    return 1;
}
static uint64_t pres_warn_dropped(void) {
    return pres_warn_count ? (uint64_t)*pres_warn_count : 0;
}
static int pres_warn_install(void) {
    DWORD old, ignored;
    if (pres_warn_installed) {
        return 1;
    }
    if (!pres_warn_pins()) {
        pres_warn_refused = 1;
        return 0;
    }
    if (!pres_warn_page && !(pres_warn_page = pslot_alloc_page())) {
        return 0;
    }
    if (!pres_warn_count) {
        unsigned char *data = pslot_alloc_page();
        if (!data) {
            return 0;
        }
        pres_warn_count = (volatile LONG64 *)(void *)data;
        *pres_warn_count = 0;
    }
    if (!VirtualProtect(pres_warn_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(pres_warn_page, 0xcc, 0x40);
    if (!pres_warn_stub(pres_warn_page, pres_warn_count)) {
        return 0;
    }
    if (!VirtualProtect(pres_warn_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pres_warn_page, PVIEW_PAGE);
    unsigned char *site = X4B(pnat_base, PRES_WARN_CALL);
    const intptr_t d = (intptr_t)pres_warn_page - (intptr_t)(site + 5);
    if (d < INT32_MIN || d > INT32_MAX) {
        return 0;
    }
    const int32_t rel = (int32_t)d;
    memcpy(pres_warn_original, site, 5);
    pres_warn_patched[0] = 0xe8;
    memcpy(pres_warn_patched + 1, &rel, 4);
    if (!pview_cas(PRES_WARN_CALL, pres_warn_original, pres_warn_patched, 5)) {
        return 0;
    }
    pres_warn_installed = 1;
    return 1;
}
static void pres_warn_uninstall(void) {
    if (pres_warn_installed && pview_cas(PRES_WARN_CALL, pres_warn_patched, pres_warn_original, 5)) {
        pres_warn_installed = 0; /* else not ours: the check names it */
    }
}

/* ---- Install and check ---- */

static int pres_source_install(void) {
    if (pres_source_installed) {
        return 1;
    }
    if (!pres_stop_install()) {
        return 0; /* the stop first: a voice the rule moves can always be stopped */
    }
    if (!psnd_site_install(PRES_SOURCE, pres_source_head, PRES_SOURCE_HEAD, PRES_SOURCE_STUB,
                           pres_source_load, sizeof(pres_source_load), (const void *)pres_source_rule,
                           PSND_OUT_R9, 1, pres_source_head, PRES_SOURCE_HEAD, PRES_SOURCE + PRES_SOURCE_HEAD,
                           pres_source_patched)) {
        pres_stop_uninstall();
        return 0;
    }
    pres_source_installed = 1;
    /* player 1's enemy warning: not on this client (warn= in the status; a refusal leaves it as X4's) */
    pres_warn_install();
    return 1;
}
static void pres_source_uninstall(void) {
    pres_warn_uninstall();
    if (pres_source_installed) {
        pres_source_installed = 0; /* the rule answers X4's emitter from here on */
        if (!pview_cas(PRES_SOURCE, pres_source_patched, pres_source_head, PRES_SOURCE_HEAD)) {
            pres_source_installed = 1; /* not ours: the check names it */
        }
    }
    /* the voices moved before still meet their stops: the stop's rule reads only the voice and the slots */
    pres_stop_uninstall();
}
static int pres_source_intact(void) {
    return (!pres_source_installed ||
            !memcmp(X4B(pnat_base, PRES_SOURCE), pres_source_patched, PRES_SOURCE_HEAD)) &&
           (!pres_stop_installed || !memcmp(X4B(pnat_base, PRES_END), pres_stop_patched, PRES_END_HEAD)) &&
           (!pres_warn_installed || !memcmp(X4B(pnat_base, PRES_WARN_CALL), pres_warn_patched, 5));
}
