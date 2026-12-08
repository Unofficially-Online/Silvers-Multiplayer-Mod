/* Path budget: the pathing pass limits each batch by a count of agents, not by wall-clock time.
 * X4 gives a batch 1 ms per pass and the rest of it runs cheap, so which agents got a full update depended on
 * each PC's speed. Here UpdateBatch's clock test is rewritten into a count: after N full updates, the rest of
 * that pass is cheap. Fixture ships stay full (native_gate_agent_full). Stop reason 176.
 * On in every session: native_gate_path_budget = 100; needs native_gate_serial_pathing.
 * History: docs/native/history/path_budget.md */

/* How it works.
 * X4's clock block in UpdateBatch becomes: compare the loop index with N-1, then the block's own two exits
 * (stay full, turn cheap). Stock's round robin stays: the next pass starts at the first cheap agent.
 * The decision then follows the batch list and its cursor, which every PC must agree on. */

/* Entry points (callers in core/gate.c).
 *   pbud_arm(n)                        gate.path_budget(N): UI thread, before the first admitted frame
 *   pbud_check()                       every gate tick: the block still ours, else stop 176
 *   pbud_owned()                       the gate's checks of every patched site
 *   pbud_overlaps, pbud_unpatch_copy   fp_patch_view: other modules' pins see X4's bytes
 *   pbud_restore()                     at the stop
 *   pbud_status(out, capacity)         gate.path_budget_status: the PATH_BUDGET row
 * The gate.* methods are in determinism/navigation/lua/path_budget_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_path_budget   N full agent updates per batch and pass (default 100)
 * Stop reason 176 (PBUD_STOP_REASON): the block changed under us, or the restore failed.
 * Status: installed, n, restored, stage, busy (tries while a thread was inside the block), failures. */

/* ---- The site ---- */

#define PBUD_BLOCK 0xeaeda6u
#define PBUD_SIZE 0x56u
#define PBUD_NEXT X4_RVA_PATHING_MANAGER_UPDATE_BATCH_NEXT_AGENT
#define PBUD_CHEAP 0xeaedfeu
#define PBUD_SHA "3ae2bb137978a0e5817c2fd42abb8c2911841298ce23338f302e625c72042dc6"

/* ---- Constants and state ---- */

#define PBUD_STOP_REASON 176u /* 175 macro arena */
#define PBUD_MAX 100000u
/* X4's block and ours (UI thread at arm). */
static unsigned char pbud_original[PBUD_SIZE], pbud_ours[PBUD_SIZE];
/* Set on the UI thread at arm and restore. */
static unsigned pbud_n, pbud_busy;
static int pbud_installed, pbud_restored;
/* The original-byte view is on (read by any thread); failures (interlocked); the last step of arming. */
static volatile LONG pbud_any;
static volatile LONG64 pbud_failures;
static const char *pbud_stage = "idle";

/* ---- Our bytes ---- */

/* cmp rsi,N-1; jb next; jmp cheap; int3 fill. All in one function: rel32 always reaches. */
static void pbud_emit(unsigned char out[PBUD_SIZE], unsigned n, int32_t to_next, int32_t to_cheap) {
    static const unsigned char compare[3] = {0x48, 0x81, 0xfe}, below[2] = {0x0f, 0x82};
    int32_t v = (int32_t)(n - 1u), a = to_next - 13, b = to_cheap - 18;
    memset(out, 0xcc, PBUD_SIZE);
    memcpy(out, compare, 3);
    memcpy(out + 3, &v, 4);
    memcpy(out + 7, below, 2);
    memcpy(out + 9, &a, 4);
    out[13] = 0xe9;
    memcpy(out + 14, &b, 4);
}

/* ---- Original-byte view (core/gate.c fp_patch_view) ---- */

static int pbud_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&pbud_any || !image || !source || !bytes) {
        return 0;
    }
    const unsigned char *p = source, *at = X4P(PBUD_BLOCK);
    return p < at + PBUD_SIZE && p + bytes > at;
}
static void pbud_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!pbud_overlaps(source, bytes)) {
        return;
    }
    const unsigned char *p = source, *at = X4P(PBUD_BLOCK);
    size_t lo = at < p ? (size_t)(p - at) : 0,
           hi = at + PBUD_SIZE > p + bytes ? (size_t)(p + bytes - at) : PBUD_SIZE;
    unsigned char *c = (unsigned char *)copy + (at + lo - p);
    if (!memcmp(c, pbud_ours + lo, hi - lo)) {
        memcpy(c, pbud_original + lo, hi - lo);
    }
}

