/* Decide who rides when a button is pressed. */
static int pflift_rider(unsigned k, uint64_t ship_id, double now, unsigned presser) {
    const double since = now - pflift_ground_at[k];
    return k == presser ||
           (ship_id && pflift_ground_ship[k] == ship_id && since >= 0.0 && since <= PFLIFT_RECENT);
}
/* Refuse a change out of the ship room only while the passenger rides. */
static int pflift_decide(unsigned k, unsigned char *old, unsigned char *room, double now, int placed, float x,
                         float z) {
    pflift_window *const w = &pflift[k];
    if (!w->room) {
        return 0;
    }
    if (!(now <= w->until)) {
        pflift_clear(k, 0);
        return 0;
    } /* the ride is over: X4's floor step decides again */
    if (placed && !w->anchored) {
        pflift_anchor(k, x, z);
    } else if (placed) {
        const float dx = x - w->x, dz = z - w->z;
        if (!(dx * dx + dz * dz <= PFLIFT_REACH * PFLIFT_REACH)) {
            pflift_clear(k, 1);
            return 0;
        } /* stepped off */
    }
    if (old != w->room || room == w->room) {
        return 0;
    }
    InterlockedIncrement64(&pflift_held);
    return 1;
}
/* A toggle can precede its animation. Use eight seconds until animation times are available. */
static double pflift_duration(double seconds) {
    return seconds > 0.0 && seconds < 60.0 ? seconds : PFLIFT_RIDE;
}
