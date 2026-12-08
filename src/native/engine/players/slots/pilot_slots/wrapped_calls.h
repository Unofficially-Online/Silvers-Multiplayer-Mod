/* Pilot slots, part: X4's calls through C_k's vtable copy: entries run in slot k's scope, answers from slot
 * k's last values outside it, a call that comes from another slot's scope, and the authority test. */

/* ---- Refusals ---- */

/* The first refused entry of a session into a slot's scope, for the stop's row (slot_refusal=): tick, slot,
 * the scope that was open, frame thread or not, the thread, the why and the first callers in the image. */
static struct {
    uint64_t tick;
    unsigned slot, scope, frame;
    unsigned long thread;
    const char *why;
    unsigned frames;
    uint32_t rva[6];
} pslot_refusal;
static volatile LONG64 pslot_refusals, pslot_switches, pslot_switch_back_fails;
static USHORT (*pslot_capture_test)(ULONG, ULONG, void **, PULONG); /* tests: the stack walk */
static void pslot_note_refusal(unsigned k, const char *why) {
    InterlockedIncrement64(&pslot_refusals);
    if (pslot_refusal.why) {
        return;
    }
    void *frames[16];
    USHORT got = 0;
    __try {
        got = pslot_capture_test ? pslot_capture_test(1, 16, frames, NULL)
                                 : unwind_capture(1, 16, frames, NULL);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        got = 0;
    }
    pslot_refusal.tick = stats.issued;
    pslot_refusal.slot = k;
    pslot_refusal.scope = pstk_scope_slot;
    pslot_refusal.frame = (unsigned)pslot_frame_thread();
    pslot_refusal.thread = GetCurrentThreadId();
    pslot_refusal.frames = 0;
    for (USHORT i = 0; i < got && pslot_refusal.frames < 6; i++) {
        const uintptr_t at = (uintptr_t)frames[i], base = (uintptr_t)image;
        if (base && at > base && X4RB(base, at) < 0x8000000u) {
            pslot_refusal.rva[pslot_refusal.frames++] = (uint32_t)(X4RB(base, at));
        }
    }
    pslot_refusal.why = why;
}
static int pslot_scope_begin(unsigned k, pslot_slot *s, const char *why) {
    if (pstk_scope_slot || !pslot_frame_thread()) {
        InterlockedIncrement64(&s->refused);
        pslot_note_refusal(k, why);
        pslot_async(why);
        return 0;
    }
    if (!pslot_enter(k)) {
        pslot_note_refusal(k, why);
        pslot_async(why);
        return 0;
    }
    return 1;
}

/* ---- A call from another slot's scope ---- */

/* X4 calls into slot k's controller from inside slot j's scope (a highway controller over a slot ship hands
 * its calls on). On the frame thread slot j's scope is left, slot k's entered, the call made, and slot j's
 * entered again (slot_switches=). Off the frame thread, or where a scope cannot change, the call is refused
 * as before. */
static int pslot_switch_on = 1; /* 0: such calls refused (tests) */
static int (*pslot_switch_enter)(unsigned) = pslot_enter; /* tests */
static int (*pslot_switch_leave)(unsigned) = pslot_leave;
static int pslot_call_begin(unsigned k, pslot_slot *s, const char *why, unsigned *outer) {
    *outer = 0;
    const unsigned j = pstk_scope_slot;
    if (!pslot_frame_thread() || (j && (!pslot_switch_on || j < 2 || j > PILOT_SLOTS || j == k))) {
        InterlockedIncrement64(&s->refused);
        pslot_note_refusal(k, why);
        pslot_async(why);
        return 0;
    }
    if (j) {
        if (!pslot_switch_leave(j)) {
            InterlockedIncrement64(&s->refused);
            pslot_note_refusal(k, why);
            pslot_async(why);
            return 0;
        }
        *outer = j;
        InterlockedIncrement64(&pslot_switches);
    }
    if (!pslot_switch_enter(k)) {
        InterlockedIncrement64(&s->refused);
        if (*outer && !pslot_switch_enter(*outer)) {
            InterlockedIncrement64(&pslot_switch_back_fails);
        }
        *outer = 0;
        pslot_note_refusal(k, why); /* the row names the scope the call came from */
        pslot_async(why);
        return 0;
    }
    return 1;
}
static void pslot_call_end(unsigned k, unsigned outer, const char *why) {
    if (!pslot_switch_leave(k)) {
        pslot_async(why);
    }
    if (outer && !pslot_switch_enter(outer)) {
        InterlockedIncrement64(&pslot_switch_back_fails);
        pslot_async("switch_back");
    }
}
/* The stop row's part (pilot_why_text): switches and the first refusal. */
static int pslot_refusal_text(char *out, size_t capacity) {
    int n = snprintf(out, capacity, " slot_switches=%lld/%lld slot_refusals=%lld slot_highway=%llu/%u/%lld",
                     (long long)pslot_switches, (long long)pslot_switch_back_fails, (long long)pslot_refusals,
                     (unsigned long long)pilot_highway_first, pilot_highway_slot,
                     (long long)pilot_highway_ticks);
    if (n < 0 || (size_t)n >= capacity || !pslot_refusal.why) {
        return n < 0 ? 0 : n;
    }
    int more = snprintf(out + n, capacity - (size_t)n, " slot_refusal=%llu/%u/%u/%u/%lx/%s/",
                        (unsigned long long)pslot_refusal.tick, pslot_refusal.slot, pslot_refusal.scope,
                        pslot_refusal.frame, pslot_refusal.thread, pslot_refusal.why);
    if (more < 0) {
        return 0;
    }
    n += more;
    for (unsigned i = 0; i < pslot_refusal.frames && (size_t)n < capacity; i++) {
        more = snprintf(out + n, capacity - (size_t)n, "%s%x", i ? "," : "", pslot_refusal.rva[i]);
        if (more < 0) {
            return 0;
        }
        n += more;
    }
    if (!pslot_refusal.frames && (size_t)n < capacity) {
        more = snprintf(out + n, capacity - (size_t)n, "-");
        if (more < 0) {
            return 0;
        }
        n += more;
    }
    return n;
}

