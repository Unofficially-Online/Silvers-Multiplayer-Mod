/* Boot hold: X4's first AI update after the load runs in the first gated step, not during the boot.
 * That update runs while X4's radar and pathing threads still work ungated, so its order differed per PC.
 * The hold skips that one call during the boot; the first gated step's update then runs everything it held.
 * Turn on: native_gate_boot_hold = true, on in every session.
 * Limits: an update on another thread or director during the boot, or no held call at the admission, stops
 * the gate.
 * History: docs/native/history/boot_hold.md */

/* How it works.
 * The only call of AIDirector::Move, in UniverseFrameUpdate, is redirected through a thunk slot.
 * While the gate is active in boot phase 2 with no admitted tick, the call returns without running Move:
 * wake requests, timed wakes and pending resumes stay queued, as before any Move. Every other call runs Move
 * unchanged, so the first gated step's Move runs them after the radar's boot drain and the pathing join. */

/* Entry points.
 * The gate.* methods are in session/lua/boot_hold_lua.h.
 *   boot_hold_arm()               gate.boot_hold(), at boot before the load (UI thread): install
 *                                 the call
 *   boot_hold_move(director)      called by X4: the redirected AIDirector::Move call, through thunk slot
 *                                 BOOT_HOLD_THUNK
 *   boot_hold_admit()             core/gate.c, main thread at boot phase 3 after the radar's boot drain
 *   boot_hold_owned()             core/gate.c, every gate tick: the patch is still ours
 *   boot_hold_restore()           core/gate.c finish(): X4's call back
 *   boot_hold_status(out, size)   gate.boot_hold_status(): the BOOT_HOLD row */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_boot_hold   true (default)
 *   Stop reason 86 (core/gate.c, shared with the MD timed hold): an update ran where it must not, or nothing
 *   was held by the admission.
 *   Status: boot_hold_status, the BOOT_HOLD row. */

/* ---- X4's call and the state ---- */

/* The Linux gate (linux/gate_boot_hold.h) defines the director, and its own patch of Move. */
#ifndef BOOT_HOLD_OWN_PLATFORM
#define BOOT_HOLD_SITE 0x9fe093u
#define BOOT_HOLD_WORD 0x9fe090u
#define BOOT_HOLD_MOVE 0x106d250u
#define BOOT_HOLD_DIRECTOR 0x6cf15f0u
#define BOOT_HOLD_THUNK 2032u
#endif
typedef void (*boot_hold_fn)(void *);
static volatile LONG boot_hold_active;
static int boot_hold_armed, boot_hold_installed, boot_hold_restored, boot_hold_admitted;
static uint64_t boot_hold_original_word, boot_hold_patched_word, boot_hold_held, boot_hold_moves,
        boot_hold_released;
static uint64_t boot_hold_pending = UINT64_MAX, boot_hold_admit_pending = UINT64_MAX,
                boot_hold_release_pending = UINT64_MAX;
static volatile LONG64 boot_hold_failures;
static const char *boot_hold_stage = "idle";

/* ---- The hold (shared with the Linux gate) ---- */

/* Queued wake requests in both wake vectors; UINT64_MAX when unreadable.
 * Evidence only: the hold never depends on it. */
static uint64_t boot_hold_wakes(const void *director) {
    uintptr_t v[6];
    uint64_t n = 0;
    if (!director || !read_local((const unsigned char *)director + 0x200, v, sizeof(v))) {
        return UINT64_MAX;
    }
    for (unsigned i = 0; i < 2; i++) {
        uintptr_t begin = v[i * 3], end = v[i * 3 + 1];
        if (end < begin || ((end - begin) & 7) || (end - begin) / 8 > 0x1000000) {
            return UINT64_MAX;
        }
        n += (end - begin) / 8;
    }
    return n;
}
static void boot_hold_execute(boot_hold_fn original, void *director) {
    ++boot_hold_moves;
    if (InterlockedCompareExchange(&boot_hold_active, 0, 0) && stats.active && boot_mode && boot_phase == 2 &&
        !stats.issued) {
        if (GetCurrentThreadId() == ui_thread && director == *(void **)(X4P(BOOT_HOLD_DIRECTOR))) {
            ++boot_hold_held;
            boot_hold_pending = boot_hold_wakes(director);
            boot_hold_stage = "held";
            return;
        }
        InterlockedIncrement64(&boot_hold_failures);
        boot_hold_stage = "hold_foreign";
    } else if (boot_hold_admitted && !boot_hold_released && stats.active && stats.issued) {
        boot_hold_released = stats.issued;
        boot_hold_release_pending = boot_hold_wakes(director);
        boot_hold_stage = "released";
    }
    original(director);
}
#ifndef BOOT_HOLD_OWN_PLATFORM
/* noinline keeps the thunk's native return address out of any inlined frame. */
static __attribute__((noinline)) void boot_hold_move(void *director) {
    boot_hold_execute((boot_hold_fn)(X4P(BOOT_HOLD_MOVE)), director);
}
#endif
/* Main thread, boot phase 3 entry, after the radar's boot drain; the MoveWorker is parked. */
static int boot_hold_admit(void) {
    if (!boot_hold_armed) {
        return 1;
    }
    boot_hold_admit_pending = boot_hold_wakes(*(void **)(X4P(BOOT_HOLD_DIRECTOR)));
    if (!boot_hold_held) {
        boot_hold_stage = "admit_unheld";
        return 0;
    }
    boot_hold_admitted = 1;
    boot_hold_stage = "admitted";
    return 1;
}

