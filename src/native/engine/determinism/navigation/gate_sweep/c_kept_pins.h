/* Gate sweep, kept C part (both builds; RESHAPE CORE-REQUESTS "gate_sweep"): the pins (three functions and
 * the gate's two vtable entries) and X4's functions into gsw_fn. */

static int gsw_pins(void) {
    static const struct {
        unsigned rva, size;
        const char *sha;
    } pins[] = {{GSW_UPDATE, 0x40u, GSW_UPDATE_SHA},
                {GSW_TRIGGER, GSW_TRIGGER_SIZE, GSW_TRIGGER_SHA},
                {GSW_GTR, 0x40u, GSW_GTR_SHA}};
    for (unsigned i = 0; i < sizeof(pins) / sizeof(*pins); i++) {
        if (!hash_ok(X4P(pins[i].rva), pins[i].size, pins[i].sha)) {
            pin_failed_rva = pins[i].rva;
            return 0;
        }
    }
    void *const *vt = (void *const *)(void *)X4P(GSW_GATE_VT);
    if (vt[GSW_UPDATE_SLOT] != (void *)X4P(GSW_UPDATE) || vt[GSW_TRIGGER_SLOT] != (void *)X4P(GSW_TRIGGER)) {
        pin_failed_rva = GSW_GATE_VT;
        return 0;
    }
    gsw_fn.update = (gsw_update_fn)(void *)X4P(GSW_UPDATE);
    gsw_fn.trigger = (gsw_trigger_fn)(void *)X4P(GSW_TRIGGER);
    gsw_fn.gtr = (gsw_gtr_fn)(void *)X4P(GSW_GTR);
    gsw_fn.now = gsw_now_native;
    gsw_fn.tick = gsw_tick_native;
    gsw_fn.is_class = gsw_is_class_native;
    gsw_fn.disc = gsw_disc_native;
    return 1;
}
