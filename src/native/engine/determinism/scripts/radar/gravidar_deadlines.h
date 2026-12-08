/* Gravidar deadlines: a sector's radar factor pass and its radar units' scan times the same on every PC.
 * The first pass after a load ran at a time and with a draw of each PC's own; later low-attention passes
 * drew from a shared word. Here a field sector's first pass runs in its first gated frame, a low-attention
 * pass draws from a word keyed by tick and sector, and at the first step active units' scan times reset.
 * Turn on: native_gate_gravidar_deadlines (on in every session; needs gravidar_time_sync, world identities).
 * Limits: a failure stops the gate (stop 121). History: docs/native/history/gravidar_deadlines.md */

/* How it works.
 * X4's U::Sector::Move runs a sector's factor pass when its deadline is due and sets the next one: 1 s on at
 * attention 5 or more, else 5 s plus a draw from the main thread's word. The deadline is not saved. The gate
 * swaps the Move slot: a field sector's first admitted Move zeroes the deadline, and a due low-attention pass
 * runs on a keyed word, the caller's word restored after it. At admission every active radar unit's scan
 * times go back to the constructor's, so its first gated visit applies it, keyed. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/radar/lua/gravidar_deadlines_lua.h.
 *   gdl_arm()                   lua_gravidar_deadlines, UI thread before load, after the Gravidar time sync
 *   gdl_move(self)              called by X4 through U::Sector's Move slot: main thread, every sector
 *   gdl_admit()                 boot phase 3 entry, after the Gravidar boot drain, before frame 1
 *   gdl_first_move(runtime)     session/join/join_world.h: a hot joiner's sectors
 *   gdl_owned()                 every gate tick: the slot is still ours, else the stop text !gdl_owned()
 *   gdl_restore()               at the stop: the slot back
 *   gdl_status(out, cap)        the gravidar_deadlines status row
 * The Linux gate (linux/gate_gravidar_deadlines.h) defines GDL_OWN_PLATFORM, its TLS, pins and admit. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_gravidar_deadlines   default on; needs native_gate_world_identities and
 *                                    native_gate_gravidar_time_sync
 * Stop: GDL_STOP_REASON (121), on any failure counted in failures=. */

/* ---- Constants and platform facts ---- */

#define GDL_DOMAIN 0x58344c4752444c4eULL /* "X4LGRDLN" */
/* The Linux gate (linux/gate_gravidar_deadlines.h) defines these for its executable. */
#ifndef GDL_OWN_PLATFORM
#define GDL_SLOT 0x2b1ff58u            /* U::Sector vtable 0x2b1ea48, slot 674 */
#define GDL_MOVE X4_RVA_SECTOR_MOVE             /* U::Sector::Move */
#define GDL_MOVE_LENGTH 0x2e2u
#define GDL_UNIT_CTOR X4_RVA_ACTIVE_GRAVIDAR_UNIT_CONSTRUCT       /* AI::ActiveGravidarUnit ctor */
#define GDL_UNIT_CTOR_LENGTH 0x1ffu
#define GDL_FIELD X4_OFF_SECTOR_HAS_GRAVIDAR_FIELD
#define GDL_DUE X4_OFF_SECTOR_RADAR_FACTOR_DUE
#define GDL_TLS_READY X4_OFF_THREAD_STATE_INITIALIZED
#define GDL_TLS_TIME X4_OFF_THREAD_STATE_GAME_TIME
#define GDL_TLS_WORD X4_OFF_THREAD_STATE_RNG_STATE
#endif
#define GDL_ATTENTION X4_OFF_COMPONENT_ATTENTION
#define GDL_TABLE 4096u
#define GDL_STOP_REASON 121u
typedef void (*gdl_move_fn)(void *);
typedef struct {
    uint64_t tick, calls, passes, keyed, dueset;
    uint32_t open;
} gdl_tally;

/* ---- State ---- */

/* Arming (UI thread); active is Interlocked. depth, the seen table and the tallies: main thread only. */
static volatile LONG gdl_active;
static int gdl_armed, gdl_installed, gdl_restored, gdl_depth, gdl_admitted;
static uint64_t gdl_seen[GDL_TABLE];
static unsigned gdl_seen_count;
static gdl_tally gdl_now, gdl_last;
static uint64_t gdl_units_active, gdl_units_rebased;
static volatile LONG64 gdl_calls, gdl_passed, gdl_threads, gdl_nested, gdl_fields, gdl_first, gdl_rebased,
        gdl_due, gdl_keyed, gdl_unmapped, gdl_native, gdl_unscoped, gdl_passes, gdl_low, gdl_high,
        gdl_failures;