/* ---- The Windows patch ---- */

#ifndef BOOT_HOLD_OWN_PLATFORM
/* The caller (three loads and the call) and Move's wake-vector prologue. */
static int boot_hold_pinned(void) {
    return hash_ok(X4P(0x9fe074), 36, "499df8a5f99493b2b3199842ef4b9d513dc97e0f97ced81291dfd3c826f3e2b7") &&
           hash_ok(X4P(BOOT_HOLD_MOVE), 150,
                   "f00ec65bb7ea48bf27342be60901603dded6d715d074d47300c7780c8ddc378b");
}
static int boot_hold_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(BOOT_HOLD_WORD), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(BOOT_HOLD_WORD)),
                                                             (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(BOOT_HOLD_WORD), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(BOOT_HOLD_WORD), 8);
    return actual == expected;
}
static int boot_hold_owned(void) {
    return !boot_hold_installed || *(uint64_t *)(X4P(BOOT_HOLD_WORD)) == boot_hold_patched_word;
}
/* Armed once at boot, before load (idempotent on a loading-UI reload). */
static int boot_hold_arm(void) {
    if (boot_hold_armed) {
        return stats.active && boot_hold_installed;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread ||
        !thunk || !boot_hold_pinned() || !thunk_slot_ready(BOOT_HOLD_THUNK)) {
        return 0;
    }
    unsigned char call[5];
    int32_t rel;
    if (!read_local(X4P(BOOT_HOLD_SITE), call, 5) || call[0] != 0xe8) {
        return 0;
    }
    memcpy(&rel, call + 1, 4);
    if ((uintptr_t)(X4P(BOOT_HOLD_SITE) + 5) + (intptr_t)rel != (uintptr_t)(X4P(BOOT_HOLD_MOVE))) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + BOOT_HOLD_THUNK) - (intptr_t)(X4P(BOOT_HOLD_SITE) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    memcpy(&boot_hold_original_word, X4P(BOOT_HOLD_WORD), 8);
    boot_hold_patched_word = boot_hold_original_word;
    rel = (int32_t)distance;
    memcpy((unsigned char *)&boot_hold_patched_word + (BOOT_HOLD_SITE + 1 - BOOT_HOLD_WORD), &rel, 4);
    if (!boot_hold_swap(boot_hold_original_word, boot_hold_patched_word)) {
        return 0;
    }
    boot_hold_installed = 1;
    boot_hold_armed = 1;
    boot_hold_stage = "armed";
    InterlockedExchange(&boot_hold_active, 1);
    return 1;
}
static void boot_hold_restore(void) {
    if (!boot_hold_armed) {
        return;
    }
    InterlockedExchange(&boot_hold_active, 0);
    if (boot_hold_installed && boot_hold_swap(boot_hold_patched_word, boot_hold_original_word)) {
        boot_hold_installed = 0;
    }
    boot_hold_restored = !boot_hold_installed;
}
#endif

/* ---- Status ---- */

static int boot_hold_status(char *out, size_t cap) {
    int n = snprintf(
            out, cap,
            "armed=%d installed=%d active=%ld held=%llu moves=%llu pending=%lld admitted=%d admit_pending=%lld"
            " released=%llu release_pending=%lld restored=%d stage=%s failures=%lld",
            boot_hold_armed, boot_hold_installed, boot_hold_active, (unsigned long long)boot_hold_held,
            (unsigned long long)boot_hold_moves, (long long)boot_hold_pending, boot_hold_admitted,
            (long long)boot_hold_admit_pending, (unsigned long long)boot_hold_released,
            (long long)boot_hold_release_pending, boot_hold_restored, boot_hold_stage,
            (long long)boot_hold_failures);
    return n > 0 && (size_t)n < cap ? n : 0;
}
