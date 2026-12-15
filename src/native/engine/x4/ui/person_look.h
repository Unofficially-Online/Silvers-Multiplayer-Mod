/* The optional player fallback and the two image references used by the talk diagnostic. */
static unsigned char *x4_talk_player(unsigned char *base) {
    unsigned char *universe = NULL, *player = NULL;
    if (read_local(X4B(base, X4_RVA_UNIVERSE_INSTANCE), &universe, 8) && universe) {
        (void)x4_universe_read_player_at(universe, &player, 8);
    }
    return player;
}
static uintptr_t x4_talk_vtable(unsigned char *base) {
    return (uintptr_t)X4B(base, X4_RVA_NPC_VTABLE);
}
static const void *x4_talk_none(unsigned char *base) {
    return X4B(base, X4_RVA_PLAYER_CONTROL_POSITION_NONE);
}
