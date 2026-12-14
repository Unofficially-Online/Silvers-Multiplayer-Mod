/* UI trade, part kept in C in both builds: the walk over ui_guard's table (its uiguard_entry is C
 * until presentation/ui/replay/ui_guard is ported) and X4's g_PlayerFaction as the `void *volatile *`
 * cell the faction neighbours read and write (CORE-REQUESTS.md, ui-a block ui_trade). */

/* The guard table's entry of this name and kind (FFI or Lua, group trade, covered by this family); NULL
 * none. */
static const uiguard_entry *uitrade_lookup(const char *name, unsigned char kind) {
    for (unsigned i = 0; i < uiguard_count; i++) {
        if (uiguard_tab[i].kind == kind && !strcmp(uiguard_tab[i].name, name)) {
            return &uiguard_tab[i];
        }
    }
    return NULL;
}
/* An entry this family can hook: a plain prefix of 5 to 16 bytes, as pinned. */
static int uitrade_entry_ok(const uiguard_entry *e) {
    return e && e->group == UIGUARD_G_TRADE && (e->covered & UIREP_FAMILY_TRADE) && e->prefix >= 5 &&
           e->prefix <= 16 && !e->tail && !e->rip[0] && !e->rip[1] && !e->jcc_len &&
           !memcmp(X4P(e->rva), UIGUARD_BYTES(e), e->prefix) && hash_ok(X4P(e->rva), e->pin, e->sha);
}
/* X4's g_PlayerFaction. */
static void *volatile *uitrade_player_faction(void) {
    return (void *volatile *)(X4B(pnat_base, UITRADE_PLAYER_FACTION));
}
