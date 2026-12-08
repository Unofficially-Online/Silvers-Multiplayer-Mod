/* Sample profile, part: counting one sample, after the thread runs again. */

/* ---- Count tables ---- */

/* One count of key into an open-addressed table; a full table counts as dropped. */
static void sprof_count_add(sprof_count *table, unsigned size, uint32_t key, int step) {
    for (unsigned n = 0, h = (unsigned)(lockstep_mix(key) & (size - 1)); n < size;
         n++, h = (h + 1) & (size - 1)) {
        if (table[h].count && table[h].key != key) {
            continue;
        }
        table[h].key = key;
        ++table[h].count;
        if (step) {
            ++table[h].step;
        }
        return;
    }
    ++sprof_dropped;
}
static void sprof_inner_add(uint32_t key, int step) {
    sprof_count_add(sprof_inner, SPROF_INNER, key, step);
}

/* ---- The gate's own functions ---- */

/* kind=gate: the innermost gate function below the first X4 frame, with SPROF_GATE_CALLS when it is not the
 * leaf. The inner rows show the gate's time only as the X4 call site of its hook. */
#define SPROF_GATE 4096u /* power of two */
#define SPROF_GATE_CALLS 0x80000000u
static sprof_count sprof_gate[SPROF_GATE], sprof_gate_top[SPROF_TOP];
static unsigned sprof_gate_top_count;
/* kind=gatecaller: the innermost gate function and the gate function that called it, then that caller and its
 * own caller. Keyed (callee's index << 24) | caller RVA; callees are numbered as they come, at most 255. */
static sprof_count sprof_gate_caller[SPROF_GATE], sprof_gate_caller_top[SPROF_TOP];
static unsigned sprof_gate_caller_top_count;
static uint32_t sprof_leaves[256];
static unsigned sprof_leaf_count;
/* A callee's number for the gatecaller key; 255 when the list is full. */
static unsigned sprof_leaf_index(uint32_t rva) {
    for (unsigned i = 0; i < sprof_leaf_count; i++) {
        if (sprof_leaves[i] == rva) {
            return i;
        }
    }
    if (sprof_leaf_count < 255) {
        sprof_leaves[sprof_leaf_count] = rva;
        return sprof_leaf_count++;
    }
    return 255;
}

/* ---- One sample ---- */

/* A running build's X4 RVA as X4 9.00's; 0 when 9.00 has no counterpart. */
static uint32_t sprof_rva900(uint32_t rva) {
    const size_t r = x4_rva900(rva);
    return r == X4_NO_RVA || r >= SPROF_SITE ? 0u : (uint32_t)r;
}
/* After the thread runs again: classify and count one sample. *out_seen: its marks; *innermost: its inner
 * key, 0 when none. */
static void sprof_tally(const uintptr_t *pcs, unsigned n, int why, int step, uint64_t *out_seen,
                        uint32_t *innermost) {
    *out_seen = 0;
    *innermost = 0;
    ++sprof_samples;
    if (step) {
        ++sprof_step;
    }
    if (!n) {
        ++sprof_unwalked;
        return;
    }
    ++sprof_walked;
    sprof_frames += n;
    if (why == 1) {
        ++sprof_truncated;
    }
    const unsigned leaf = sprof_module_of(pcs[0]);
    if (leaf == UINT_MAX) {
        ++sprof_leaf_unknown;
    } else if (leaf == sprof_x4) {
        ++sprof_leaf_x4;
    } else if (leaf == sprof_self) {
        ++sprof_leaf_gate;
    } else {
        ++sprof_leaf_other;
    }
    if (sprof_x4 == UINT_MAX) {
        return;
    }
    const sprof_module *x4 = &sprof_modules[sprof_x4];
    if (sprof_self != UINT_MAX) {
        const sprof_module *g = &sprof_modules[sprof_self];
        for (unsigned i = 0; i < n; i++) {
            if (pcs[i] >= x4->base && pcs[i] < x4->end) {
                break;
            }
            if (pcs[i] < g->base || pcs[i] >= g->end) {
                continue;
            }
            const RUNTIME_FUNCTION *f = sprof_entry(g, i ? pcs[i] - 1 : pcs[i]);
            const uint32_t owner = f ? sprof_owner(g, f) : (uint32_t)(pcs[i] - g->base);
            sprof_count_add(sprof_gate, SPROF_GATE, (owner & ~SPROF_GATE_CALLS) | (i ? SPROF_GATE_CALLS : 0u),
                            step);
            /* two caller rows, so a helper such as read_local shows who called it */
            uint32_t callee = owner;
            unsigned pairs = 0;
            for (unsigned j = i + 1; j < n && pairs < 2; j++) {
                if (pcs[j] >= x4->base && pcs[j] < x4->end) {
                    break;
                }
                if (pcs[j] < g->base || pcs[j] >= g->end) {
                    continue;
                }
                const RUNTIME_FUNCTION *cf = sprof_entry(g, pcs[j] - 1);
                const uint32_t caller = cf ? sprof_owner(g, cf) : (uint32_t)(pcs[j] - g->base);
                if (caller == callee) {
                    continue;
                }
                sprof_count_add(sprof_gate_caller, SPROF_GATE,
                                (sprof_leaf_index(callee) << 24) | (caller & 0xffffffu), step);
                callee = caller;
                ++pairs;
            }
            break;
        }
    }
    uint64_t seen = 0;
    int inner = 0;
    for (unsigned i = 0; i < n; i++) {
        if (pcs[i] < x4->base || pcs[i] >= x4->end) {
            continue;
        }
        const RUNTIME_FUNCTION *f = sprof_entry(x4, i ? pcs[i] - 1 : pcs[i]);
        /* marks and rows name X4 9.00 RVAs: a later build's go through its map (x4/builds.h) */
        const uint32_t owner = f ? sprof_rva900(sprof_owner(x4, f)) : 0;
        if (!inner) {
            inner = 1;
            *innermost = i ? SPROF_SITE | sprof_rva900((uint32_t)(pcs[i] - x4->base)) : owner;
            sprof_inner_add(*innermost, step);
        }
        if (owner) {
            for (unsigned k = 0; k < SPROF_MARKS && k < 64; k++) {
                if (sprof_marks[k].rva == owner) {
                    seen |= 1ULL << k;
                }
            }
        }
    }
    for (unsigned k = 0; k < SPROF_MARKS && k < 64; k++) {
        if ((seen >> k) & 1u) {
            ++sprof_marks[k].count;
            if (step) {
                ++sprof_marks[k].step;
            }
        }
    }
    *out_seen = seen;
}
