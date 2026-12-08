/* Own companies' accounts (players/factions/company_accounts.h): the owner call's answer and the destination the patched places
 * then name, for X4's player faction, a player's own faction (also while another slot's faction scope holds
 * g_PlayerFaction) and an NPC faction; the pinned bytes are the ones the patches replace. No native code runs. */
static void *tca_owner;
static void *volatile tca_cell;
static unsigned char tca_player[0x40], tca_pool2[0x40], tca_pool3[0x40], tca_npc[0x40];
static void *tca_owner_of(void *container) {
    (void)container;
    return tca_owner;
}
static void *volatile *tca_cell_of(void) {
    return &tca_cell;
}
static int tca_pool(const unsigned char *faction) {
    return faction == tca_pool2 || faction == tca_pool3;
}
static void test_company_accounts(void) {
    char out[200];
    cacc_owner_test = tca_owner_of;
    cacc_cell_test = tca_cell_of;
    cacc_pool_test = tca_pool;
    cacc_company = cacc_same = cacc_asked = 0;
    tca_cell = tca_player;
    /* player 1's ship: X4's own answer, the destination is the player faction (as X4 read it) */
    tca_owner = tca_player;
    assert(cacc_owner((void *)0x10) == tca_player && cacc_dest == tca_player && cacc_same == 1 &&
           cacc_company == 0);
    /* player 2's own company: the owner call answers X4's player faction, the destination is player 2's faction */
    tca_owner = tca_pool2;
    assert(cacc_owner((void *)0x10) == tca_player && cacc_dest == tca_pool2 && cacc_company == 1);
    /* an NPC's ship: X4's own answer (not the player faction), the destination unused */
    tca_owner = tca_npc;
    assert(cacc_owner((void *)0x10) == tca_npc && cacc_dest == tca_player && cacc_company == 1);
    /* inside player 3's faction scope (g_PlayerFaction = its faction): player 3's ship is X4's player faction's,
     * player 2's still a company of its own, player 1's (`player`) answers as X4 says (an NPC's for the moment's player) */
    tca_cell = tca_pool3;
    tca_owner = tca_pool3;
    assert(cacc_owner((void *)0x10) == tca_pool3 && cacc_dest == tca_pool3);
    tca_owner = tca_pool2;
    assert(cacc_owner((void *)0x10) == tca_pool3 && cacc_dest == tca_pool2);
    /* no owner, no player faction: X4's answer as it is */
    tca_owner = NULL;
    assert(cacc_owner((void *)0x10) == NULL);
    tca_cell = NULL;
    tca_owner = tca_pool2;
    assert(cacc_owner((void *)0x10) == tca_pool2);
    assert(cacc_asked == 7 && cacc_status(out, sizeof(out)) && strstr(out, "company=2") &&
           strstr(out, "same=2"));
    /* the surplus hand-over: X4's own owner, and the player faction X4 compares with and pays is player 2's for its ship */
    tca_cell = tca_player;
    tca_owner = tca_pool2;
    assert(cacc_owner_real((void *)0x10) == tca_pool2 && cacc_dest == tca_pool2);
    tca_owner = tca_player;
    assert(cacc_owner_real((void *)0x10) == tca_player && cacc_dest == tca_player);
    tca_owner = tca_npc;
    assert(cacc_owner_real((void *)0x10) == tca_npc && cacc_dest == tca_player); /* not equal: X4 keeps it */
    /* the pins hold the replaced bytes where the patches go */
    assert(!memcmp(cacc_a_bytes + (CACC_A_OWNER - CACC_A), cacc_owner_call, 6) &&
           !memcmp(cacc_b_bytes + (CACC_B_OWNER - CACC_B), cacc_owner_call, 6));
    assert(!memcmp(cacc_a_bytes + (CACC_A_DEST - CACC_A), cacc_a_dest_bytes, 7) &&
           !memcmp(cacc_b_bytes + (CACC_B_DEST - CACC_B), cacc_b_dest_bytes, 8));
    /* every patched place lies inside one aligned 16-byte block (pview_cas writes it whole) */
    const unsigned sites[5][2] = {
            {CACC_A_OWNER, 6}, {CACC_A_DEST, 7}, {CACC_B_OWNER, 6}, {CACC_B_DEST, 8}, {CACC_C_DEST, 7}};
    for (unsigned i = 0; i < 5; i++) {
        assert((sites[i][0] & ~15u) == ((sites[i][0] + sites[i][1] - 1) & ~15u));
    }
    assert((CACC_C_OWNER & ~15u) !=
           ((CACC_C_OWNER + 5u) & ~15u)); /* the one written whole, before the first tick */
    assert(!memcmp(cacc_c_bytes + (CACC_C_OWNER - CACC_C), cacc_c_owner_call, 6) &&
           !memcmp(cacc_c_bytes + (CACC_C_DEST - CACC_C), cacc_c_dest_bytes, 7));
    {
        int32_t c;
        memcpy(&c, cacc_c_bytes + (CACC_C_DEST - CACC_C) + 3, 4);
        assert(CACC_C_DEST + 7u + (uint32_t)c == UITRADE_PLAYER_FACTION);
    }
    /* the displacements of g_PlayerFaction in the pinned compares and moves */
    int32_t rel;
    memcpy(&rel, cacc_a_bytes + (CACC_A_DEST - CACC_A) + 3, 4);
    assert(X4REL(CACC_A_DEST + 7u, rel) == UITRADE_PLAYER_FACTION);
    memcpy(&rel, cacc_b_bytes + (CACC_B_DEST - CACC_B) + 4, 4);
    assert(X4REL(CACC_B_DEST + 8u, rel) == UITRADE_PLAYER_FACTION);
    memcpy(&rel, cacc_a_bytes + (CACC_A_OWNER - CACC_A) + 6 + 3, 4);
    assert(X4REL(CACC_A_OWNER + 6u + 7u, rel) == UITRADE_PLAYER_FACTION);
    memcpy(&rel, cacc_b_bytes + (CACC_B_OWNER - CACC_B) + 6 + 3, 4);
    assert(X4REL(CACC_B_OWNER + 6u + 7u, rel) == UITRADE_PLAYER_FACTION);
    cacc_owner_test = NULL;
    cacc_cell_test = NULL;
    cacc_pool_test = NULL;
    cacc_dest = NULL;
    printf("company accounts: owner answers for player 1, own companies, NPCs and inside a faction scope; pins; tests PASS\n");
}
