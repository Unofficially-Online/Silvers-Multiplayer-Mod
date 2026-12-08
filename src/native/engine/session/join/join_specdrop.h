/* Join specdrop: a joiner drops the load's one-shot view cache requests before its first frame.
 * The load leaves such a request on every component, so the joiner's first frame republishes them all.
 * Use it only to test whether that republication parts a late join from the session.
 * Turn on: native_gate_join_specdrop = true, off by default (diagnostic); meant for native_gate_join_pend.
 * Limits: only posed components whose session record has no one-shot request; never frees an entry.
 * History: docs/native/history/join_specdrop.md */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in session/join/lua/join_specdrop_lua.h.
 *   join_admit_specdrop(s, mine)      session/join/join_world.h: the admission, after SPEC and VIEWK,
 *                                     before PEND (main thread, once per join)
 *   join_specdrop_status(out, size)   the specdrop fields of the probe's JOIN_ADMITTED line
 *                                     (gate.join_specdrop_status) */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_join_specdrop   diagnostic, default off; not in the join defaults: gate.join_specdrop(1)
 *   Status: join_specdrop_status, " specdrop=on:lists:cleared:session:unposed:unread". */

#ifndef LOCKSTEP_JOIN_SPECDROP_H
#define LOCKSTEP_JOIN_SPECDROP_H
#include <stddef.h>

/* ---- State (main thread, at the admission) ---- */

#define JOIN_SPECDROP_KIND 7u
static int join_specdrop_on;
/* The last admission's counts: lists with a due entry, entries cleared, kept for the session, unposed,
 * unread. */
static uint64_t join_specdrop_lists, join_specdrop_cleared, join_specdrop_session, join_specdrop_unposed,
        join_specdrop_unread;

/* ---- Session lookup ---- */

/* Whether the session's SPEC records (sorted by portable ID, then kind) hold this kind for this component. */
static int join_specdrop_session_has(const join_tables *s, uint64_t portable, uint32_t kind) {
    uint32_t lo = 0, hi = s->nspec;
    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2u;
        const join_spec_rec *r = &s->spec[mid];
        if (r->portable < portable || (r->portable == portable && r->kind < kind)) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    return lo < s->nspec && s->spec[lo].portable == portable && s->spec[lo].kind == kind;
}

/* ---- Admission ---- */

/* Clears the flags of the load's one-shot entries on every posed component the session holds none for. */
static void join_admit_specdrop(const join_tables *s, const join_tables *mine) {
    join_specdrop_lists = join_specdrop_cleared = join_specdrop_session = join_specdrop_unposed =
            join_specdrop_unread = 0;
    if (!join_specdrop_on || s->version < 13) {
        return;
    }
    for (uint32_t i = 0; i < mine->nids; i++) {
        unsigned char *object = mine->ids[i].portable ? join_object(mine->ids[i].runtime) : NULL, *at = NULL,
                      *p0 = NULL, *p1 = NULL;
        join_spec_entry e[JOIN_SPEC_MAX];
        if (!object) {
            continue;
        }
        const int n = join_spec_read(object, e, &at);
        if (n < 0) {
            ++join_specdrop_unread;
            continue;
        }
        int due = 0;
        for (int m = 0; m < n; m++) {
            due |= e[m].kind == JOIN_SPECDROP_KIND && e[m].flags;
        }
        if (!due) {
            continue;
        }
        ++join_specdrop_lists;
        if (join_specdrop_session_has(s, mine->ids[i].portable, JOIN_SPECDROP_KIND)) {
            ++join_specdrop_session;
            continue;
        }
        if (!join_read(object + JOIN_PEND_VIEW_POSE, &p0, 8) ||
            !join_read(object + JOIN_PEND_VIEW_POSE + 0x80u, &p1, 8) || !p0 || !p1) {
            ++join_specdrop_unposed;
            continue;
        } /* a view the engine has yet to publish once keeps its publication */
        for (int m = 0; m < n; m++) {
            const uint32_t zero = 0;
            if (e[m].kind != JOIN_SPECDROP_KIND || !e[m].flags) {
                continue;
            }
            if (join_poke((uintptr_t)(at + (size_t)m * sizeof(join_spec_entry) +
                                      offsetof(join_spec_entry, flags)),
                          &zero, 4)) {
                ++join_specdrop_cleared;
            }
        }
    }
}

/* ---- Status ---- */

static int join_specdrop_status(char *out, size_t capacity) {
    return snprintf(out, capacity, " specdrop=%d:%llu:%llu:%llu:%llu:%llu", join_specdrop_on,
                    (unsigned long long)join_specdrop_lists, (unsigned long long)join_specdrop_cleared,
                    (unsigned long long)join_specdrop_session, (unsigned long long)join_specdrop_unposed,
                    (unsigned long long)join_specdrop_unread);
}
#endif
