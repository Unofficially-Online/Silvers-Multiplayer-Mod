/* Join sref: a joiner's script positions and rotations keep the session's exact bits.
 * The save writes them as rounded text, so a joiner's load rebuilds values a few bits apart.
 * The saver notes each value its save writes; the joiner puts the noted bits where its load read the text.
 * Turn on: native_gate_join_sref. Diagnostic in the defaults file, but a join default: on in every play
 * session with joinable slots.
 * Limits: a value with no fitting note within 16 keeps the load's value. The Linux gate does not take part.
 * History: docs/native/history/join_sref.md */

#ifndef X4MP_RUST_JOIN_SREF /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * X4's two <ref> writers and two <ref> readers are called through one thunk slot while the save or load runs.
 * The notes are in the file's order on both sides. Each is checked against the value the text gave:
 * a rotation's elements within 1e-3, a position's within 0.2 mm and 1e-5 of the coordinate.
 * A note that does not fit is searched up to 16 notes ahead: a <ref> one side leaves out costs one value. */

/* Entry points.
 *   join_sref_save_begin(), join_sref_save_end(saved)   session/join/join.h, around the saver's join save
 *                                                       (its thread): the two writers' calls taken
 *   join_capture_sref(t)                                session/join/join_world.h, after the save: the notes
 *                                                       to the package
 *   join_sref_load_begin(s), join_sref_load_end()       session/join/join.h, around the joiner's load: the
 *                                                       readers' calls taken
 *   join_sref_hook(a, b, c)                             called by X4 through thunk slot JOIN_SREF_THUNK:
 *                                                       one of the four calls
 *   join_sref_restore()                                 core/gate.c at the stop
 *   join_sref_on                                        session/join/join_lua.h gate.join_sref(on) */

/* Switches and status (join defaults: tools/dev/native_gate_join_overlays.py JOIN_DEFAULT_ON).
 *   native_gate_join_sref   on with joinable slots; package section SREF (version 13)
 *   Status: the JOIN status fields sref= and sref_cap= (session/join/join.h). */

/* ---- The four calls and the state ---- */

#include "session/join/join_sref/types.h"
static int join_sref_on;
#include "session/join/join_sref/c_shared.h"
static volatile LONG join_sref_n, join_sref_over;
static volatile DWORD join_sref_thread; /* the saver's thread while its join save runs, 0 otherwise */
static int join_sref_saved; /* the last join save ran with both writers taken: its notes are the package's */
/* The joiner's load: where each kind of the package's notes stands. */
static uint32_t join_sref_rx_n, join_sref_rx_at[2];
static volatile LONG join_sref_reading;
static uint64_t join_sref_read[2], join_sref_set[2], join_sref_apart, join_sref_short, join_sref_skipped;
static unsigned join_sref_bytes(unsigned kind) {
    return kind == JOIN_SREF_ROT ? 48u : 16u;
}

/* ---- Saver: a note ---- */

/* The saver: one value a <ref> writer is given. */
static void join_sref_note(unsigned kind, const void *value) {
    if (!join_sref_thread || join_sref_thread != GetCurrentThreadId() || !join_sref_buf) {
        return;
    }
    const LONG at = InterlockedIncrement(&join_sref_n) - 1;
    if (at < 0 || at >= (LONG)JOIN_SREF_CAP) {
        InterlockedExchange(&join_sref_over, 1);
        return;
    }
    join_sref_rec *r = &join_sref_buf[at];
    memset(r, 0, sizeof(*r));
    r->kind = kind;
    if (!value || !read_local(value, r->value, join_sref_bytes(kind))) {
        InterlockedExchange(&join_sref_over, 1); /* a hole would shift every later note */
    }
}

/* ---- Joiner: a note's bits ---- */

