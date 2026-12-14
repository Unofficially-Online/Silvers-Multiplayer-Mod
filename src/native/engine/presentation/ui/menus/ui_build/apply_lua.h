/* UI build, part: a Lua record's answer, after the Lua core ran it, into the batch's hash. */

/* The Lua core ran a Lua record: its answer joins the batch's hash. */
static int uibuild_lua_done(unsigned slot, int ok) {
    uibuild_rx *x = slot >= 1 && slot <= PILOT_SLOTS ? &uibuild_rx_slot[slot - 1] : NULL;
    if (!x || x->state != UIBUILD_RX_LUA) {
        return 0;
    }
    unsigned record = x->record++;
    x->ran[record] = ok ? 1 : 3;
    x->results[record] = ok != 0;
    uibuild_fold(x, ok != 0, ok ? 1 : 3);
    InterlockedIncrement64(&uibuild_lua_records);
    x->state = UIBUILD_RX_READY;
    return 1;
}
