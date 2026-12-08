/* Fit rows: the row table of the flight-integration trace, one row per traced call of X4's code.
 * Built to pair Windows and Linux calls offline: equal inputs, different results show a build difference.
 * A row holds five arguments' leading bytes before and after the call, the tick and a tagged thread word.
 * Turn on: native_gate_fit_rows = {first tick, last tick} (diagnostic, off); a window of at most 600 ticks.
 * Limits: 8192 rows, then dropped and counted; 64 bytes per argument; both gates write the same text.
 * History: docs/native/history/fit_rows.md */

/* How it works.
 * A gate's hook claims a row before X4's call and notes its arguments before and after that call.
 * Rows are claimed atomically, because the Steering step may run on a path worker thread. */

/* Entry points (the hooks: diagnostics/traces/fit_trace_win.h, linux/gate_fit_trace.h).
 * The gate.* methods are in diagnostics/traces/lua/fit_rows_lua.h.
 *   fit_claim(tick)                    each hook, before X4's call: this call's row, none outside the window
 *   fit_note(row, which, args, read)   each hook, before (0) and after (1) X4's call
 *   fit_open_put(thread, row)          the Steering step observer's before call: keep the open row
 *   fit_open_take(thread)              its after call, and before a new one: take the open row
 *   fit_text(index, out, capacity)     lua_fit_row, gate.fit_row(n): one FIT_ROW line */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_fit_rows   diagnostic, off: {first, last}; the probe arms it by gate.fit_rows(first, last)
 *   Status: fitw_status (diagnostics/traces/fit_trace_win.h) prints the window and the counts. */

/* ---- Row format and tags ---- */

#define FIT_ARGS 5u
#define FIT_BYTES 0x40u
#define FIT_ROWS 8192u
/* The thread word is the thread ID, one of these tags, and the tagged row's own fields. */
/* thread | this: a frame-function row; a0 the matrix out, a1 the velocity out, a2 the component. */
#define FIT_FRAME_TAG 0x4000000000000000ull
/* thread | caller RVA << 32 | this: a SetVelocity row; a0 the input velocities, a1 the ship, a2 the
 * controller's stored velocity, a3 the controller. */
#define FIT_NAV_TAG 0x2000000000000000ull
/* thread | site << 36 | flags << 32 | this: a region object search row, Linux only; a0 the sector, a1 the
 * position, a2 the frame, a3 the player object, a4 the object found (after). */
#define FIT_SEARCH_TAG 0x1000000000000000ull
/* thread | this: a Steering step row, no integration call; a0..a2 the bank, a3 the model's steering out. */
#define FIT_STEP_TAG 0x8000000000000000ull
typedef struct {
    uint64_t tick, thread;
    uint8_t readable[2][FIT_ARGS];
    unsigned char before[FIT_ARGS][FIT_BYTES], after[FIT_ARGS][FIT_BYTES];
} fit_row;
/* The rows: allocated once at arming (UI thread); each row is written by the thread that claimed it. */
static fit_row *fit_rows;

/* ---- Open step rows ---- */

/* A thread's open step row between the step observer's before and after calls: 64 slots by thread ID, claimed
 * by compare-and-swap, freed at the after call. No thread-local storage: the Linux gate links nothing but
 * libc. */
#define FIT_OPEN 64u
static struct {
    volatile int64_t thread;
    fit_row *row;
} fit_open[FIT_OPEN];
static void fit_open_put(uint64_t thread, fit_row *row) {
    for (unsigned k = 0, i = (unsigned)(thread * 0x9e3779b1u) & (FIT_OPEN - 1); k < FIT_OPEN;
         k++, i = (i + 1) & (FIT_OPEN - 1)) {
        int64_t empty = 0;
        if (__atomic_compare_exchange_n(&fit_open[i].thread, &empty, (int64_t)thread, 0, __ATOMIC_SEQ_CST,
                                        __ATOMIC_SEQ_CST)) {
            fit_open[i].row = row;
            return;
        }
    }
}
static fit_row *fit_open_take(uint64_t thread) {
    for (unsigned k = 0, i = (unsigned)(thread * 0x9e3779b1u) & (FIT_OPEN - 1); k < FIT_OPEN;
         k++, i = (i + 1) & (FIT_OPEN - 1)) {
        if (__atomic_load_n(&fit_open[i].thread, __ATOMIC_SEQ_CST) == (int64_t)thread) {
            fit_row *r = fit_open[i].row;
            fit_open[i].row = NULL;
            __atomic_store_n(&fit_open[i].thread, 0, __ATOMIC_SEQ_CST);
            return r;
        }
    }
    return NULL;
}