/* ---- Answers outside the scope ---- */

/* Slots 49, 50, 14, 23: pure reads of slot state (assist, flight control, autopilot, highway, the smoothed
 * throttle), which scripts reach too. Outside the scope they answer slot k's last values. */
static void pslot_note_caller(unsigned slot, void *address) {
    if (pstk_scope_slot) {
        InterlockedIncrement64(&pslot_getter_in[slot]);
        return;
    }
    if (render_rng_in_slot) {
        InterlockedIncrement64(&pslot_getter_render[slot]);
        return;
    }
    InterlockedIncrement64(&pslot_getter_out[slot]);
    unsigned at = (unsigned)InterlockedIncrement(&pslot_caller_head) - 1u;
    at &= PSLOT_CALLER_RING - 1u;
    pslot_caller_ring[at].address = (uint64_t)(uintptr_t)address;
    pslot_caller_ring[at].slot = slot;
}
static int pslot_in_own_scope(unsigned k) {
    return pstk_scope_slot == k && pslot_frame_thread();
}
static unsigned char pslot_vf49(void *controller, unsigned char argument) {
    unsigned k = pslot_of(controller);
    pslot_note_caller(49, __builtin_return_address(0));
    if (!k || pslot_in_own_scope(k)) {
        return ((unsigned char (*)(void *, unsigned char))pslot_getter_orig[49])(controller, argument);
    }
    return pslots[k].assist[argument != 0];
}
static unsigned char pslot_vf50(void *controller) {
    unsigned k = pslot_of(controller);
    pslot_note_caller(50, __builtin_return_address(0));
    if (!k || pslot_in_own_scope(k)) {
        return ((unsigned char (*)(void *))pslot_getter_orig[50])(controller);
    }
    return pslots[k].agent_mode;
}
static float pslot_vf14(void *controller) {
    unsigned k = pslot_of(controller);
    pslot_note_caller(14, __builtin_return_address(0));
    if (!k || pslot_in_own_scope(k)) {
        return ((float (*)(void *))pslot_getter_orig[14])(controller);
    }
    return pslots[k].throttle;
}
static unsigned char pslot_vf23(void *controller) {
    unsigned k = pslot_of(controller);
    pslot_note_caller(23, __builtin_return_address(0));
    if (!k || pslot_in_own_scope(k)) {
        return ((unsigned char (*)(void *))pslot_getter_orig[23])(controller);
    }
    return pslots[k].no_highway;
}

/* ---- Entries run in the scope ---- */

static void pslot_vf33(void *controller, double now) {
    unsigned k = pslot_of(controller);
    if (!k && pslot_is_retired(controller)) {
        return;
    }
    if (!k) {
        pslot_async("upkeep_unknown");
        return;
    }
    pslot_slot *s = &pslots[k];
    InterlockedIncrement64(&s->upkeep);
    if (pstk_scope_slot == k && pslot_frame_thread()) {
        pslot_fn.upkeep(controller, now);
        return;
    }
    unsigned outer = 0;
    if (!pslot_call_begin(k, s, "upkeep_scope", &outer)) {
        return;
    }
    __try {
        pslot_fn.upkeep(controller, now);
    } __finally {
        pslot_call_end(k, outer, "upkeep_leave");
    }
}
static void pslot_vf34(void *controller, void *a, void *b) {
    unsigned k = pslot_of(controller);
    if (!k && pslot_is_retired(controller)) {
        return;
    }
    if (!k) {
        pslot_async("environment_unknown");
        return;
    }
    pslot_slot *s = &pslots[k];
    InterlockedIncrement64(&s->environment);
    if (pstk_scope_slot == k && pslot_frame_thread()) {
        pslot_fn.environment(controller, a, b);
        return;
    }
    unsigned outer = 0;
    if (!pslot_call_begin(k, s, "environment_scope", &outer)) {
        return;
    }
    __try {
        pslot_fn.environment(controller, a, b);
    } __finally {
        pslot_call_end(k, outer, "environment_leave");
    }
}
static void pslot_vf35(void *controller, void *a, void *b, void *c) {
    unsigned k = pslot_of(controller);
    if (!k && pslot_is_retired(controller)) {
        return;
    }
    if (!k) {
        pslot_async("owner_unknown");
        return;
    }
    pslot_slot *s = &pslots[k];
    InterlockedIncrement64(&s->owner);
    if (pstk_scope_slot == k && pslot_frame_thread()) {
        pslot_fn.owner(controller, a, b, c);
        return;
    }
    unsigned outer = 0;
    if (!pslot_call_begin(k, s, "owner_scope", &outer)) {
        return;
    }
    __try {
        pslot_fn.owner(controller, a, b, c);
    } __finally {
        pslot_call_end(k, outer, "owner_leave");
    }
}
static void pslot_vf36(void *controller, void *a, void *b, char c) {
    unsigned k = pslot_of(controller);
    if (!k && pslot_is_retired(controller)) {
        return;
    }
    if (!k) {
        pslot_async("change_unknown");
        return;
    }
    pslot_slot *s = &pslots[k];
    InterlockedIncrement64(&s->environment);
    if (pstk_scope_slot == k && pslot_frame_thread()) {
        pslot_fn.change(controller, a, b, c);
        return;
    }
    unsigned outer = 0;
    if (!pslot_call_begin(k, s, "change_scope", &outer)) {
        return;
    }
    __try {
        pslot_fn.change(controller, a, b, c);
    } __finally {
        pslot_call_end(k, outer, "change_leave");
    }
}

