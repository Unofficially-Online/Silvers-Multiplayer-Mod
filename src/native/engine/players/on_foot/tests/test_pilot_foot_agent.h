/* players/on_foot/tests/test_pilot_foot_agent.h: synthetic tests of players/on_foot/pilot_foot_agent.h (no game runs here): slot players 3 and
 * 8, two walkables with their nav helpers and crowds, and the nav cache's tree, all in owned memory laid out as the
 * module reads them; X4's walkable lookup, helper lookup and agent removal stand in as test functions. */
static unsigned char test_pfa_walk[3][0x20], test_pfa_helper[3][0x30], test_pfa_crowd[3][0x10],
        test_pfa_agents[3][4 * PFAGENT_SIZE];
static unsigned char test_pfa_cache[0x100], test_pfa_node[3][0x30];
static unsigned char
        *test_pfa_stands[PILOT_SLOTS + 1]; /* the walkable each test player stands in (NULL none) */
static unsigned test_pfa_removes;
static int test_pfa_removed_index;
static void *test_pfa_removed_helper;
static void **test_pfa_walkable(void *entity, void **out, unsigned char walkable) {
    (void)walkable;
    *out = NULL;
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (pslots[k].player == entity) {
            *out = test_pfa_stands[k];
        }
    }
    return out;
}
static void *test_pfa_helper_fn(void *object) {
    for (unsigned i = 0; i < 3; i++) {
        if (object == test_pfa_walk[i]) {
            return i == 2 ? NULL : test_pfa_helper[i]; /* walkable 2: no helper */
        }
    }
    return NULL;
}
static void **test_pfa_remove(void *helper, void **out, int index) {
    ++test_pfa_removes;
    test_pfa_removed_index = index;
    test_pfa_removed_helper = helper;
    *out = NULL;
    for (unsigned i = 0; i < 2; i++) {
        if (helper == test_pfa_helper[i]) {
            test_pfa_agents[i][(size_t)index * PFAGENT_SIZE] = 0;
        }
    }
    return out;
}
static void test_pfa_agent(unsigned crowd, int index, uint64_t owner) {
    unsigned char *a = test_pfa_agents[crowd] + (size_t)index * PFAGENT_SIZE;
    a[0] = 1;
    memcpy(a + PFAGENT_OWNER, &owner, 8);
}
static void test_pilot_foot_agent(void) {
    static unsigned char player3[0x600], player8[0x600];
    unsigned char *const saved3 = pslots[3].player, *const saved8 = pslots[8].player;
    memset(test_pfa_walk, 0, sizeof(test_pfa_walk));
    memset(test_pfa_helper, 0, sizeof(test_pfa_helper));
    memset(test_pfa_crowd, 0, sizeof(test_pfa_crowd));
    memset(test_pfa_agents, 0, sizeof(test_pfa_agents));
    memset(test_pfa_cache, 0, sizeof(test_pfa_cache));
    memset(test_pfa_node, 0, sizeof(test_pfa_node));
    memset(test_pfa_stands, 0, sizeof(test_pfa_stands));
    memset(player3, 0, sizeof(player3));
    memset(player8, 0, sizeof(player8));
    /* walkables 0x71 (the ship), 0x72 (the dock), 0x73 (no helper); crowds of 4 agents; the cache's tree holds 0x71 and 0x72 */
    for (unsigned i = 0; i < 3; i++) {
        const uint64_t id = 0x71 + i;
        memcpy(test_pfa_walk[i] + PFAGENT_ID, &id, 8);
        const void *p = test_pfa_crowd[i];
        memcpy(test_pfa_helper[i] + PFAGENT_HELPER_CROWD, &p, 8);
        const int32_t count = 4;
        memcpy(test_pfa_crowd[i], &count, 4);
        p = test_pfa_agents[i];
        memcpy(test_pfa_crowd[i] + 8, &p, 8);
    }
    {
        static const uint64_t keys[2] = {0x72, 0x71};
        const void *p = test_pfa_node[0];
        memcpy(test_pfa_cache + PFAGENT_CACHE_MAP + 8, &p, 8);
        p = test_pfa_node[1];
        memcpy(test_pfa_node[0] + 8, &p, 8);
        for (unsigned i = 0; i < 2; i++) {
            memcpy(test_pfa_node[i] + 0x20, &keys[i], 8);
            p = test_pfa_helper[keys[i] - 0x71];
            memcpy(test_pfa_node[i] + 0x28, &p, 8);
        }
    }
    const uint64_t id3 = 0x3003, id8 = 0x8008, figure = 0xf16;
    memcpy(player3 + PFAGENT_ID, &id3, 8);
    memcpy(player8 + PFAGENT_ID, &id8, 8);
    pslots[3].player = player3;
    pslots[8].player = player8;
    pfagent_walkable = test_pfa_walkable;
    pfagent_helper = test_pfa_helper_fn;
    pfagent_remove = test_pfa_remove;
    pfagent_cache_test = test_pfa_cache;
    memset(pfagent_where, 0, sizeof(pfagent_where));
    pfagent_installed = 1;
    pfagent_checks = pfagent_kept = pfagent_stale = pfagent_foreign = pfagent_removed = pfagent_none =
            pfagent_faults = 0;
    test_pfa_removes = 0;
    assert(pfagent_helper_of(0x71) == test_pfa_helper[0] && pfagent_helper_of(0x72) == test_pfa_helper[1] &&
           !pfagent_helper_of(0x73) && !pfagent_helper_of(0x70));
    /* No index: nothing asked (X4's Move asks for one). */
    {
        const int32_t none = -1;
        memcpy(player3 + PFAGENT_INDEX, &none, 4);
        memcpy(player8 + PFAGENT_INDEX, &none, 4);
    }
    pfagent_check(3, player3);
    assert(!pfagent_checks);
    /* Seated in their ships: each the agent X4 gave it (slot 3 index 0 of the ship's crowd, slot 8 index 1): kept. */
    test_pfa_stands[3] = test_pfa_walk[0];
    test_pfa_stands[8] = test_pfa_walk[0];
    test_pfa_agent(0, 0, id3);
    test_pfa_agent(0, 1, id8);
    {
        const int32_t i3 = 0, i8 = 1;
        memcpy(player3 + PFAGENT_INDEX, &i3, 4);
        memcpy(player8 + PFAGENT_INDEX, &i8, 4);
    }
    pfagent_check(3, player3);
    pfagent_check(8, player8);
    assert(pfagent_checks == 2 && pfagent_kept == 2 && !pfagent_stale && pfagent_where[3].known &&
           pfagent_where[3].walk == 0x71 && pfagent_where[8].index == 1);
    assert(*(int32_t *)(player3 + PFAGENT_INDEX) == 0 && *(int32_t *)(player8 + PFAGENT_INDEX) == 1);
    /* Both walk out onto the dock by the gate's room change (no ConnectTo): the dock's crowd holds a figure at index 0 (the
     * case of 5 Dec) and nothing at index 1. Each index is let go, its ship agent taken out of the ship's crowd. */
    test_pfa_stands[3] = test_pfa_walk[1];
    test_pfa_stands[8] = test_pfa_walk[1];
    test_pfa_agent(1, 0, figure);
    pfagent_check(3, player3);
    assert(pfagent_stale == 1 && pfagent_foreign == 1 && pfagent_removed == 1 &&
           test_pfa_removed_helper == test_pfa_helper[0] && test_pfa_removed_index == 0);
    assert(*(int32_t *)(player3 + PFAGENT_INDEX) == -1 && !test_pfa_agents[0][0] && test_pfa_agents[1][0] &&
           !pfagent_where[3].known);
    pfagent_check(8, player8);
    assert(pfagent_stale == 2 && pfagent_foreign == 1 && pfagent_removed == 2 &&
           test_pfa_removed_index == 1 && *(int32_t *)(player8 + PFAGENT_INDEX) == -1);
    {
        uint64_t owner = 0;
        memcpy(&owner, test_pfa_agents[1] + PFAGENT_OWNER, 8);
        assert(owner == figure);
    } /* the figure's agent untouched */
    /* X4's Move gives each its own agent on the dock (indices 1 and 2): kept from then on, the figure's stays its own. */
    test_pfa_agent(1, 1, id3);
    test_pfa_agent(1, 2, id8);
    {
        const int32_t i3 = 1, i8 = 2;
        memcpy(player3 + PFAGENT_INDEX, &i3, 4);
        memcpy(player8 + PFAGENT_INDEX, &i8, 4);
    }
    pfagent_check(3, player3);
    pfagent_check(8, player8);
    pfagent_check(3, player3);
    assert(pfagent_kept == 5 && pfagent_stale == 2 && pfagent_where[8].walk == 0x72 &&
           pfagent_where[8].index == 2);
    /* Into a walkable without a helper (index kept by mistake): let go, counted none; its dock agent taken out. */
    test_pfa_stands[8] = test_pfa_walk[2];
    pfagent_check(8, player8);
    assert(pfagent_stale == 3 && pfagent_none == 1 && pfagent_removed == 3 &&
           test_pfa_removed_helper == test_pfa_helper[1] && *(int32_t *)(player8 + PFAGENT_INDEX) == -1);
    /* An old agent that is no longer its own (X4 took it out and gave the index away): not removed. */
    test_pfa_stands[3] = test_pfa_walk[0];
    test_pfa_agent(1, 1, figure + 1);
    pfagent_check(3, player3);
    assert(pfagent_stale == 4 && pfagent_removed == 3 && *(int32_t *)(player3 + PFAGENT_INDEX) == -1);
    /* Not a slot's player, a slot out of range, or the module off: nothing. */
    {
        const int32_t i = 0;
        memcpy(player3 + PFAGENT_INDEX, &i, 4);
    }
    pfagent_check(4, player3);
    pfagent_check(9, player3);
    pfagent_installed = 0;
    pfagent_check(3, player3);
    pfagent_installed = 1;
    assert(pfagent_stale == 4 && *(int32_t *)(player3 + PFAGENT_INDEX) == 0);
    char row[2048];
    assert(pfbody_status(row, sizeof(row)) > 0 && strstr(row, " agent=1/"));
    pfagent_installed = 0;
    pfagent_walkable = NULL;
    pfagent_helper = NULL;
    pfagent_remove = NULL;
    pfagent_cache_test = NULL;
    pslots[3].player = saved3;
    pslots[8].player = saved8;
    memset(pfagent_where, 0, sizeof(pfagent_where));
    puts("pilot foot agent: slots 3 and 8 keep their own crowd agents through the gate's room changes; a stale index let go, its old agent taken out; tests PASS");
}
