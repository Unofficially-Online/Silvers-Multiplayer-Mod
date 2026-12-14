/* Virtual players, kept C part (C in both builds; the Rust build includes it after its shell): arming the
 * 'construct' spike. */

/* gate.virtual_players('construct', tick): 'observe' plus the spike; an identical
 * rerun after a loading-UI reload succeeds, any other combination is refused. */
static int vps_arm(uint64_t tick) {
    if (tick < 2 || tick > 18000) {
        return 0;
    }
    if (vps_mode) {
        return vpl_armed && vps_tick == tick;
    }
    if (vpl_armed || !vps_pins() || !vpl_arm()) {
        return 0;
    }
    vps_create = (vps_create_fn)(X4P(VPS_FACTORY));
    vps_rng_word = vps_tls_rng;
    vps_mode = 1;
    vps_tick = tick;
    vps_stage = "waiting";
    vps_why = "-";
    return 1;
}
