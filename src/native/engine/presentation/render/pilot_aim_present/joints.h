/* Pilot aim present, part: the value slot's answers and a gun's joints with their limits. */

/* The value slot: this gun's presented joint while the table answers (frame thread, inside slot 10), else
 * X4's. */
static float paimp_value_answer(void *self) {
    if (paimp_active && GetCurrentThreadId() == ui_thread) {
        for (unsigned g = 0; g < paimp_gun_count; g++) {
            for (unsigned k = 0; k < paimp_guns[g].count; k++) {
                if (paimp_guns[g].j[k].at + PAIMP_VALUE_AT == (unsigned char *)self) {
                    ++paimp_values;
                    return paimp_guns[g].j[k].value;
                }
            }
        }
    }
    return paimp_value_original(self);
}
static float paimp_value_get(void *self) {
    return paimp_value_answer(self);
}
/* A joint's DOF entry as e20370 lays them out: groups (skeleton +0x10) one per chain, a chain's joint
 * definitions in order, each with its DOF entries, one joint per entry. 1 found. */
static int paimp_dof(unsigned char *gun, unsigned group, unsigned index, int *type, float *lo, float *hi) {
    unsigned char *def = NULL, *chains = NULL;
    uintptr_t cv[2] = {0, 0}, jv[2] = {0, 0};
    unsigned acc = 0;
    if (!read_local(gun + PAIMP_DEF, &def, 8) || !def || !read_local(def + PAIMP_CHAINS, &chains, 8)) {
        return 0;
    }
    if (!chains) {
        chains = X4P(PAIMP_NO_CHAINS);
    }
    if (!read_local(chains, cv, 16) || cv[1] < cv[0] || (cv[1] - cv[0]) % 0x18u ||
        group >= (cv[1] - cv[0]) / 0x18u) {
        return 0;
    }
    if (!read_local((void *)(cv[0] + group * 0x18u), jv, 16) || jv[1] < jv[0] || (jv[1] - jv[0]) % 8u ||
        (jv[1] - jv[0]) / 8u > 64u) {
        return 0;
    }
    for (uintptr_t at = jv[0]; at < jv[1]; at += 8u) {
        unsigned char *joint = NULL, *dofs = NULL;
        uintptr_t dv[2] = {0, 0};
        if (!read_local((void *)at, &joint, 8) || !joint || !read_local(joint + PAIMP_DOFS, &dofs, 8)) {
            return 0;
        }
        if (!dofs) {
            dofs = X4P(PAIMP_NO_DOFS);
        }
        if (!read_local(dofs, dv, 16) || dv[1] < dv[0] || (dv[1] - dv[0]) % 12u ||
            (dv[1] - dv[0]) / 12u > 6u) {
            return 0;
        }
        const unsigned n = (unsigned)((dv[1] - dv[0]) / 12u);
        if (index < acc + n) {
            struct {
                int32_t type;
                float lo, hi;
            } e;
            if (!read_local((void *)(dv[0] + (index - acc) * 12u), &e, 12)) {
                return 0;
            }
            *type = e.type;
            *lo = e.lo;
            *hi = e.hi;
            return 1;
        }
        acc += n;
    }
    return 0;
}
typedef struct {
    paimp_gun *g;
    int bad;
} paimp_collect_ctx;
static void paimp_collect_one(void *ctx, uint16_t group, uint16_t joint, unsigned char *at) {
    paimp_collect_ctx *c = (paimp_collect_ctx *)ctx;
    paimp_gun *g = c->g;
    paimp_joint *j;
    if (c->bad) {
        return;
    }
    if (g->count >= PAIMP_JOINTS) {
        c->bad = 1;
        return;
    }
    j = &g->j[g->count];
    memset(j, 0, sizeof(*j));
    j->at = at;
    if (!read_local(at + 0x08, &j->sim, 4) || !isfinite(j->sim) ||
        !paimp_dof(g->gun, group, joint, &j->type, &j->lo, &j->hi)) {
        c->bad = 1;
        return;
    }
    if (!isfinite(j->lo) || !isfinite(j->hi) || j->lo > j->hi) {
        j->lo = -3.14159265f;
        j->hi = 3.14159265f;
    }
    j->value = j->sim;
    ++g->count;
}
static int (*paimp_collect_override)(paimp_gun *); /* tests */
static int paimp_collect(paimp_gun *g) {
    if (paimp_collect_override) {
        return paimp_collect_override(g);
    }
    paimp_collect_ctx c = {g, 0};
    g->count = 0;
    const int walked = join_ikv_walk(g->gun, paimp_collect_one, &c);
    return walked == 1 && !c.bad && g->count;
}
static int paimp_rotation(const paimp_joint *j) {
    return j->type >= 4 && j->type <= 6;
}