/* ---- Writing with every other thread suspended ---- */

static int pbud_block_clear(void) {
    uintptr_t lo = (uintptr_t)(X4P(PBUD_BLOCK)), hi = lo + PBUD_SIZE;
    for (unsigned t = 0; t < pmath_frozen_count; t++) {
        CONTEXT c;
        memset(&c, 0, sizeof(c));
        c.ContextFlags = CONTEXT_CONTROL;
        if (!GetThreadContext(pmath_frozen[t], &c)) {
            return 0;
        }
        if (c.Rip >= lo && c.Rip < hi) {
            return 0;
        }
    }
    return 1;
}
/* The block from one state to the other, every other thread suspended and none inside. */
static int pbud_switch(const unsigned char *from, const unsigned char *to) {
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        if (!pmath_freeze()) {
            return 0;
        }
        if (!pbud_block_clear()) {
            pmath_thaw();
            ++pbud_busy;
            Sleep(1);
            continue;
        }
        unsigned char *at = X4P(PBUD_BLOCK);
        DWORD old, ignored;
        int ok = 0;
        if (!memcmp(at, from, PBUD_SIZE) && VirtualProtect(at, PBUD_SIZE, PAGE_EXECUTE_READWRITE, &old)) {
            memcpy(at, to, PBUD_SIZE);
            ok = VirtualProtect(at, PBUD_SIZE, old, &ignored) &&
                 FlushInstructionCache(GetCurrentProcess(), at, PBUD_SIZE);
        }
        pmath_thaw();
        return ok;
    }
    return 0;
}

/* ---- Arm, check, restore ---- */

/* gate.path_budget(N): the UI thread, before the first admitted frame, with the serial
 * pathing join (the cursor must not move while the MoveWorker reads). */
static int pbud_arm(unsigned n) {
    if (pbud_installed) {
        return stats.active && n == pbud_n;
    }
    if (!n || n > PBUD_MAX || !stats.active || !boot_mode || boot_phase || stats.issued ||
        GetCurrentThreadId() != ui_thread || !path_installed || !(path_options & 1)) {
        pbud_stage = "state";
        return 0;
    }
    if (!hash_ok(X4P(PBUD_BLOCK), PBUD_SIZE, PBUD_SHA)) {
        pbud_stage = "pins";
        return 0;
    }
    memcpy(pbud_original, X4P(PBUD_BLOCK), PBUD_SIZE);
    pbud_emit(pbud_ours, n, X4D(PBUD_NEXT, PBUD_BLOCK), X4D(PBUD_CHEAP, PBUD_BLOCK));
    InterlockedExchange(&pbud_any, 1);
    if (!pbud_switch(pbud_original, pbud_ours)) {
        InterlockedExchange(&pbud_any, 0);
        pbud_stage = "busy";
        return 0;
    }
    pbud_n = n;
    pbud_failures = 0;
    pbud_restored = 0;
    pbud_installed = 1;
    pbud_stage = "armed";
    return 1;
}
static int pbud_owned(void) {
    return !pbud_installed || !memcmp(X4P(PBUD_BLOCK), pbud_ours, PBUD_SIZE);
}
static int pbud_check(void) {
    if (InterlockedCompareExchange64(&pbud_failures, 0, 0)) {
        return 0;
    }
    if (!pbud_owned()) {
        pbud_stage = "site_changed";
        InterlockedIncrement64(&pbud_failures);
        return 0;
    }
    return 1;
}
static void pbud_restore(void) {
    if (!pbud_installed) {
        return;
    }
    if (!pbud_owned()) {
        pbud_stage = "restore_foreign";
        return;
    }
    if (!pbud_switch(pbud_ours, pbud_original)) {
        pbud_stage = "stuck";
        InterlockedIncrement64(&pbud_failures);
        return;
    }
    InterlockedExchange(&pbud_any, 0);
    pbud_installed = 0;
    pbud_restored = 1;
    pbud_stage = "restored";
}

/* ---- Status ---- */

static int pbud_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", pbud_installed);
    status_uint(&row, "n", pbud_n);
    status_int(&row, "restored", pbud_restored);
    status_text(&row, "stage", pbud_stage);
    status_uint(&row, "busy", pbud_busy);
    status_i64(&row, "failures", pbud_failures);
    return status_end(&row);
}
