/* Pilot aim present, part: slot 10: the table up while X4 draws; the dot carried onto the drawn gun. */

static void paimp_note_dofs(const paimp_gun *g) {
    int n = 0;
    if (paimp_dofs_seen[0] != '-') {
        return;
    }
    for (unsigned k = 0; k < g->count && n >= 0 && (size_t)n < sizeof(paimp_dofs_seen); k++) {
        n += snprintf(paimp_dofs_seen + n, sizeof(paimp_dofs_seen) - (size_t)n, "%s%d:%.4f:%.4f",
                      k ? "," : "", g->j[k].type, (double)g->j[k].lo, (double)g->j[k].hi);
    }
}
/* Slot 10, before the original (frame thread): this client's own guns at the aim of its sample now. 1 when
 * the table is up. */
static int paimp_enter(void) {
    if (!paimp_armed || !paim_armed || GetCurrentThreadId() != ui_thread || paimp_active) {
        return 0;
    }
    const unsigned slot = paimp_own();
    void *space = NULL;
    paimp_gun_count = 0;
    ++paimp_frames;
    if (slot < 1 || slot > PILOT_SLOTS || !pfire_slots[slot - 1].leased) {
        return 0;
    }
    if (!paimp_fresh() || !(space = paimp_space(slot))) {
        ++paimp_stale;
        return 0;
    }
    const pfire_slot *f = &pfire_slots[slot - 1];
    paimp_refresh(slot);
    paimp_active = 1;
    for (unsigned i = 0; i < f->count && i < PFIRE_GUNS; i++) {
        const pfire_gun *pg = &f->guns[i];
        if (pg->foreign || !pg->object) {
            continue;
        }
        paimp_gun *g = &paimp_guns[paimp_gun_count];
        memset(g, 0, sizeof(*g));
        g->gun = pg->object;
        ++paimp_guns_seen;
        if (!paimp_collect(g)) {
            ++paimp_shape;
            continue;
        }
        paimp_note_dofs(g);
        float aim[3], local[3];
        int locked = 0;
        ++paimp_gun_count; /* in the table from here: its values answer the solve's trial reads */
        if (!paimp_aim_now(slot, g->gun, space, aim, &locked)) {
            g->count = 0;
            ++paimp_rest;
            continue;
        } /* at rest: as simulated */
        g->locked = locked;
        if (!paimp_to_gun(g->gun, space, aim, local) || !paimp_ik(g, local)) {
            g->count = 0;
            ++paimp_unsolved;
            continue;
        }
        g->shown = 1;
        ++paimp_shown;
        if (locked) {
            ++paimp_locks;
        } else {
            ++paimp_points;
        }
        if (paimp_gun_count == 1) {
            paimp_last.tick = stats.issued;
            paimp_last.count = g->count;
            paimp_last.locked = locked;
            for (unsigned k = 0; k < g->count; k++) {
                paimp_last.shown[k] = g->j[k].value;
                paimp_last.sim[k] = g->j[k].sim;
            }
        }
    }
    if (!paimp_gun_count) {
        paimp_active = 0;
        return 0;
    }
    return 1;
}
static void paimp_leave(int entered) {
    if (entered) {
        paimp_active = 0;
        paimp_gun_count = 0;
    }
}
/* The dot's place (81d700) for the dot's draw: X4's, then from the simulated gun's frame into the drawn
 * gun's. */
static void paimp_dot(void *gun, float *out, void *space) {
    paimp_fn.place(gun, out, space);
    _Alignas(16) float sim[16], drawn[16];
    float local[3], at[3];
    double now = 0;
    if (!paimp_armed || !gun || !space || !pstk_fn.transform || !paimp_fn.gtr ||
        GetCurrentThreadId() != ui_thread || !InterlockedCompareExchange(&render_rng_in_slot, 0, 0)) {
        return;
    }
    if (!pfire_now(&now)) {
        ++paimp_dots_refused;
        return;
    }
    pstk_identity(sim);
    paimp_fn.gtr(gun, sim, now, space, 0);
    pstk_identity(drawn);
    pstk_fn.transform(gun, drawn, space, 0);
    const float d[3] = {out[0] - sim[0], out[1] - sim[1], out[2] - sim[2]};
    local[0] = paim_dot(d, sim + 4);
    local[1] = paim_dot(d, sim + 8);
    local[2] = paim_dot(d, sim + 12);
    for (unsigned i = 0; i < 3; i++) {
        at[i] = local[0] * drawn[4 + i] + local[1] * drawn[8 + i] + local[2] * drawn[12 + i] + drawn[i];
    }
    if (!isfinite(at[0]) || !isfinite(at[1]) || !isfinite(at[2])) {
        ++paimp_dots_refused;
        return;
    }
    const double m[3] = {(double)at[0] - out[0], (double)at[1] - out[1], (double)at[2] - out[2]},
                 moved = sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
    memcpy(out, at, 12);
    ++paimp_dots;
    paimp_dot_sum += moved;
    if (moved > paimp_dot_max) {
        paimp_dot_max = moved;
    }
}
#include "presentation/render/pilot_aim_present/c_kept.h"