static const char *gdl_stage = "idle";

/* ---- First Move table and tick tally ---- */

/* 1 when the runtime ID was new (now recorded), 0 when known, -1 when the table is full. */
static int gdl_first_move(uint64_t runtime) {
    unsigned h = (unsigned)(lockstep_mix(runtime) & (GDL_TABLE - 1));
    for (unsigned n = 0; n < GDL_TABLE; n++, h = (h + 1) & (GDL_TABLE - 1)) {
        if (gdl_seen[h] == runtime) {
            return 0;
        }
        if (!gdl_seen[h]) {
            if (gdl_seen_count >= GDL_TABLE / 4 * 3) {
                return -1;
            }
            gdl_seen[h] = runtime;
            ++gdl_seen_count;
            return 1;
        }
    }
    return -1;
}
static void gdl_roll(uint64_t tick) {
    if (gdl_now.open && gdl_now.tick == tick) {
        return;
    }
    if (gdl_now.open) {
        gdl_last = gdl_now;
    }
    memset(&gdl_now, 0, sizeof(gdl_now));
    gdl_now.tick = tick;
    gdl_now.open = 1;
}

/* ---- The Move hook ---- */

/* tls: the executing thread's TLS block (slot 0). */
static void gdl_run(gdl_move_fn original, unsigned char *tls, void *self) {
    InterlockedIncrement64(&gdl_calls);
    if (!InterlockedCompareExchange(&gdl_active, 0, 0) || !stats.active || boot_phase != 3) {
        InterlockedIncrement64(&gdl_passed);
        original(self);
        return;
    }
    if (GetCurrentThreadId() != ui_thread) {
        InterlockedIncrement64(&gdl_threads);
        original(self);
        return;
    }
    if (gdl_depth) {
        InterlockedIncrement64(&gdl_nested);
        original(self);
        return;
    }
    unsigned char *sector = self, field = 0, ready = 0;
    uint64_t runtime = 0;
    if (!tls || !script_rng_read(tls + GDL_TLS_READY, &ready, 1) || !ready ||
        !script_rng_read(sector + X4_OFF_COMPONENT_RUNTIME_ID, &runtime, 8) || !runtime ||
        !script_rng_read(sector + GDL_FIELD, &field, 1)) {
        gdl_stage = "read";
        InterlockedIncrement64(&gdl_failures);
        original(self);
        return;
    }
    /* No field: no factor pass, no draw. */
    if (!field) {
        original(self);
        return;
    }
    InterlockedIncrement64(&gdl_fields);
    int first = gdl_first_move(runtime);
    if (first < 0) {
        gdl_stage = "table";
        InterlockedIncrement64(&gdl_failures);
        original(self);
        return;
    }
    double due, now, zero = 0.0;
    int32_t attention = 0;
    if (!script_rng_read(sector + GDL_DUE, &due, 8) || !script_rng_read(tls + GDL_TLS_TIME, &now, 8) ||
        !script_rng_read(sector + GDL_ATTENTION, &attention, 4)) {
        gdl_stage = "read";
        InterlockedIncrement64(&gdl_failures);
        original(self);
        return;
    }
    if (first) {
        InterlockedIncrement64(&gdl_first);
        if (memcmp(&due, &zero, 8)) {
            memcpy(sector + GDL_DUE, &zero, 8);
            due = 0.0;
            InterlockedIncrement64(&gdl_rebased);
        }
    }
    uint64_t tick = stats.issued;
    gdl_roll(tick);
    ++gdl_now.calls;
    /* X4's own test (comisd due, now; jae): not due, no pass. */
    if (due >= now) {
        original(self);
        return;
    }
    InterlockedIncrement64(&gdl_due);
    unsigned klass;
    uint64_t key = script_rng_saved_with(runtime, &klass);
    uint64_t *rng = (uint64_t *)(tls + GDL_TLS_WORD), natural = *rng;
    int scoped = 0;
    if (attention >= 5) {
        InterlockedIncrement64(&gdl_native);
        original(self);
    } else if (!key) {
        InterlockedIncrement64(&gdl_unmapped);
        original(self);
    } else {
        DWORD error = GetLastError();
        *rng = lockstep_seed(GDL_DOMAIN, tick, key, 0, 0, 0);
        scoped = 1;
        InterlockedIncrement64(&gdl_keyed);
        ++gdl_now.keyed;
        SetLastError(error);
        ++gdl_depth;
        __try {
            original(self);
        } __finally {
            error = GetLastError();
            --gdl_depth;
            *rng = natural;
            if (AbnormalTermination()) {
                gdl_stage = "unwind";
                InterlockedIncrement64(&gdl_failures);
            }
            SetLastError(error);
        }
    }
    double after;
    if (!script_rng_read(sector + GDL_DUE, &after, 8)) {
        gdl_stage = "read";
        InterlockedIncrement64(&gdl_failures);
        return;
    }
    if (!memcmp(&after, &due, 8)) {
        return;
    }
    InterlockedIncrement64(&gdl_passes);
    ++gdl_now.passes;
    InterlockedIncrement64(after - now >= 5.0 ? &gdl_low : &gdl_high);
    if (after - now >= 5.0 && !scoped && key) {
        InterlockedIncrement64(&gdl_unscoped);
    }
    uint64_t bits;
    memcpy(&bits, &after, 8);
    gdl_now.dueset += lockstep_mix(key ^ lockstep_mix(bits));
}
#ifndef GDL_OWN_PLATFORM
/* noinline keeps the TEB read out of the SEH funclet of the scope. */
static __attribute__((noinline)) unsigned char *gdl_tls(void) {
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    return slots ? (unsigned char *)slots[0] : NULL;
}
#endif
static __attribute__((noinline)) void gdl_move(void *self) {
    gdl_run((gdl_move_fn)(X4P(GDL_MOVE)), gdl_tls(), self);
}

