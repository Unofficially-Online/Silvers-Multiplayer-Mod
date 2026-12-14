/* Status row cut: a row too long for its buffer is cut, marked and counted, never nil.
 * The probe stops the session on a nil row, so a row that outgrew its buffer used to stop a client.
 * Every Lua status method ends with srow_done: a row that fits is kept, a cut one ends in " ...CUT".
 * Always on: no switch. The probe logs one ERROR STATUS_ROW_CUT line per cut row name, then every 1000th.
 * Limits: the fields behind the cut are missing; a method beyond the first 16 names is counted, not named.
 * History: docs/native/history/status_row.md */

#ifndef X4MP_RUST_STATUS_ROW /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * The method clears its buffer's first byte, runs its builder and hands the builder's answer to srow_done.
 * A row that fits is given as it is. A used-up buffer is cut: its end becomes SROW_MARK, the cut is counted.
 * Any other 0 (nothing written, or a part failed with room left) stays nil: that is not a size question. */

/* Entry points.
 * The gate.* methods are in diagnostics/lua/status_row_lua.h.
 *   srow_done(name, out, capacity, n)   every Lua status method (most in lua/ files): its answer to Lua
 *   srow_status(out, capacity)          lua_status_rows_status: gate.status_rows_status() */

/* Switches and status.
 *   No switch: always on.
 *   Status: srow_status, one row; the probe logs it inside its STATUS_ROW_CUT line. */

#ifndef LOCKSTEP_STATUS_ROW_H
#define LOCKSTEP_STATUS_ROW_H

/* ---- The cut mark and the counts (UI thread; srow_cuts is interlocked) ---- */

#include "diagnostics/status_row/types.h"
static volatile LONG64 srow_cuts; /* rows cut, all methods */
static char srow_names[SROW_NAMES][SROW_NAME]; /* the methods cut, in the order of their first cut */
static uint64_t srow_name_cuts[SROW_NAMES];
static unsigned srow_name_count;
static uint64_t srow_unnamed; /* cuts of methods beyond SROW_NAMES */
static void srow_count(const char *name) {
    InterlockedIncrement64(&srow_cuts);
    for (unsigned i = 0; i < srow_name_count; i++) {
        if (!strncmp(srow_names[i], name, SROW_NAME - 1)) {
            ++srow_name_cuts[i];
            return;
        }
    }
    if (srow_name_count == SROW_NAMES) {
        ++srow_unnamed;
        return;
    }
    snprintf(srow_names[srow_name_count], SROW_NAME, "%s", name);
    srow_name_cuts[srow_name_count++] = 1;
}

/* ---- The rule ---- */

/* The length a method gives Lua for its row (0: nil). out[0] was 0 before the builder ran; n is the builder's answer. */
static int srow_done(const char *name, char *out, size_t capacity, int n) {
    if (n > 0 && (size_t)n < capacity) {
        return n;
    }
    if (capacity < sizeof(SROW_MARK) + 1 || !out[0]) {
        return 0;
    }
    out[capacity - 1] = 0;
    size_t have = strlen(out);
    if (have != capacity - 1 && !(n > 0 && (size_t)n >= capacity)) {
        return 0; /* room left: not a size question */
    }
    if (have > capacity - sizeof(SROW_MARK)) {
        have = capacity - sizeof(SROW_MARK);
    }
    memcpy(out + have, SROW_MARK, sizeof(SROW_MARK));
    srow_count(name);
    return (int)(have + sizeof(SROW_MARK) - 1);
}

/* ---- Status row ---- */

/* cuts=<all> names=<method>:<cuts>,... (- when none) more=<cuts of methods beyond the list>. */
static int srow_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_i64(&row, "cuts", InterlockedCompareExchange64(&srow_cuts, 0, 0));
    status_text(&row, "names", srow_name_count ? "" : "-");
    for (unsigned i = 0; status_fits(&row) && i < srow_name_count; i++) {
        status_append_text(&row, i ? "," : "");
        status_append_text(&row, srow_names[i]);
        status_append_text(&row, ":");
        status_append_u64(&row, srow_name_cuts[i]);
    }
    status_u64(&row, "more", srow_unnamed);
    return status_end(&row);
}
#endif
#else
#include "diagnostics/status_row/rust.h"
#endif