/* Is the value the text gave the one this note was written from? Lanes 0-2 of each row. */
static int join_sref_fits(unsigned kind, const unsigned char *mine, const unsigned char *note) {
    const unsigned rows = kind == JOIN_SREF_ROT ? 3u : 1u;
    for (unsigned r = 0; r < rows; r++) {
        for (unsigned k = 0; k < 3u; k++) {
            float a, b;
            memcpy(&a, mine + 16u * r + 4u * k, 4);
            memcpy(&b, note + 16u * r + 4u * k, 4);
            const float bound = kind == JOIN_SREF_ROT ? 1e-3f : 2e-4f + 1e-5f * fabsf(b);
            if (!(fabsf(a - b) <= bound)) {
                return 0; /* also a NaN on either side */
            }
        }
    }
    return 1;
}
/* The joiner: the value a <ref> reader just built from the text takes its note's bits. */
static void join_sref_take(unsigned kind, void *out) {
    const unsigned k = kind - 1u, bytes = join_sref_bytes(kind);
    unsigned char mine[48];
    ++join_sref_read[k];
    if (!out || !read_local(out, mine, bytes)) {
        ++join_sref_apart;
        return;
    }
    uint32_t at = join_sref_rx_at[k];
    unsigned tried = 0;
    for (; at < join_sref_rx_n && tried < JOIN_SREF_AHEAD; at++) {
        if (join_sref_rx[at].kind != kind) {
            continue;
        }
        if (join_sref_fits(kind, mine, join_sref_rx[at].value)) {
            break;
        }
        ++tried;
    }
    if (at >= join_sref_rx_n || tried >= JOIN_SREF_AHEAD) {
        if (tried) {
            ++join_sref_apart;
        } else {
            ++join_sref_short;
        }
        return;
    } /* the place stays */
    join_sref_skipped += tried;
    join_sref_rx_at[k] = at + 1u;
    if (memcmp(mine, join_sref_rx[at].value, bytes)) {
        memcpy(out, join_sref_rx[at].value, bytes);
        ++join_sref_set[k];
    }
}

/* ---- Saver: the notes into the package ---- */

/* The saver's notes into its side table (after the join save, before the package is built). */
static void join_capture_sref(join_tables *t) {
    if (!join_sref_saved) {
        return;
    }
    join_sref_saved = 0;
    const LONG n = join_sref_n;
    if (n <= 0 || n > (LONG)JOIN_SREF_CAP || join_sref_over) {
        return;
    }
    t->sref = malloc((size_t)n * sizeof(*t->sref));
    if (!t->sref) {
        return;
    }
    memcpy(t->sref, join_sref_buf, (size_t)n * sizeof(*t->sref));
    t->nsref = (uint32_t)n;
}

#include "session/join/join_sref/c_kept.h"

/* ---- Around the save and the load ---- */

/* Around the saver's join save (its thread, inside the gate's boundary). */
static int join_sref_save_begin(void) {
    join_sref_saved = 0;
    if (!join_sref_on) {
        return 0;
    }
    if (!join_sref_buf) {
        join_sref_buf = malloc((size_t)JOIN_SREF_CAP * sizeof(join_sref_rec));
    }
    if (!join_sref_buf || !join_sref_install(0)) {
        return 0;
    }
    InterlockedExchange(&join_sref_n, 0);
    InterlockedExchange(&join_sref_over, 0);
    join_sref_thread = GetCurrentThreadId();
    return 1;
}
static void join_sref_save_end(int saved) {
    join_sref_thread = 0;
    join_sref_restore();
    join_sref_saved = saved && !join_sref_over;
}
/* Around the joiner's load. */
static void join_sref_load_begin(const join_tables *s) {
    join_sref_read[0] = join_sref_read[1] = join_sref_set[0] = join_sref_set[1] = join_sref_apart =
            join_sref_short = join_sref_skipped = 0;
    join_sref_rx = NULL;
    join_sref_rx_n = 0;
    join_sref_rx_at[0] = join_sref_rx_at[1] = 0;
    if (!join_sref_on || s->version < 13 || !s->nsref || !join_sref_install(1)) {
        return;
    }
    join_sref_rx = s->sref;
    join_sref_rx_n = s->nsref;
    InterlockedExchange(&join_sref_reading, 1);
}
static void join_sref_load_end(void) {
    InterlockedExchange(&join_sref_reading, 0);
    join_sref_restore();
    join_sref_rx = NULL;
    join_sref_rx_n = 0;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "session/join/join_sref/rust_check.h"
#endif
#else
#include "session/join/join_sref/rust.h"
#endif