/* ---- Pins, arming, ownership ---- */

#ifdef GDL_OWN_PLATFORM
static int gdl_pinned(void);
#else
/* Sector::Move (field/deadline/attention layout, the FloatState draw), the
 * slot, the unit constructor's -1 times, the unit apply and the table lookup. */
static int gdl_pinned(void) {
    return hash_ok(X4P(GDL_MOVE), GDL_MOVE_LENGTH,
                   "f09165f450b152e0f9d4aa10e0375599321552303a81e30106fa73172145c8d4") &&
           hash_ok(X4P(GDL_UNIT_CTOR), GDL_UNIT_CTOR_LENGTH,
                   "121342d781b4f419cbb4dd624a273bca4c12dd65ba6965f113f4d77239ce83bd") &&
           hash_ok(X4P(GRAVIDAR_UNIT_APPLY), 2262,
                   "a1f8ae33a9b8c9494c231878651d7a146767b3a44b5fd94f651afcafc04ab6df") &&
           hash_ok(X4P(X4_RVA_GRAVIDAR_FIND_UNIT), 181,
                   "43ced4fa9f55c0b96d47b6f3252a10fe3fcf3c7d6b9d95042f242ff9d9671840") &&
           *(void **)(X4P(GDL_SLOT)) == (void *)(X4P(GDL_MOVE));
}
#endif
static int gdl_owned(void) {
    return !gdl_installed || *(void **)(X4P(GDL_SLOT)) == (void *)gdl_move;
}
/* Before load, after native_gate_gravidar_time_sync (idempotent on a loading-UI reload). */
static int gdl_arm(void) {
    if (gdl_armed) {
        return stats.active && gdl_installed;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread ||
        !world_identity_installed || !gravidar_time_sync) {
        return 0;
    }
    if (!gdl_pinned()) {
        gdl_stage = "pins";
        return 0;
    }
    memset(gdl_seen, 0, sizeof(gdl_seen));
    gdl_seen_count = 0;
    gdl_admitted = 0;
    if (!script_rng_slot_swap(GDL_SLOT, X4P(GDL_MOVE), (void *)gdl_move)) {
        gdl_stage = "slot";
        return 0;
    }
    gdl_installed = 1;
    gdl_armed = 1;
    gdl_stage = "armed";
    InterlockedExchange(&gdl_active, 1);
    return 1;
}

/* ---- Admission: unit scan times reset ---- */

