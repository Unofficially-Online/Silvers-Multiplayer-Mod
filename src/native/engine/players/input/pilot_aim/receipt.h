/* Pilot aim, part: every aim of a leased gun folds into the fire receipt (pilot_fire), so an aim that differs
 * between clients parts the digest at its own tick; a hybrid slot's private aims stay out. The edges: the
 * last cone tests near the cone's edge, with their inputs, for the status row. */

/* ---- The fold and the edges ---- */

static paim_edge_row paim_edges[PAIM_EDGES];
static unsigned paim_edge_count;
/* The fold since the last receipt (frame thread) and the session's count of folded aims. */
static uint64_t paim_fold;
static unsigned paim_fold_count;
static LONG64 paim_fold_total;
static int hyb_slot_private(unsigned slot); /* determinism/attention/hybrid.h */

/* ---- Folding an aim ---- */

static uint64_t paim_float_bits(float f) {
    uint32_t b;
    memcpy(&b, &f, 4);
    return b;
}
static void paim_fold_note(unsigned slot, unsigned gun, unsigned path, unsigned answer, const float *out,
                           float cosine) {
    if (slot < 1 || slot > PILOT_SLOTS || hyb_slot_private(slot)) {
        return;
    }
    const uint64_t point = out ? (paim_float_bits(out[0]) << 32 | paim_float_bits(out[1])) : 0;
    const uint64_t rest = (out ? paim_float_bits(out[2]) : 0) << 32 | paim_float_bits(cosine);
    paim_fold += lockstep_seed(PAIM_FOLD_DOMAIN, stats.issued, (uint64_t)slot << 8 | gun,
                               (uint64_t)path << 1 | (answer != 0), point, rest);
    ++paim_fold_count;
    ++paim_fold_total;
}
static void paim_edge_note(unsigned slot, unsigned gun, float cosine, float cone) {
    const float off = cosine - cone;
    if (!(off < PAIM_EDGE && off > -PAIM_EDGE)) {
        return;
    }
    paim_edge_row *e = &paim_edges[paim_edge_count++ % PAIM_EDGES];
    e->tick = stats.issued;
    e->slot = slot;
    e->gun = gun;
    e->off = off;
    memcpy(e->origin, paim_last_origin, 12);
    memcpy(e->at, paim_last_at, 12);
}
/* The fire receipt's part (players/slots/pilot_fire.h): the aims since the last receipt, then a new fold. */
static uint64_t paim_receipt_take(void) {
    const uint64_t fold = paim_fold;
    paim_fold = 0;
    paim_fold_count = 0;
    return fold;
}