/* ---- The docking's questions ---- */

/* Slots 51, 52, 53: what X4's docking asks of the ship's controller (the dock's state changed, how the ship
 * docks, the reference object). They read the player's flight bank, so for C_k they run in slot k's scope. A
 * scope that cannot open leaves X4's call as it is, counted (status dockq=scoped/plain). */
static volatile LONG64 pslot_dockq_scoped, pslot_dockq_plain;
static unsigned pslot_dockq_begin(void *controller) {
    const unsigned k = pslot_of(controller);
    if (!k || pslot_in_own_scope(k)) {
        return 0;
    }
    if (!pslot_enter(k)) {
        InterlockedIncrement64(&pslot_dockq_plain);
        return 0;
    }
    InterlockedIncrement64(&pslot_dockq_scoped);
    return k;
}
static void pslot_vf51(void *controller, int state) {
    const unsigned k = pslot_dockq_begin(controller);
    ((void (*)(void *, int))pslot_getter_orig[51])(controller, state);
    if (k && !pslot_leave(k)) {
        pslot_async("dock_state_leave");
    }
}
static int pslot_vf52(void *controller) {
    const unsigned k = pslot_dockq_begin(controller);
    const int mode = ((int (*)(void *))pslot_getter_orig[52])(controller);
    if (k && !pslot_leave(k)) {
        pslot_async("dock_mode_leave");
    }
    return mode;
}
static void *pslot_vf53(void *controller, void *out) {
    const unsigned k = pslot_dockq_begin(controller);
    void *answer = ((void *(*)(void *, void *))pslot_getter_orig[53])(controller, out);
    if (k && !pslot_leave(k)) {
        pslot_async("dock_reference_leave");
    }
    return answer;
}

/* ---- A contact of the ship ---- */

/* Slot 22: a contact of the controller's ship. PlayerController's answer is X4's own player's (a hard contact
 * ends that player's travel), so for C_k it runs in slot k's scope, as 51..53 do (status contact=). */
static volatile LONG64 pslot_contact_scoped, pslot_contact_plain;
static void pslot_vf22(void *controller, void *contact, void *out) {
    const unsigned k = pslot_of(controller);
    unsigned entered = 0;
    if (k && !pslot_in_own_scope(k)) {
        entered = pslot_enter(k) ? k : 0;
        InterlockedIncrement64(entered ? &pslot_contact_scoped : &pslot_contact_plain);
    }
    __try {
        ((void (*)(void *, void *, void *))pslot_getter_orig[22])(controller, contact, out);
    } __finally {
        if (entered && !pslot_leave(entered)) {
            pslot_async("contact_leave");
        }
    }
}

/* ---- The authority test ---- */

/* d8dd50 (pnat's authority patch): C_k outside its own scope answers from its
 * snapshot; the canonical controller from its own while a slot scope is open. */
static int pslot_authority(void *controller, unsigned char *answer) {
    unsigned k = pslot_of(controller);
    unsigned char *ship = NULL, flag = 0, global;
    if (!pslot_armed || !controller) {
        return 0;
    }
    if (!k && pslot_is_retired(controller)) {
        *answer = 1;
        return 1;
    }
    if (k) {
        if (pstk_scope_slot == k && pslot_frame_thread()) {
            return 0;
        }
        global = pslots[k].authority;
    } else if (controller == pnat_controller && pstk_scope_slot) {
        global = pslot_g1;
    } else {
        return 0;
    }
    if (global) {
        *answer = 1;
        return 1;
    }
    *answer = !read_local((unsigned char *)controller + 0x28, &ship, 8) || !ship ||
              !read_local(ship + 0xd1, &flag, 1) || !flag;
    return 1;
}
