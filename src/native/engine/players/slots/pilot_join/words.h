/* Pilot join, part: the seats' flags, the players' and the controllers' own words that a load does not
 * restore. */

/* The pilot tables a joiner needs at T+1 (pilot_state, steps R3 and R4).
 * Named blobs, each the raw bytes of a table of this build (both sides run the same build; the package's
 * build pins say so): "v1|<name>=<hex>|...". Ring entries only for apply ticks after T (captured before T, in
 * rows the joiner's catch-up permits do not carry). Pointers never travel: the slots' frames hold portable
 * targets; a seat's store is X4's own control banks (players/slots/virtual_players.h vpl_regions: values, the
 * autopilot target compared live first). */
typedef struct {
    const char *name;
    void *data;
    size_t size;
} pjoin_blob;
static unsigned char
        pjoin_seat_flags[PILOT_SLOTS + 1]
                        [16]; /* authority, assist[2], agent_mode, no_highway, throttle, length */
static void pjoin_seat_pack(unsigned k) {
    unsigned char *f = pjoin_seat_flags[k];
    const pslot_slot *s = &pslots[k];
    memset(f, 0, 16);
    f[0] = s->authority;
    f[1] = s->assist[0];
    f[2] = s->assist[1];
    f[3] = s->agent_mode;
    f[4] = s->no_highway;
    memcpy(f + 5, &s->throttle, 4);
    memcpy(f + 9, &s->length, 4);
}
/* P_k's own fields that the resume's rebuild (vps_make) starts at their defaults: +0x6a08 (a flag at
 * +0x6a0c), +0x6e48 and +0x6e50 (two times; -1.0 on a new player). Values only, written into the rebuilt P_k
 * after its seat. */
static const unsigned pjoin_pk_offsets[3] = {0x6a08u, 0x6e48u, 0x6e50u};
static uint64_t pjoin_pk_fields[PILOT_SLOTS + 1][3];
static void pjoin_pk_pack(void) {
    memset(pjoin_pk_fields, 0, sizeof(pjoin_pk_fields));
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        for (unsigned i = 0; pslots[k].player && i < 3; i++) {
            if (!read_local(pslots[k].player + pjoin_pk_offsets[i], &pjoin_pk_fields[k][i], 8)) {
                pjoin_pk_fields[k][i] = 0;
            }
        }
    }
}
static void pjoin_pk_unpack(unsigned k) {
    for (unsigned i = 0; pslots[k].player && i < 3; i++) {
        memcpy(pslots[k].player + pjoin_pk_offsets[i], &pjoin_pk_fields[k][i], 8);
    }
}
/* The slots' PlayerControllers' own values that a load recreates from <movement class="player"> without them;
 * which words and why: docs/native/history/pilot_join.md. Values only, slot 1's (X4's own controller) and
 * each seated slot k's, written at the resume once the controllers exist. Not the listener ID, the counters,
 * the indices nor the container +0x2b0..+0x318. */
static const unsigned short pjoin_pctl_offsets[] = {
        0x58,  0x60,  0x68,  0x70,  0x78,  0x80,  0x88,  0x90,  0x98,  0xc0,  0xc8,  0xd0,  0xd8,
        0xe0,  0xe8,  0xf0,  0x100, 0x108, 0x110, 0x118, 0x120, 0x128, 0x130, 0x138, 0x1c0, 0x1c8,
        0x220, 0x228, 0x230, 0x238, 0x240, 0x248, 0x250, 0x258, 0x260, 0x268, 0x270, 0x278, 0x2b8,
        0x2f8, 0x320, 0x328, 0x330, 0x338, 0x340, 0x348, 0x350, 0x358, 0x3a8, 0x3b8, 0x3c0, 0x3e8,
        0x3f0, 0x3f8, 0x400, 0x408, 0x410, 0x418, 0x420, 0x428, 0x430, 0x438, 0x440, 0x448, 0x450,
        0x458, 0x460, 0x468, 0x470, 0x478, 0x480, 0x488, 0x490, 0x498, 0x4a0, 0x4d8, 0x4e0, 0x530,
        0x538, 0x540, 0x548, 0x550, 0x558, 0x560, 0x568, 0x570, 0x578, 0x5c8, 0x5d0, 0x5d8, 0x5e0,
        0x5e8, 0x5f0, 0x5f8, 0x600, 0x608, 0x610, 0x618, 0x6f8, 0x700, 0x708, 0x710};
