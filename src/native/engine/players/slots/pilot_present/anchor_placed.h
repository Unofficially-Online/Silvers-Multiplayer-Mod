/* Pilot present, part: whether the HUD's anchor already follows the scope (C in both builds: its callers pass
 * a slot record, which the Rust shell cannot spell yet; CORE-REQUESTS.md). */

/* Under the player (camera_anchor_scene in a save, or the player itself when the ship has no room) or in
 * the room: the anchor follows the scope without a connection. */
static int pres_anchor_placed(unsigned char *universe, const pslot_slot *s) {
    for (unsigned i = 0; i < 2; i++) {
        unsigned char *at = NULL;
        if (!read_local(universe + PRES_UI_ANCHOR + 8 * i, &at, 8) || !at) {
            continue;
        }
        for (unsigned step = 0; at && step < 4; step++) {
            if (!read_local(at + PRES_PARENT, &at, 8)) {
                break;
            }
            if (at == pslot_at(s) || (at && at == pslot_p1)) {
                return 1;
            }
        }
    }
    return 0;
}
