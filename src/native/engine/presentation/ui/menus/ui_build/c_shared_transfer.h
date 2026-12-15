/* A joiner needs every part. Wait while any slot has a partial batch. */

static unsigned uibuild_in_flight(void) {
    if (!uibuild_armed) {
        return 0;
    }
    for (unsigned k = 0; k < PILOT_SLOTS; k++) {
        if (uibuild_rx_slot[k].state == UIBUILD_RX_PARTS) {
            return k + 1;
        }
    }
    return 0;
}
