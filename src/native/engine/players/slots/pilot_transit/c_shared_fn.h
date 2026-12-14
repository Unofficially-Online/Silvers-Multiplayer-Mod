/* players/slots/pilot_transit: X4's functions (ptran_pins, pres_use_image), or a test's (both builds). */
static struct {
    ptran_out_fn player_ship, controlled, cockpit;
    ptran_external_fn external;
    ptran_fx_fn fx;
    unsigned char *universe_at;
} ptran_fn;
