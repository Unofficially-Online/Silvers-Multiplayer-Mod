/* The universe record (g_Universe): the root of X4's world, its local player object and its cameras.
 * Also stand-in records: our own memory laid out as X4's record, which patched code can be pointed at. */

/* The live universe record; none before the game has one. */
static inline x4_universe x4_universe_get(void) {
    x4_universe universe = {(uintptr_t)*(unsigned char *volatile *)(X4P(X4_RVA_UNIVERSE_INSTANCE))};
    return universe;
}
/* The local player object (the player's character); none when there is none or it cannot be read. */
static inline x4_component x4_universe_player(x4_universe universe) {
    x4_component player = x4_component_none();
    if (x4_is_null(universe)) {
        return player;
    }
    player.raw = x4_read_address(universe.raw + X4_OFF_UNIVERSE_PLAYER);
    return player;
}

/* ---- Stand-in records ---- */

/* Our buffer `record`, at least X4_UNIVERSE_STANDIN_SIZE bytes, as a universe handle for patched code to
 * read. */
static inline x4_universe x4_universe_standin(unsigned char *record) {
    x4_universe universe = {(uintptr_t)record};
    return universe;
}
/* The stand-in's player field, to be written by the caller. A null player means no viewer. */
static inline x4_component *x4_universe_standin_player(unsigned char *record) {
    return (x4_component *)(record + X4_OFF_UNIVERSE_PLAYER);
}
