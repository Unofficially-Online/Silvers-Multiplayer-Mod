/* Player timer: every U::Player Move runs through one wrapper, and the fleet rebuild deadline starts alike.
 * X4 draws a player's first deadline unkeyed while loading, so each client checked it at another tick. At
 * the first admitted call per player it is set to that frame's time + 15 s. The wrapper also runs the slots'
 * parked Moves, their scopes and the hazard-check hooks.
 * Turn on: native_gate_player_timer = true (session default; Windows and Linux gates; stop 142).
 * Limits: 9 player objects (X4's own and one per slot). History: docs/native/history/player_timer.md */

/* Entry points (callers in core/gate.c unless named; the gate.* calls are in player_timer_lua.h).
 *   pt_arm()                 gate.player_timer: before the first admitted frame (UI thread); reruns are fine
 *   pt_check(), pt_owned()   every gate tick; a failure stops with PT_STOP_REASON
 *   pt_restore()             at the stop: the entry back by CAS; a foreign value stays
 *   pt_status(out, size)     gate.player_timer_status
 *   pt_move(self)            called by X4: U::Player vtable slot 674, every player's Move
 * Hooks set by others at their arming: players/on_foot/pilot_foot_body.h (pt_slot_enter, _leave, _parked,
 * _drive), players/on_foot/pilot_foot_agent.h (pt_slot_agent), determinism/scripts/hazard_check.h
 * (pt_hazard_before, _after). The Linux gate shares this file (linux/gate_player_timer.h). */

/* Switches.
 *   native_gate_player_timer   default on; stop reason PT_STOP_REASON */

/* ---- X4 code ---- */

/* PT_OWN_PLATFORM (linux/gate_player_timer.h): the table, the rebase, arm, check, restore and status are
 * shared; the slot, the offsets, the pins, the thread's game time and the hook are the platform's own. */
#ifndef PT_OWN_PLATFORM
#define PT_ENTRY 0x2b33eb8u /* U::Player vtable 0x2b329a8 slot 674 */
#define PT_MOVE 0x7113e0u /* U::Player::vfunc674 */
#define PT_HEAD 0x65u /* prologue through mov r15,rcx (0x711442) */
#define PT_HEAD_SHA "424a6962b251af56b9ae7a581ba4541a79ae6566c3dd66e70ca137c7fdb6da0b"
#define PT_CHECK 0x71335bu /* deadline test, record walk and re-arm, through 0x713414 */
#define PT_CHECK_SIZE 0xb9u
#define PT_CHECK_SHA "5d029c11031597bf677aac34c109f9a855f497fb42a129b5fcd710b27890da97"
#define PT_INIT 0x6fae62u /* constructor: the first deadline, through 0x6fae99 */
#define PT_INIT_SIZE 0x37u
#define PT_INIT_SHA "918a40513ded81b214601672393bfde048983e77cae1bd967e19d98ae5b89250"
#define PT_DUE 0x8a538u /* Player: fleet rebuild deadline (double, game time) */
#define PT_AUTOPILOT_DUE 0x8a540u
#endif

/* ---- Constants and state ---- */

#define PT_FIRST 15.0
#define PT_OBJECTS 9u /* X4's own player and one per slot */
#define PT_STOP_REASON 142u
typedef void (*pt_fn)(void *);
static int pt_installed, pt_restored;
static volatile LONG64 pt_calls, pt_failures;
static uint64_t pt_admitted, pt_rebased, pt_first, pt_fires, pt_last_fire, pt_unreadable, pt_full;
static uint64_t pt_before, pt_after, pt_autopilot, pt_next; /* double bits */
static const void *pt_objects[PT_OBJECTS];
static unsigned pt_object_count;
static pt_fn pt_original_override; /* tests only; NULL runs U::Player::vfunc674 */
static const char *pt_stage = "idle";

/* ---- Pins ---- */

#ifndef PT_OWN_PLATFORM
static int pt_pins(void) {
    return hash_ok(X4P(PT_MOVE), PT_HEAD, PT_HEAD_SHA) &&
           hash_ok(X4P(PT_CHECK), PT_CHECK_SIZE, PT_CHECK_SHA) &&
           hash_ok(X4P(PT_INIT), PT_INIT_SIZE, PT_INIT_SHA);
}
#endif

/* ---- The entry and the object table ---- */