/* ---- Claim and note ---- */

/* Rows claimed, rows dropped when the table is full, calls in the window: any thread, atomic. */
static volatile int64_t fit_claimed, fit_dropped, fit_calls;
/* The window and its switch: set at arming and at the stop (UI thread). fit_drained is never read. */
static uint64_t fit_first, fit_last, fit_drained;
static int fit_on;
/* This call's row: NULL outside the window or when the table is full. */
static fit_row *fit_claim(uint64_t tick) {
    if (!fit_on || !fit_rows || tick < fit_first || tick > fit_last) {
        return NULL;
    }
    __atomic_add_fetch(&fit_calls, 1, __ATOMIC_RELAXED);
    const int64_t slot = __atomic_fetch_add(&fit_claimed, 1, __ATOMIC_SEQ_CST);
    if (slot < 0 || slot >= (int64_t)FIT_ROWS) {
        __atomic_add_fetch(&fit_dropped, 1, __ATOMIC_RELAXED);
        return NULL;
    }
    fit_row *r = &fit_rows[slot];
    memset(r, 0, sizeof(*r));
    r->tick = tick;
    return r;
}
/* One side of a call: which is 0 before X4's call, 1 after; read is the gate's reader of X4 memory. */
static void fit_note(fit_row *r, unsigned which, void *const *args,
                     int (*read)(const void *, void *, size_t)) {
    if (!r) {
        return;
    }
    for (unsigned a = 0; a < FIT_ARGS; a++) {
        r->readable[which][a] =
                (uint8_t)(args[a] && read(args[a], which ? r->after[a] : r->before[a], FIT_BYTES));
    }
}

/* ---- Text ---- */

static void fit_hex(char *out, const unsigned char *p, unsigned n) {
    static const char d[] = "0123456789abcdef";
    for (unsigned i = 0; i < n; i++) {
        out[2 * i] = d[p[i] >> 4];
        out[2 * i + 1] = d[p[i] & 15];
    }
    out[2 * n] = 0;
}
/* One argument block as hexadecimal, or '-' when it was unreadable. */
static void fit_append_block(status_row *row, int readable, const unsigned char *bytes) {
    char hex[2 * FIT_BYTES + 1];
    if (!readable) {
        status_append_text(row, "-");
        return;
    }
    fit_hex(hex, bytes, FIT_BYTES);
    status_append_text(row, hex);
}
/* One FIT_ROW line: "tick=T row=N thread=H a0=<before>|<after> .. a4=..", '-' an unreadable argument. */
static int fit_text(uint64_t index, char *out, size_t cap) {
    const int64_t claimed = __atomic_load_n(&fit_claimed, __ATOMIC_SEQ_CST);
    if (!fit_rows || (int64_t)index >= claimed || index >= FIT_ROWS) {
        return 0;
    }
    const fit_row *r = &fit_rows[index];
    status_row row = status_begin(out, cap);
    status_u64(&row, "tick", r->tick);
    status_u64(&row, "row", index);
    status_hex_u64(&row, "thread", r->thread);
    /* each argument while its two blocks and its key still fit */
    for (unsigned a = 0; a < FIT_ARGS && status_has_room(&row, 2 * (2 * FIT_BYTES) + 16); a++) {
        status_key_indexed(&row, "a", a);
        fit_append_block(&row, r->readable[0][a], r->before[a]);
        status_append_text(&row, "|");
        fit_append_block(&row, r->readable[1][a], r->after[a]);
    }
    return status_end(&row);
}
