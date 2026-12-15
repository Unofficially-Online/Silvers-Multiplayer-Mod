/* Script value lists for repeated sessions. Only the group list can be detached.
 * The caller must be at the start menu after the previous world finished shutting down. */
#pragma once

#define AGV_GROUP_HEAD 0x6cf2820u
#define AGV_GROUP_TAIL 0x6cf2838u
#define AGV_GROUP_PREV 0x28u
#define AGV_GROUP_NEXT 0x30u
#define AGV_GROUP_REFS 0x20u
#define AGV_GROUP_MEMBERS 0x38u
#define AGV_GROUP_VTABLE 0x2c082f0u
#define AGV_WALK_MAX 4000000u
#define AGV_KINDS 15u

typedef struct {
    const char *name;
    unsigned type, head, next, refs;
} agv_kind;
/* The save traversal order, list heads, next links and reference counters. */
static const agv_kind agv_kinds[AGV_KINDS] = {
        {"string", 0x54u, 0x6cf2878u, 0x10u, 0u},
        {"v56", 0x56u, 0x6cf2850u, 0x10u, 0u},
        {"group", 0x57u, AGV_GROUP_HEAD, AGV_GROUP_NEXT, AGV_GROUP_REFS},
        {"v58", 0x58u, 0x6cf2860u, 0x10u, 0u},
        {"v59", 0x59u, 0x6cf28a8u, 0x10u, 0u},
        {"v5a", 0x5au, 0x6cf28b8u, 0x10u, 0u},
        {"v5b", 0x5bu, 0x6cf28c8u, 0x10u, 0u},
        {"cue", 0x5cu, 0x6cf2810u, 0xc0u, 0xb0u},
        {"v5e", 0x5eu, 0x6cf2898u, 0x10u, 0u},
        {"v5f", 0x5fu, 0x6cf2830u, 0x10u, 0u},
        {"v60", 0x60u, 0x6cf2840u, 0x10u, 0u},
        {"v61", 0x61u, 0x6cf2800u, 0x10u, 0u},
        {"v64", 0x64u, 0x6cf19c8u, 0x10u, 0u},
        {"v65", 0x65u, 0x6cf2888u, 0x10u, 0u},
        {"aicontext", 0x66u, 0x6cf2808u, 0xb8u, 0xa8u},
};
/* The detached links point to storage owned by the pinned gate copy. */
static struct {
    __attribute__((aligned(16))) unsigned char dummy[64];
    uint32_t listed[AGV_KINDS], held[AGV_KINDS], cut[AGV_KINDS];
    uint32_t groups_detached, group_members, runs;
    const char *refused;
    uintptr_t region_lo, region_hi;
} agv;

static unsigned char *agv_read_pointer(const unsigned char *at) {
    unsigned char *p;
    memcpy(&p, at, sizeof(p));
    return p;
}
static void agv_write_pointer(unsigned char *at, const void *p) {
    memcpy(at, &p, sizeof(p));
}

static int agv_readable(const void *p, size_t bytes) {
    const uintptr_t a = (uintptr_t)p;
    if (!a || (a & 7u) || a < 0x10000u || a >= 0x7ffffffe0000ull) {
        return 0;
    }
    if (a >= agv.region_lo && a + bytes <= agv.region_hi) {
        return 1;
    }
    MEMORY_BASIC_INFORMATION m;
    if (VirtualQuery(p, &m, sizeof(m)) != sizeof(m) || m.State != MEM_COMMIT || !m.Protect ||
        (m.Protect & (PAGE_NOACCESS | PAGE_GUARD))) {
        return 0;
    }
    const uintptr_t lo = (uintptr_t)m.BaseAddress, hi = lo + m.RegionSize;
    if (a + bytes > hi) {
        return 0;
    }
    agv.region_lo = lo;
    agv.region_hi = hi;
    return 1;
}

static void agv_count(unsigned k) {
    const agv_kind *d = &agv_kinds[k];
    uint32_t n = 0, held = 0;
    const size_t span = (d->next > d->refs ? d->next : d->refs + 8u) + 8u;
    for (unsigned char *at = agv_read_pointer(X4P(d->head)); at; at = agv_read_pointer(at + d->next)) {
        if (n >= AGV_WALK_MAX || !agv_readable(at, span)) {
            agv.cut[k] = 1;
            break;
        }
        int32_t refs[2];
        memcpy(refs, at + d->refs, sizeof(refs));
        ++n;
        if (refs[0] > refs[1]) {
            ++held;
        }
    }
    agv.listed[k] = n;
    agv.held[k] = held;
}

/* Validate both ends and every backlink and type before changing any link. */
static int agv_groups_check(void) {
    unsigned char *const head = X4P(AGV_GROUP_HEAD), *const tail = X4P(AGV_GROUP_TAIL);
    if (!agv_readable(head, 8u) || !agv_readable(tail, 8u)) {
        agv.refused = "globals";
        return 0;
    }
    unsigned char *const first = agv_read_pointer(head), *const last = agv_read_pointer(tail);
    if (!first || !last) {
        if (first || last) {
            agv.refused = "ends";
            return 0;
        }
        return 1;
    }
    const unsigned char *const vtable = X4P(AGV_GROUP_VTABLE);
    unsigned char *before = NULL;
    uint32_t n = 0;
    for (unsigned char *at = first; at; at = agv_read_pointer(at + AGV_GROUP_NEXT)) {
        if (++n > AGV_WALK_MAX) {
            agv.refused = "count";
            return 0;
        }
        if (!agv_readable(at, AGV_GROUP_MEMBERS + 16u)) {
            agv.refused = "node";
            return 0;
        }
        if (agv_read_pointer(at) != vtable) {
            agv.refused = "vtable";
            return 0;
        }
        if (agv_read_pointer(at + AGV_GROUP_PREV) != before) {
            agv.refused = "link";
            return 0;
        }
        before = at;
    }
    if (before != last) {
        agv.refused = "tail";
        return 0;
    }
    return 1;
}

static uint32_t agv_detach_groups(void) {
    unsigned char *const head = X4P(AGV_GROUP_HEAD), *const tail = X4P(AGV_GROUP_TAIL);
    uint32_t n = 0, members = 0;
    unsigned char *at = agv_read_pointer(head);
    while (at && n < AGV_WALK_MAX) {
        unsigned char *const next = agv_read_pointer(at + AGV_GROUP_NEXT);
        const unsigned char *b = agv_read_pointer(at + AGV_GROUP_MEMBERS),
                            *e = agv_read_pointer(at + AGV_GROUP_MEMBERS + 8u);
        if (b && e > b) {
            members += (uint32_t)((size_t)(e - b) / sizeof(void *));
        }
        agv_write_pointer(head, next);
        if (next) {
            agv_write_pointer(next + AGV_GROUP_PREV, NULL);
        } else {
            agv_write_pointer(tail, NULL);
        }
        agv_write_pointer(at + AGV_GROUP_PREV, agv.dummy);
        agv_write_pointer(at + AGV_GROUP_NEXT, agv.dummy);
        ++n;
        at = next;
    }
    agv.groups_detached += n;
    agv.group_members += members;
    return n;
}

/* Unmapped RVAs can resolve to a different global on another build. Check the whole set first. */
static int agv_mapped(void) {
    const LONG before = x4_unmapped;
    for (unsigned k = 0; k < AGV_KINDS; k++) {
        (void)x4_rva(agv_kinds[k].head);
    }
    (void)x4_rva(AGV_GROUP_TAIL);
    (void)x4_rva(AGV_GROUP_VTABLE);
    return x4_unmapped == before;
}
