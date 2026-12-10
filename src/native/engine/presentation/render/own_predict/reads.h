/* Own predict, part: the engine reads of slot 6 (the slots' banks and stores, the published pose block).
 * Included by smooth.h at this spot (C) and by c_kept.h (Rust). */

/* ---- Engine reads (MoveWorker, slot 6) ---- */

/* The store offset of an image address in a slot's store (players/slots/pilot_slots.h order), or -1. */
static int opred_store_offset(unsigned address, unsigned size) {
    unsigned n = 0;
    for (unsigned i = 0; i < VPL_REGION_COUNT; i++) {
        const vpl_region *r = &vpl_regions[i];
        if (r->base != VPL_BASE_IMAGE || !(PSLOT_CLASSES >> r->cls & 1u)) {
            continue;
        }
        if (address >= r->offset && address + size <= r->offset + r->size) {
            return (int)(n + address - r->offset);
        }
        n += r->size;
    }
    return -1;
}
static int opred_bank_read(unsigned slot, unsigned address, void *out, unsigned size) {
    if (slot == 1) {
        return pnat_base && read_local(X4B(pnat_base, address), out, size);
    }
    if (slot < 2 || slot > PILOT_SLOTS || !pslots[slot].seated) {
        return 0;
    }
    int at = opred_store_offset(address, size);
    if (at < 0 || (unsigned)at + size > VPL_BLOCK_MAX) {
        return 0;
    }
    memcpy(out, pslots[slot].store + at, size);
    return 1;
}
/* 1 while the slot's autopilot flies, 0 not, 2 unread. */
static unsigned opred_autopilot(unsigned slot) {
    uint64_t target = 0;
    return opred_bank_read(slot, OPRED_BANK_AUTOPILOT, &target, 8) ? target != 0 : 2u;
}
/* The slot's processed channels after this tick's update and its flight control. */
static int opred_controls(unsigned slot, double u[OPRED_CHANNELS], unsigned *flight) {
    float rot[3], throttle, linear[3];
    unsigned char on = 0;
    if (!opred_bank_read(slot, OPRED_BANK_ROT, rot, sizeof(rot)) ||
        !opred_bank_read(slot, OPRED_BANK_THROTTLE, &throttle, 4) ||
        !opred_bank_read(slot, OPRED_BANK_LINEAR, linear, sizeof(linear)) ||
        !opred_bank_read(slot, OPRED_BANK_FLIGHT, &on, 1)) {
        return 0;
    }
    u[0] = rot[0];
    u[1] = rot[1];
    u[2] = rot[2];
    u[3] = throttle;
    u[4] = linear[0];
    u[5] = linear[1];
    u[6] = linear[2];
    for (unsigned c = 0; c < OPRED_CHANNELS; c++) {
        if (!isfinite(u[c])) {
            return 0;
        }
    }
    *flight = on != 0;
    return 1;
}
/* The published pose block [A] of a component: its parent (cached = live), the block's address and
 * its first 16 floats. */
static int opred_view(unsigned char *object, unsigned char **parent, unsigned char *volatile **at,
                      unsigned char **block, float pose[16]) {
    unsigned index = 2;
    unsigned char *cached = NULL, *live = NULL, *b = NULL;
    if (!object || !read_local(X4P(PREDICT_VIEW_INDEX), &index, 4) || index > 1) {
        return 0;
    }
    unsigned char *vc = object + PREDICT_VIEW_CACHE + index * PREDICT_VIEW_STRIDE;
    if (!read_local(vc, &cached, 8) || !read_local(object + 0x70, &live, 8) || !cached || cached != live ||
        !read_local(vc + PREDICT_VIEW_BLOCK, &b, 8) || !b || !read_local(b, pose, 16 * sizeof(float))) {
        return 0;
    }
    *parent = live;
    *block = b;
    if (at) {
        *at = (unsigned char *volatile *)(vc + PREDICT_VIEW_BLOCK);
    }
    return 1;
}