static void pt_move(void *self);
static int pt_owned(void) {
    return !pt_installed || *(void *volatile *)(X4P(PT_ENTRY)) == (void *)pt_move;
}
/* 1 when the object is new (and now recorded), 0 when known, -1 when the table is full. */
static int pt_first_call(const void *self) {
    for (unsigned i = 0; i < pt_object_count; i++) {
        if (pt_objects[i] == self) {
            return 0;
        }
    }
    if (pt_object_count >= PT_OBJECTS) {
        return -1;
    }
    pt_objects[pt_object_count++] = self;
    return 1;
}
#ifndef PT_OWN_PLATFORM

/* ---- Hooks other modules set (at their arming, UI thread; read in every Move) ---- */

/* players/on_foot/pilot_foot_body.h: open slot k's scope around its player's Move (0: none) and close it;
 * list the slots' players X4 does not reach this frame; run X4's per-object driver before such a Move. */
static unsigned (*pt_slot_enter)(void *self);
static void (*pt_slot_leave)(unsigned k);
static unsigned (*pt_slot_parked)(void *self, void **out, unsigned capacity);
static void (*pt_slot_drive)(void *self, double now);
/* players/on_foot/pilot_foot_agent.h: slot k's crowd agent gets its own index once its scope is open. */
static void (*pt_slot_agent)(unsigned k, void *self);
/* determinism/scripts/hazard_check.h: the hazard check's deadlines on the tick grid, around every player's
 * Move on the UI thread (tick 0 outside an admitted tick; index 0 for an object not in the table). */
static void (*pt_hazard_before)(void *self, uint64_t tick, unsigned index);
static void (*pt_hazard_after)(void *self, uint64_t tick, unsigned index);

/* ---- Running a Move ---- */

/* tls: the calling thread's TLS block (slot 0), NULL when unset. */
static void pt_run_one(pt_fn original, void *self, const unsigned char *tls);
static void pt_run(pt_fn original, void *self, const unsigned char *tls) {
    pt_run_one(original, self, tls);
    if (pt_slot_parked && stats.active && boot_phase == 3 && stats.issued &&
        GetCurrentThreadId() == ui_thread) {
        void *more[PT_OBJECTS];
        const unsigned n = pt_slot_parked(self, more, PT_OBJECTS);
        for (unsigned i = 0; i < n; i++) {
            unsigned char ready = 0;
            double now = 0;
            if (pt_slot_drive && tls && read_local(tls + 0x10, &ready, 1) && ready &&
                read_local(tls + 0x300, &now, 8) && isfinite(now)) {
                pt_slot_drive(more[i], now);
            }
            pt_run_one(original, more[i], tls);
        }
    }
}
static void pt_run_one(pt_fn original, void *self, const unsigned char *tls) {
    InterlockedIncrement64(&pt_calls);
    void (*const hazard_before)(void *, uint64_t, unsigned) = pt_hazard_before;
    void (*const hazard_after)(void *, uint64_t, unsigned) = pt_hazard_after;
    const int hazard = hazard_before && hazard_after && stats.active && GetCurrentThreadId() == ui_thread;
    if (!stats.active || boot_phase != 3 || !stats.issued || GetCurrentThreadId() != ui_thread) {
        if (hazard) {
            hazard_before(self, 0, 0);
        }
        original(self);
        if (hazard) {
            hazard_after(self, 0, 0);
        }
        return;
    }
    unsigned char ready = 0;
    double now = 0, due = 0;
    if (!tls || !read_local(tls + 0x10, &ready, 1) || !ready || !read_local(tls + 0x300, &now, 8) ||
        !isfinite(now) || !read_local((unsigned char *)self + PT_DUE, &due, 8)) {
        ++pt_unreadable;
        if (hazard) {
            hazard_before(self, 0, 0);
        }
        original(self);
        if (hazard) {
            hazard_after(self, 0, 0);
        }
        return;
    }
    ++pt_admitted;
    int first = pt_first_call(self);
    if (first < 0) {
        ++pt_full;
    } else if (first) {
        double value = now + PT_FIRST;
        memcpy(&pt_before, &due, 8);
        memcpy((unsigned char *)self + PT_DUE, &value, 8);
        memcpy(&pt_after, &value, 8);
        due = value;
        if (!read_local((unsigned char *)self + PT_AUTOPILOT_DUE, &pt_autopilot, 8)) {
            pt_autopilot = 0;
        }
        ++pt_rebased;
        if (!pt_first) {
            pt_first = stats.issued;
        }
    }
    {
        const unsigned scoped = pt_slot_enter ? pt_slot_enter(self) : 0;
        /* draws and body clock keyed as an NPC's (move_rng.h); the table index stands in for its ID */
        if (scoped && pt_slot_agent) {
            pt_slot_agent(scoped, self);
        }
        uint64_t stand_in = 0;
        unsigned index = 0;
        for (unsigned i = 0; i < pt_object_count; i++) {
            if (pt_objects[i] == self) {
                stand_in = 0xf1a7e00000000000ULL | (i + 1u);
                index = i + 1u;
                break;
            }
        }
        if (hazard) {
            hazard_before(self, stats.issued, index);
        }
        mrng_player(original, self, stand_in);
        if (hazard) {
            hazard_after(self, stats.issued, index);
        }
        if (scoped) {
            pt_slot_leave(scoped);
        }
    }
    double after = 0;
    if (read_local((unsigned char *)self + PT_DUE, &after, 8) && memcmp(&after, &due, 8)) {
        ++pt_fires;
        pt_last_fire = stats.issued;
        memcpy(&pt_next, &after, 8);
    }
}
/* noinline keeps the TEB read out of the caller. */
static __attribute__((noinline)) void pt_move(void *self) {
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    pt_run(pt_original_override ? pt_original_override : (pt_fn)(X4P(PT_MOVE)), self,
           tls ? (const unsigned char *)tls[0] : NULL);
}
#endif

