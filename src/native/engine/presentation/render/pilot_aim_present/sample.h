/* Pilot aim present, part: this client's latest aim, as captured, turned by the cursor's ray in every drawn
 * frame. */

static unsigned paimp_own(void) {
    return paimp_own_override ? paimp_own_override() : paim_own_slot();
}
/* X4's ray through the cursor, PAIMP_RAY long, in the slot's ship's frame. */
#define PAIMP_RAY 100000.0f
static int paimp_ray(unsigned slot, float out[3]) {
    unsigned char *ship = slot >= 1 && slot <= PILOT_SLOTS ? pilot_slots[slot - 1].object : NULL,
                  *player = ship ? (unsigned char *)uirep_slot_player(slot) : NULL;
    _Alignas(16) float p[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    if (!ship || !player || !pstk_fn.ray) {
        return 0;
    }
    pstk_fn.ray(player, p, ship, 0);
    if (!isfinite(p[0]) || !isfinite(p[1]) || !isfinite(p[2])) {
        return 0;
    }
    memcpy(out, p, 12);
    return 1;
}
/* One slot 10 call: the sample where the cursor is now (the point keeps its distance). */
static void paimp_refresh(unsigned slot) {
    float ray[3];
    if (!paimp_sample.ray_ok || !pstk_focused() || !paimp_ray(slot, ray)) {
        memcpy(paimp_sample.now, paimp_sample.point, 12);
        return;
    }
    const float share = sqrtf(paim_dot(paimp_sample.point, paimp_sample.point)) / PAIMP_RAY;
    int moved = 0;
    for (unsigned i = 0; i < 3; i++) {
        const float d = ray[i] - paimp_sample.ray[i];
        paimp_sample.now[i] = paimp_sample.point[i] + share * d;
        if (fabsf(d) > PAIMP_RAY * 1e-4f) {
            moved = 1;
        }
    }
    if (moved) {
        ++paimp_refreshed;
    }
}
/* The capture (paim_take) of this client's own slot: its latest aim, as sampled. */
static void paimp_note_sample(unsigned slot, const float aim[3], unsigned char steer) {
    if (!paimp_armed || slot != paimp_own()) {
        return;
    }
    memcpy(paimp_sample.point, aim, 12);
    memcpy(paimp_sample.now, aim, 12);
    paimp_sample.ray_ok = !paim_script_on && paimp_ray(slot, paimp_sample.ray);
    paimp_sample.steer = steer;
    paimp_sample.tick = stats.issued;
    paimp_sample.valid = 1;
    ++paimp_samples;
}
static int paimp_fresh(void) {
    return paimp_sample.valid && paimp_sample.tick <= stats.issued &&
           stats.issued - paimp_sample.tick <= PAIMP_SAMPLE_AGE;
}