#ifndef GDL_OWN_PLATFORM
/* One unit of the table walk: an active unit's times back to the constructor's. */
static int gdl_unit(unsigned char *unit) {
    static const double unset[3] = {-1.0, -1.0, -1.0};
    void *vtable = NULL;
    double times[3];
    if (!read_local(unit, &vtable, 8)) {
        return 0;
    }
    if (vtable != (void *)(X4P(GDIG_ACTIVE))) {
        return 1; /* passive: 0x68 bytes, no scan times */
    }
    ++gdl_units_active;
    EnterCriticalSection((CRITICAL_SECTION *)(unit + X4_OFF_GRAVIDAR_UNIT_LOCK));
    int ok = x4_active_gravidar_unit_read_last_scan_time_at(unit, times, 24);
    if (ok && memcmp(times, unset, 24)) {
        memcpy(unit + X4_OFF_ACTIVE_GRAVIDAR_UNIT_LAST_SCAN_TIME, unset, 24);
        ++gdl_units_rebased;
    }
    LeaveCriticalSection((CRITICAL_SECTION *)(unit + X4_OFF_GRAVIDAR_UNIT_LOCK));
    return ok;
}
/* Boot-phase-3 entry, after the Gravidar boot drain and before frame 1 runs. */
static int gdl_admit(void) {
    if (!gdl_armed || gdl_admitted) {
        return 1;
    }
    unsigned char *worker = *(unsigned char *volatile *)(X4P(GDIG_WORKER));
    void *vtable = NULL;
    if (!worker || !read_local(worker, &vtable, 8) || vtable != X4P(GDIG_VTABLE)) {
        gdl_stage = "worker";
        return 0;
    }
    EnterCriticalSection((CRITICAL_SECTION *)(worker + X4_OFF_GRAVIDAR_READY_LOCK));
    unsigned char ready = *(volatile unsigned char *)(worker + 0x6988);
    LeaveCriticalSection((CRITICAL_SECTION *)(worker + 0x6960));
    if (ready != 1) {
        gdl_stage = "busy";
        return 0;
    }
    gdl_units_active = gdl_units_rebased = 0;
    for (unsigned b = 0; b < GDIG_BUCKETS; b++) {
        CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(worker + 0x88 + b * 0x28);
        int ok;
        EnterCriticalSection(lock);
        ok = gdig_tree(worker + 0x2890 + b * 0x40, gdl_unit);
        LeaveCriticalSection(lock);
        if (!ok) {
            gdl_stage = "units";
            return 0;
        }
    }
    gdl_admitted = 1;
    gdl_stage = "admitted";
    return 1;
}
#endif

/* ---- Restore ---- */

/* Open scopes still restore their own words; this gives the slot back. */
static void gdl_restore(void) {
    if (!gdl_armed) {
        return;
    }
    InterlockedExchange(&gdl_active, 0);
    if (gdl_installed && script_rng_slot_swap(GDL_SLOT, (void *)gdl_move, X4P(GDL_MOVE))) {
        gdl_installed = 0;
    }
    gdl_restored = !gdl_installed;
}

/* ---- Status row ---- */

static int gdl_status(char *out, size_t cap) {
    const gdl_tally *t = &gdl_now, *l = &gdl_last;
    status_row row = status_begin(out, cap);
    status_int(&row, "armed", gdl_armed);
    status_int(&row, "installed", gdl_installed);
    status_int(&row, "active", gdl_active);
    status_int(&row, "restored", gdl_restored);
    status_i64(&row, "calls", gdl_calls);
    status_i64(&row, "passed", gdl_passed);
    status_i64(&row, "threads", gdl_threads);
    status_i64(&row, "nested", gdl_nested);
    status_i64(&row, "fields", gdl_fields);
    status_i64(&row, "first", gdl_first);
    status_i64(&row, "rebased", gdl_rebased);
    status_i64(&row, "due", gdl_due);
    status_i64(&row, "keyed", gdl_keyed);
    status_i64(&row, "unmapped", gdl_unmapped);
    status_i64(&row, "native", gdl_native);
    status_i64(&row, "unscoped", gdl_unscoped);
    status_i64(&row, "passes", gdl_passes);
    status_i64(&row, "low", gdl_low);
    status_i64(&row, "high", gdl_high);
    status_uint(&row, "sectors", gdl_seen_count);
    status_u64(&row, "cur_tick", t->tick);
    status_u64(&row, "cur_calls", t->calls);
    status_u64(&row, "cur_passes", t->passes);
    status_u64(&row, "cur_keyed", t->keyed);
    status_hex64(&row, "cur_dueset", t->dueset);
    status_u64(&row, "last_tick", l->tick);
    status_u64(&row, "last_calls", l->calls);
    status_u64(&row, "last_passes", l->passes);
    status_u64(&row, "last_keyed", l->keyed);
    status_hex64(&row, "last_dueset", l->dueset);
    status_int(&row, "admitted", gdl_admitted);
    status_u64(&row, "units_active", gdl_units_active);
    status_u64(&row, "units_rebased", gdl_units_rebased);
    status_i64(&row, "failures", gdl_failures);
    status_text(&row, "stage", gdl_stage);
    return status_end(&row);
}