/* ---- Arm, check, restore ---- */

/* Before the first admitted frame, on the MoveWorker. */
static int pt_arm(void) {
    if (pt_installed) {
        return stats.active; /* an identical rerun after a reload of the loading UI */
    }
    if (!stats.active || (boot_mode && boot_phase) || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!pt_pins()) {
        pt_stage = "pins";
        return 0;
    }
    if (!script_rng_slot_swap(PT_ENTRY, X4P(PT_MOVE), (void *)pt_move)) {
        pt_stage = "entry";
        return 0;
    }
    pt_calls = pt_failures = 0;
    pt_admitted = pt_rebased = pt_first = pt_fires = pt_last_fire = pt_unreadable = pt_full = 0;
    pt_before = pt_after = pt_autopilot = pt_next = 0;
    memset(pt_objects, 0, sizeof(pt_objects));
    pt_object_count = 0;
    pt_installed = 1;
    pt_restored = 0;
    pt_stage = "armed";
    return 1;
}
/* Every gate tick on the main thread; a failure stops the gate with PT_STOP_REASON. */
static int pt_check(void) {
    if (InterlockedCompareExchange64(&pt_failures, 0, 0)) {
        return 0;
    }
    const char *why = !pt_owned() ? "entry_changed" : !pt_pins() ? "block_changed" : NULL;
    if (why) {
        pt_stage = why;
        InterlockedIncrement64(&pt_failures);
        return 0;
    }
    return 1;
}
static void pt_restore(void) {
    if (!pt_installed) {
        return;
    }
    if (!script_rng_slot_swap(PT_ENTRY, (void *)pt_move, X4P(PT_MOVE))) {
        return; /* a foreign value stays */
    }
    pt_installed = 0;
    pt_restored = 1;
}

/* ---- Status ---- */

static int pt_status(char *out, size_t capacity) {
    int n = snprintf(
            out, capacity,
            "installed=%d calls=%lld admitted=%llu rebased=%llu first=%llu before=%016llx due=%016llx autopilot_due=%016llx "
            "fires=%llu last_fire=%llu next=%016llx objects=%u unreadable=%llu full=%llu restored=%d stage=%s failures=%lld",
            pt_installed, (long long)pt_calls, (unsigned long long)pt_admitted,
            (unsigned long long)pt_rebased, (unsigned long long)pt_first, (unsigned long long)pt_before,
            (unsigned long long)pt_after, (unsigned long long)pt_autopilot, (unsigned long long)pt_fires,
            (unsigned long long)pt_last_fire, (unsigned long long)pt_next, pt_object_count,
            (unsigned long long)pt_unreadable, (unsigned long long)pt_full, pt_restored, pt_stage,
            (long long)pt_failures);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
