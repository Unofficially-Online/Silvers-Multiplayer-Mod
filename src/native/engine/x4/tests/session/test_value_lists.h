static void test_agv_checks(unsigned char g[3][0x80]) {
    char row[1200];

    agv_write_pointer(g[2] + AGV_GROUP_PREV, g[0]);
    agv.refused = NULL;
    assert(!agv_groups_check() && !strcmp(agv.refused, "link"));
    agv_write_pointer(g[2] + AGV_GROUP_PREV, g[1]);
    agv_write_pointer(g[1], g[0]);
    agv.refused = NULL;
    assert(!agv_groups_check() && !strcmp(agv.refused, "vtable"));
    agv_write_pointer(g[1], X4P(AGV_GROUP_VTABLE));
    agv_write_pointer(X4P(AGV_GROUP_TAIL), g[1]);
    agv.refused = NULL;
    assert(!agv_groups_check() && !strcmp(agv.refused, "tail"));
    agv_write_pointer(X4P(AGV_GROUP_TAIL), g[2]);
    agv.refused = NULL;
    assert(agv_groups_check() && !agv.refused && agv_read_pointer(X4P(AGV_GROUP_HEAD)) == g[0]);
    assert(agv_take(row, sizeof(row)) > 0 && agv.runs == 1);
    agv.runs = 0;
    agv.groups_detached = agv.group_members = 0;
    for (unsigned i = 0; i < 3; i++) {
        agv_write_pointer(g[i] + AGV_GROUP_PREV, i ? g[i - 1] : NULL);
        agv_write_pointer(g[i] + AGV_GROUP_NEXT, i < 2 ? g[i + 1] : NULL);
    }
    agv_write_pointer(X4P(AGV_GROUP_HEAD), g[0]);
    agv_write_pointer(X4P(AGV_GROUP_TAIL), g[2]);
}
static void test_agv_refusal(unsigned char g[3][0x80]) {
    char row[1200];

    agv_write_pointer(g[0], NULL);
    agv_write_pointer(g[0] + AGV_GROUP_PREV, NULL);
    agv_write_pointer(g[0] + AGV_GROUP_NEXT, NULL);
    agv_write_pointer(X4P(AGV_GROUP_HEAD), g[0]);
    agv_write_pointer(X4P(AGV_GROUP_TAIL), g[0]);
    assert(agv_take(row, sizeof(row)) > 0 && strstr(row, "again_values=refused why=vtable detached=0"));
    assert(agv_read_pointer(X4P(AGV_GROUP_HEAD)) == g[0] && agv_read_pointer(X4P(AGV_GROUP_TAIL)) == g[0]);
    agv_write_pointer(X4P(AGV_GROUP_HEAD), NULL);
    agv_write_pointer(X4P(AGV_GROUP_TAIL), NULL);
    agv.runs = 0;
    agv.groups_detached = agv.group_members = 0;
    agv.refused = NULL;
    memset(agv.cut, 0, sizeof(agv.cut));
}
/* Synthetic linked lists. A bad link, type or tail must prevent all writes. */
static void test_again_values(void) {
    static __attribute__((aligned(16))) unsigned char g[3][0x80], str[2][0x20];
    static unsigned char *member[2] = {g[0], g[2]};
    memset(g, 0, sizeof(g));
    memset(str, 0, sizeof(str));
    for (unsigned i = 0; i < 3; i++) {
        agv_write_pointer(g[i], X4P(AGV_GROUP_VTABLE));
        agv_write_pointer(g[i] + AGV_GROUP_PREV, i ? g[i - 1] : NULL);
        agv_write_pointer(g[i] + AGV_GROUP_NEXT, i < 2 ? g[i + 1] : NULL);
        const int32_t refs[2] = {i == 2 ? 1 : 2, 1};
        memcpy(g[i] + AGV_GROUP_REFS, refs, sizeof(refs));
    }
    agv_write_pointer(g[1] + AGV_GROUP_MEMBERS, &member[0]);
    agv_write_pointer(g[1] + AGV_GROUP_MEMBERS + 8u, &member[2]);
    const int32_t held = 1;
    memcpy(str[0], &held, sizeof(held));
    agv_write_pointer(str[0] + agv_kinds[0].next, str[1]);
    agv_write_pointer(X4P(AGV_GROUP_HEAD), g[0]);
    agv_write_pointer(X4P(AGV_GROUP_TAIL), g[2]);
    agv_write_pointer(X4P(agv_kinds[0].head), str[0]);
    char row[1200];
    test_agv_checks(g);
    assert(agv_take(row, sizeof(row)) > 0);
    assert(strstr(row, "again_values=1 detached=3 members=2 ") && strstr(row, " group=3:2") &&
           strstr(row, " string=2:1") && strstr(row, " cue=0:0"));
    assert(!agv_read_pointer(X4P(AGV_GROUP_HEAD)) && !agv_read_pointer(X4P(AGV_GROUP_TAIL)));
    for (unsigned i = 0; i < 3; i++) {
        assert(agv_read_pointer(g[i] + AGV_GROUP_PREV) == agv.dummy &&
               agv_read_pointer(g[i] + AGV_GROUP_NEXT) == agv.dummy);
    }
    assert((void *)agv_read_pointer(g[1] + AGV_GROUP_MEMBERS) == (void *)&member[0] &&
           agv_read_pointer(str[0] + agv_kinds[0].next) == str[1]);
    {
        unsigned char *prev = agv_read_pointer(g[1] + AGV_GROUP_PREV),
                      *next = agv_read_pointer(g[1] + AGV_GROUP_NEXT);
        agv_write_pointer(prev ? prev + AGV_GROUP_NEXT : X4P(AGV_GROUP_HEAD), next);
        agv_write_pointer(next ? next + AGV_GROUP_PREV : X4P(AGV_GROUP_TAIL), prev);
        assert(!agv_read_pointer(X4P(AGV_GROUP_HEAD)) && !agv_read_pointer(X4P(AGV_GROUP_TAIL)));
    }
    assert(agv_take(row, sizeof(row)) > 0 && !strcmp(row, "again_values=done detached=3"));
    agv_write_pointer(X4P(agv_kinds[0].head), NULL);
    agv.runs = 0;
    agv.groups_detached = agv.group_members = 0;
    agv.refused = NULL;
    test_agv_refusal(g);
    puts("again values: list checks, detachment, held counts and refusal before writes PASS");
}
