/* Pilot slots, part: P_k's construction by X4's factory, its seat pointers, and the seat's end. */

/* ---- The ship's controller chain ---- */
static int pslot_controller_has(unsigned char *ship, int cls, const void *which) {
    void *c = NULL;
    if (!read_local(ship + 0x200, &c, 8)) {
        return -1;
    }
    for (unsigned steps = 0; c && steps < 16; steps++) {
        void **vtable = *(void ***)c;
        if (which ? c == which : ((unsigned char (*)(void *, int))vtable[3])(c, cls) != 0) {
            return 1;
        }
        c = ((void *(*)(void *))vtable[20])(c);
    }
    return 0;
}
static int pslot_is(void *component, int cls) {
    void **vtable = *(void ***)component;
    return ((unsigned char (*)(void *, int))vtable[PSLOT_IS_CLASS])(component, cls) != 0;
}

/* ---- Construction ---- */

static int pslot_construct(unsigned k) {
    unsigned char *p1 = NULL, *made = NULL;
    pjoin_mark(k, PJOIN_CONSTRUCT, 0);
    const int ok = vps_make(pnat_base, &p1, &made);
    pjoin_mark(k, PJOIN_CONSTRUCT, 1);
    if (!ok) {
        return pslot_fail(vps_why);
    }
    if (pslot_p1 && p1 != pslot_p1) {
        return pslot_fail("p1_changed");
    }
    pslot_p1 = p1;
    pslots[k].player = made;
    return 1;
}
/* take-2: every slot enrolled by take (an absent one later, pslot_enroll_late). With all of them absent the
 * canonical player is latched from the singleton, as vps_make would have answered it. */
static int pslot_construct_all(uint64_t take) {
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (!(pslot_mask >> (k - 1) & 1u) || !pilot_slot_enrolled(k, take)) {
            continue;
        }
        if (!pslot_construct(k)) {
            return 0;
        }
    }
    if (!pslot_p1) {
        unsigned char *universe = NULL, *p1 = NULL;
        if (!read_local(X4B(pnat_base, VPL_UNIVERSE), &universe, 8) || !universe ||
            !read_local(universe + VPS_SINGLETON, &p1, 8) || !p1) {
            return pslot_fail("p1_unknown");
        }
        pslot_p1 = p1;
    }
    pslot_stage = "constructed";
    return 1;
}

/* ---- Seat pointers ---- */

/* P_k's seat: its parent and controlled-object vector while it holds the ship. */
static void pslot_seat_player(pslot_slot *s) {
    memcpy(s->saved_vector, s->player + 0x308, sizeof(s->saved_vector));
    void *vector[3] = {&s->vector[0], &s->vector[s->post + 1], &s->vector[s->post + 1]};
    memcpy(s->player + 0x308, vector, sizeof(vector));
    *(unsigned char *volatile *)(s->player + 0x70) = s->room;
}
/* Other modules at a seat's start and end. */
static void (*pslot_unplace)(unsigned char *player); /* pilot_foot_body: a parked body's mark off */
static void pfslot_chair_seat(unsigned k); /* pilot_foot_slots: the chair X4's seat activates */
static void phelm_seat(unsigned k);
static int
phelm_flush(unsigned k); /* players/slots/pilot_helm.h: the ship's NPC pilot (native_gate_pilot_helm) */
/* X4 holds this component in its parent's child table (+0xa8, buckets of 0x20 bytes of child pointers): it is
 * in the world tree, not seated by an upward pointer of ours. Bounded reads; 0 also when nothing can be
 * read. */
#define PSLOT_KIDS_TABLE 0xa8u
#define PSLOT_KIDS_BUCKETS 256u
#define PSLOT_KIDS_PER_BUCKET 4096u
static int pslot_listed(const unsigned char *component) {
    unsigned char *parent = NULL, *table = NULL, *begin = NULL, *end = NULL;
    if (!component || !read_local(component + 0x70, &parent, 8) || !parent ||
        !read_local(parent + PSLOT_KIDS_TABLE, &table, 8) || !table || !read_local(table + 8, &begin, 8) ||
        !read_local(table + 0x10, &end, 8) || !begin || end < begin || (size_t)(end - begin) % 0x20u ||
        (size_t)(end - begin) / 0x20u > PSLOT_KIDS_BUCKETS) {
        return 0;
    }
    for (unsigned char *b = begin; b < end; b += 0x20) {
        unsigned char *at = NULL, *last = NULL;
        if (!read_local(b, &at, 8) || !read_local(b + 8, &last, 8) || !at || last < at ||
            (size_t)(last - at) % 8u || (size_t)(last - at) / 8u > PSLOT_KIDS_PER_BUCKET) {
            continue;
        }
        for (unsigned char *p = at; p < last; p += 8u * 64u) {
            const unsigned char *kids[64];
            const size_t n = (size_t)(last - p) / 8u < 64u ? (size_t)(last - p) / 8u : 64u;
            if (!read_local(p, kids, 8u * n)) {
                break;
            }
            for (size_t i = 0; i < n; i++) {
                if (kids[i] == component) {
                    return 1;
                }
            }
        }
    }
    return 0;
}
/* The seat's end. A P_k that X4 holds in its parent's child table keeps its parent: a Player left in a child
 * list with no parent crashed X4's camera code. pilot_teleport takes such a P_k off with X4's own call
 * first. */
static volatile LONG64 pslot_unseat_kept;
static void pslot_unseat_player(pslot_slot *s) {
    if (pslot_unplace) {
        pslot_unplace(s->player);
    }
    if (pview_slot_player == s->player) {
        pview_slot_player = NULL;
    }
    if (pslot_listed(s->player)) {
        InterlockedIncrement64(&pslot_unseat_kept);
    } else {
        *(unsigned char *volatile *)(s->player + 0x70) = NULL;
    }
    s->walk_room = NULL;
    memcpy(s->player + 0x308, s->saved_vector, sizeof(s->saved_vector));
}