#define PJOIN_PCTL_WORDS (sizeof(pjoin_pctl_offsets) / sizeof(*pjoin_pctl_offsets))
static uint64_t pjoin_pctl[PILOT_SLOTS + 1][PJOIN_PCTL_WORDS + 1]; /* [k][0]: 1 when carried */
static unsigned char *pjoin_pctl_of(unsigned k) {
    return k == 1 ? pnat_controller : (k <= PILOT_SLOTS ? pslots[k].controller : NULL);
}
static void pjoin_pctl_pack(void) {
    memset(pjoin_pctl, 0, sizeof(pjoin_pctl));
    for (unsigned k = 1; k <= PILOT_SLOTS; k++) {
        unsigned char *c = pjoin_pctl_of(k);
        int ok = c != NULL;
        for (unsigned i = 0; ok && i < PJOIN_PCTL_WORDS; i++) {
            ok = read_local(c + pjoin_pctl_offsets[i], &pjoin_pctl[k][i + 1], 8);
        }
        if (ok) {
            pjoin_pctl[k][0] = 1;
        } else {
            memset(pjoin_pctl[k], 0, sizeof(pjoin_pctl[k]));
        }
    }
}
/* Diagnostic (gate.pilot_dump which 5 and 6, native_gate_pilot_dump_tick): each slot controller's first
 * PJOIN_SNAP bytes just before and just after the resume writes this blob, to set against the session's
 * controller at T. */
#define PJOIN_SNAP 0x800u
static unsigned char pjoin_snap[2][PILOT_SLOTS + 1][PJOIN_SNAP];
static int pjoin_snap_ok[2][PILOT_SLOTS + 1];
/* Some words go to slot 1 only: a rebuilt slot k's controller builds its containers in its first update, and
 * with those words its transforms came out far from the session's. Of them the three double quaternions are
 * the ULP candidates; native_gate_join_slotk_quats lets them through for slot k as well. */
static int pjoin_pctl_quat(unsigned short at) {
    return (at >= 0x428 && at < 0x448) || (at >= 0x530 && at < 0x550) || (at >= 0x5d0 && at < 0x5f0);
}
/* native_gate_join_slotk_words = mask (experiment): the slot-1-only word groups slot k takes as well. Bits: 1
 * the three double quaternions, 2 the step's dt +0x3c0, 4 +0x3f8..+0x420, 8 +0x4d8/+0x4e0, 16 the factors
 * +0x6f8..+0x710, 32 the transform copy +0x320..+0x358. */
static unsigned pjoin_pctl_group(unsigned short at) {
    if (pjoin_pctl_quat(at)) {
        return 1u;
    }
    if (at == 0x3c0) {
        return 2u;
    }
    if (at >= 0x3f8 && at <= 0x420) {
        return 4u;
    }
    if (at == 0x4d8 || at == 0x4e0) {
        return 8u;
    }
    if (at >= 0x6f8 && at <= 0x710) {
        return 16u;
    }
    if (at >= 0x320 && at <= 0x358) {
        return 32u;
    }
    return 0u;
}
static int pjoin_pctl_slot1_only(unsigned short at) {
    if (pjoin_slotk_quats && pjoin_pctl_quat(at)) {
        return 0;
    }
    if (pjoin_slotk_mask & pjoin_pctl_group(at)) {
        return 0;
    }
    return (at >= 0x320 && at <= 0x358) || at == 0x3c0 || (at >= 0x3f8 && at <= 0x430) || at == 0x440 ||
           at == 0x4d8 || at == 0x4e0 || at == 0x530 || at == 0x538 || at == 0x548 || at == 0x5d0 ||
           at == 0x5d8 || at == 0x5e8 || (at >= 0x6f8 && at <= 0x710);
}
static void pjoin_pctl_unpack(unsigned k) {
    unsigned char *c = pjoin_pctl_of(k);
    if (!c || !pjoin_pctl[k][0]) {
        return;
    }
    if (k <= PILOT_SLOTS) {
        pjoin_snap_ok[0][k] = read_local(c, pjoin_snap[0][k], PJOIN_SNAP);
    }
    for (unsigned i = 0; i < PJOIN_PCTL_WORDS; i++) {
        if (k == 1 || !pjoin_pctl_slot1_only(pjoin_pctl_offsets[i])) {
            memcpy(c + pjoin_pctl_offsets[i], &pjoin_pctl[k][i + 1], 8);
        }
    }
    if (k <= PILOT_SLOTS) {
        pjoin_snap_ok[1][k] = read_local(c, pjoin_snap[1][k], PJOIN_SNAP);
    }
}
static void pjoin_seat_unpack(unsigned k) {
    const unsigned char *f = pjoin_seat_flags[k];
    pslot_slot *s = &pslots[k];
    s->authority = f[0];
    s->assist[0] = f[1];
    s->assist[1] = f[2];
    s->agent_mode = f[3];
    s->no_highway = f[4];
    memcpy(&s->throttle, f + 5, 4);
    memcpy(&s->length, f + 9, 4);
}
