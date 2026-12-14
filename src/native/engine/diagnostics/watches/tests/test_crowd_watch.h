/* diagnostics/watches/tests/test_crowd_watch.h: synthetic tests of diagnostics/watches/crowd_watch.h (no game
 * runs here): an NPC, its controller, the nav cache's tree of helpers and a crowd, all in owned memory laid
 * out as the watch reads them. */
static unsigned char *test_cw_npc;
static unsigned char *test_cw_figure(void) {
    return test_cw_npc;
}
static double test_cw_argument, test_cw_pushed;
static uint32_t test_cw_mas_ref;
static float test_cw_mas_end[3];
static uint32_t test_cw_mas(void *query, uint32_t ref, const float *start, const float *end,
                            const void *filter, float *res, uint32_t *vis, int *n, int max) {
    (void)query;
    (void)filter;
    (void)max;
    test_cw_mas_ref = ref;
    memcpy(test_cw_mas_end, end, 12);
    memcpy(res, start, 12);
    vis[0] = ref;
    *n = 1;
    return 0x40000000u;
}
static double test_cw_tonumber(lua_State *L, int index) {
    (void)L;
    (void)index;
    return test_cw_argument;
}
static void test_cw_pushnumber(lua_State *L, double value) {
    (void)L;
    test_cw_pushed = value;
}
static void test_crowd_watch(void) {
    enum {
        AGENTS = 3
    };
    static unsigned char npc[0x600], ctl[0x100], other_ctl[0x100], nav[0x40], cache[0x100], node[3][0x30],
            helper[2][0x30], crowd[0x2000], agents[AGENTS * CWATCH_AGENT_SIZE];
    static const void *crowd_vt[1], *other_vt[1];
    const unsigned saved_build = x4_build;
    memset(npc, 0, sizeof(npc));
    memset(ctl, 0, sizeof(ctl));
    memset(other_ctl, 0, sizeof(other_ctl));
    memset(nav, 0, sizeof(nav));
    memset(cache, 0, sizeof(cache));
    memset(node, 0, sizeof(node));
    memset(helper, 0, sizeof(helper));
    memset(crowd, 0, sizeof(crowd));
    memset(agents, 0, sizeof(agents));
    /* Off: a sample counts nothing. Another build than the pinned 9.00: refused. */
    cwatch_reset();
    cwatch_on = 0;
    cwatch_why = "off";
    cwatch_figure = test_cw_figure;
    test_cw_npc = NULL;
    cwatch_sample();
    assert(!cwatch_samples);
    cwatch_cache_test = NULL;
    cwatch_vtable_test = NULL;
    x4_build = 1;
    assert(!cwatch_arm(1) && !cwatch_on && !strcmp(cwatch_why, "build"));
    x4_build = saved_build;
    assert(!cwatch_arm(2));
    cwatch_cache_test = cache;
    cwatch_vtable_test = crowd_vt;
    assert(cwatch_arm(1) && cwatch_on && !strcmp(cwatch_why, "-"));
    /* No figure; a figure without a controller; a figure with another controller. */
    cwatch_sample();
    assert(cwatch_samples == 1 && !cwatch_figures);
    test_cw_npc = npc;
    {
        const int32_t attention = 11, index = 1;
        memcpy(npc + CWATCH_ATTENTION, &attention, 4);
        memcpy(npc + CWATCH_AGENT, &index, 4);
    }
    cwatch_sample();
    assert(cwatch_figures == 1 && !cwatch_walking && !cwatch_ctl_rva && cwatch_attention == 11 &&
           cwatch_index == 1 && !cwatch_body);
    {
        const void *p = other_vt;
        memcpy(other_ctl, &p, 8);
        p = other_ctl;
        memcpy(npc + CWATCH_CONTROLLER, &p, 8);
        p = npc;
        memcpy(npc + CWATCH_BODY, &p, 8);
    }
    cwatch_sample();
    assert(cwatch_figures == 2 && !cwatch_walking && cwatch_ctl_rva == 1 && cwatch_body == 1);
    /* The crowd agent's controller: its nav object's helper through the tree (keys 5, 9 at the root, 12; the
     * object is 9). */
    {
        const void *p = crowd_vt;
        memcpy(ctl, &p, 8);
        p = nav;
        memcpy(ctl + CWATCH_CTL_NAV, &p, 8);
        p = ctl;
        memcpy(npc + CWATCH_CONTROLLER, &p, 8);
        const uint64_t id = 9;
        memcpy(nav + CWATCH_ID, &id, 8);
        static const uint64_t keys[3] = {9, 5, 12};
        for (unsigned i = 0; i < 3; i++) {
            memcpy(node[i] + CWATCH_NODE_KEY, &keys[i], 8);
        }
        p = node[0];
        memcpy(cache + CWATCH_CACHE_MAP + CWATCH_NODE_LEFT, &p, 8); /* the head's root */
        p = node[1];
        memcpy(node[0] + CWATCH_NODE_LEFT, &p, 8);
        p = node[2];
        memcpy(node[0] + CWATCH_NODE_RIGHT, &p, 8);
        p = helper[0];
        memcpy(node[0] + CWATCH_NODE_HELPER, &p, 8);
        p = helper[1];
        memcpy(node[2] + CWATCH_NODE_HELPER, &p, 8);
        const double time = 100.0;
        memcpy(helper[0] + CWATCH_HELPER_TIME, &time, 8);
        p = crowd;
        memcpy(helper[0] + CWATCH_HELPER_CROWD, &p, 8);
        const int32_t count = AGENTS;
        memcpy(crowd, &count, 4);
        p = agents;
        memcpy(crowd + 8, &p, 8);
    }
    {
        int torn = 0;
        assert(cwatch_helper(cache, 9, &torn) == helper[0] && !torn &&
               cwatch_helper(cache, 12, &torn) == helper[1] && !cwatch_helper(cache, 7, &torn) &&
               !cwatch_helper(cache, 13, &torn) && !cwatch_helper(cache, 5, &torn) && !torn);
    } /* 5's node holds no helper */
    cwatch_sample();
    assert(cwatch_walking == 1 && cwatch_ctl_rva == CWATCH_CROWD_VTABLE && cwatch_helpers == 1 &&
           cwatch_nav_id == 9 && !cwatch_active && !cwatch_target && !cwatch_time_changes &&
           !cwatch_agent_changes && !cwatch_torn);
    /* The crowd is stepped and the agent moves: the time and the agent's bytes change. */
    unsigned char *agent = agents + 1 * CWATCH_AGENT_SIZE;
    agent[0] = 1;
    agent[CWATCH_AGENT_TARGET] = 2;
    cwatch_sample();
    assert(cwatch_active == 1 && cwatch_target == 1 && cwatch_state == 2 && cwatch_agent_changes == 1 &&
           cwatch_span_first == 0 && cwatch_span_last == CWATCH_AGENT_TARGET && !cwatch_time_changes &&
           cwatch_agent_state == 0 && !cwatch_walk_state && cwatch_crowd_active == 1 &&
           cwatch_crowd_size == AGENTS);
    /* The agent's own fields: walking, a path of three polygons that ends short, its places, its velocity,
     * its target. */
    {
        const float at[3] = {1.5f, 2.5f, -3.5f}, npos[3] = {1.75f, 2.5f, -3.25f},
                    vel[3] = {0.5f, 0.0f, -1.0f}, tpos[3] = {40.0f, 65.0f, -147.0f};
        const int32_t npath = 3;
        const uint32_t tref = 0x1234u;
        agent[CWATCH_AGENT_STATE] = 1;
        agent[CWATCH_AGENT_PARTIAL] = 1;
        memcpy(agent + CWATCH_AGENT_AT, at, 12);
        memcpy(agent + CWATCH_AGENT_NPATH, &npath, 4);
        memcpy(agent + CWATCH_AGENT_NPOS, npos, 12);
        memcpy(agent + CWATCH_AGENT_VEL, vel, 12);
        memcpy(agent + CWATCH_AGENT_TREF, &tref, 4);
        memcpy(agent + CWATCH_AGENT_TPOS, tpos, 12);
        agents[2 * CWATCH_AGENT_SIZE] = 1;
    }
    cwatch_sample();
    assert(cwatch_agent_state == 1 && cwatch_walk_state == 1 && cwatch_partial == 1 && cwatch_npath == 3 &&
           cwatch_at[2] == -3.5f && cwatch_npos[0] == 1.75f && cwatch_vel[2] == -1.0f &&
           cwatch_tref == 0x1234u && cwatch_tpos[1] == 65.0f && cwatch_crowd_active == 2 &&
           cwatch_agent_changes == 2);
    {
        const double time = 100.5;
        memcpy(helper[0] + CWATCH_HELPER_TIME, &time, 8);
        const float x = 3.5f;
        memcpy(agent + 0x40, &x, 4);
    }
    cwatch_sample();
    assert(cwatch_time_changes == 1 && cwatch_agent_changes == 3 && cwatch_span_first >= 0x40 &&
           cwatch_span_last <= 0x43 && cwatch_active == 3 && cwatch_target == 3);
    /* At rest: neither changes; the counts stay. */
    cwatch_sample();
    assert(cwatch_time_changes == 1 && cwatch_agent_changes == 3 && cwatch_walking == 5 &&
           cwatch_helpers == 5);
    /* An index off the crowd: no agent read. A crowd that says an absurd count, a tree deeper than a tree can
     * be: torn. */
    {
        const int32_t index = AGENTS;
        memcpy(npc + CWATCH_AGENT, &index, 4);
    }
    cwatch_sample();
    assert(cwatch_helpers == 6 && cwatch_active == 4 && !cwatch_torn);
    {
        const int32_t count = CWATCH_AGENTS_MAX + 1;
        memcpy(crowd, &count, 4);
    }
    cwatch_sample();
    assert(cwatch_torn == 1);
    {
        const int32_t count = AGENTS, index = 1;
        memcpy(crowd, &count, 4);
        memcpy(npc + CWATCH_AGENT, &index, 4);
        const void *p = node[1];
        memcpy(node[1] + CWATCH_NODE_RIGHT, &p, 8);
        const uint64_t id = 6;
        memcpy(nav + CWATCH_ID, &id, 8);
    } /* 5's right child is itself */
    cwatch_sample();
    assert(cwatch_torn == 2);
    {
        const void *p = NULL;
        memcpy(node[1] + CWATCH_NODE_RIGHT, &p, 8);
        const uint64_t id = 7;
        memcpy(nav + CWATCH_ID, &id, 8);
    }
    cwatch_sample();
    assert(cwatch_torn == 2 && cwatch_helpers == 7 &&
           cwatch_walking == 9); /* no helper for 7: counted as walking only */
    char row[2048];
    assert(cwatch_status(row, sizeof(row)) > 0 &&
           strstr(row,
                  "on=1 why=- samples=12 figure=11 walking=9 ctl=2ad0e30 attention=11 index=1 body=1 helper=7 active=4 target=4 ") &&
           strstr(row, " time=1 agent=3 ") &&
           strstr(row,
                  " nav=7 torn=2 st=1 walkst=3 partial=1 npath=3 at=1.500,2.500,-3.500 npos=1.750,2.500,-3.250 vel=0.500,0.000,-1.000 tref=1234 tpos=40.000,65.000,-147.000 crowd=2/3"));
    assert(strstr(row, " path=0,0 poly0=- in0=-1 poly1=-"));
    /* The step's detail: the timers' deltas, the corridor's first polygons with their edges, the filter. A
     * mesh of one tile (salt 1, tile bits 8, poly bits 8, salt bits 8) with three polygons: 0 a square (x, z
     * 0..2) whose edges are a wall, an inner neighbour 1, an inner neighbour 2 the filter refuses and a tile
     * border with a link to 1; the agent's place in it. */
    {
        static unsigned char query[0x10], mesh[0x80], tilearr[0x68], header[0x40], polys[3 * 0x20],
                links[2 * 12];
        static float verts[4 * 3] = {0, 0, 0, 2, 0, 0, 2, 0, 2, 0, 0, 2};
        {
            const uint64_t id = 9;
            memcpy(nav + CWATCH_ID, &id, 8);
        }
        memset(query, 0, sizeof(query));
        memset(mesh, 0, sizeof(mesh));
        memset(tilearr, 0, sizeof(tilearr));
        memset(header, 0, sizeof(header));
        memset(polys, 0, sizeof(polys));
        memset(links, 0, sizeof(links));
        const void *p = mesh;
        memcpy(query, &p, 8);
        p = query;
        memcpy(crowd + 0x13c8, &p, 8);
        const uint32_t maxtiles = 1, saltbits = 8, tilebits = 8, polybits = 8, salt = 1, npolys = 3,
                       first = 0, end = 0xffffffffu;
        memcpy(mesh + 0x30, &maxtiles, 4);
        p = tilearr;
        memcpy(mesh + 0x50, &p, 8);
        memcpy(mesh + 0x58, &saltbits, 4);
        memcpy(mesh + 0x5c, &tilebits, 4);
        memcpy(mesh + 0x60, &polybits, 4);
        memcpy(tilearr, &salt, 4);
        p = header;
        memcpy(tilearr + 8, &p, 8);
        p = polys;
        memcpy(tilearr + 0x10, &p, 8);
        p = verts;
        memcpy(tilearr + 0x18, &p, 8);
        p = links;
        memcpy(tilearr + 0x20, &p, 8);
        memcpy(header + 0x18, &npolys, 4);
        const uint16_t idx[4] = {0, 1, 2, 3}, neis[4] = {0, 2, 3, 0x8000}, f0 = 1, f1 = 1, f2 = 4;
        memcpy(polys, &first, 4);
        memcpy(polys + 4, idx, 8);
        memcpy(polys + 0x10, neis, 8);
        memcpy(polys + 0x1c, &f0, 2);
        polys[0x1e] = 4;
        memcpy(polys + 0x20 + 0x1c, &f1, 2);
        memcpy(polys + 0x40 + 0x1c, &f2, 2);
        const uint32_t ref1 = (1u << 16) | 1u;
        memcpy(links, &ref1, 4);
        memcpy(links + 4, &end, 4);
        links[8] = 3;
        const uint16_t filter[2] = {1, 0};
        memcpy(crowd + 0x380 + 0x100, filter, 4); /* type 0: include 1, exclude none */
        static uint32_t path[2];
        path[0] = (1u << 16) | 0u;
        path[1] = (1u << 16) | 1u;
        const int32_t npath = 2;
        p = path;
        memcpy(agent + 0x20, &p, 8);
        memcpy(agent + CWATCH_AGENT_NPATH, &npath, 4);
        const float at[3] = {0.5f, 0.0f, 1.5f}, topo = 0.25f, replan = 1.5f;
        memcpy(agent + CWATCH_AGENT_AT, at, 12);
        memcpy(agent + 0x164, &topo, 4);
        memcpy(agent + 0x26c, &replan, 4);
        cwatch_sample();
        const float topo2 = 0.30f, replan2 = 1.55f;
        memcpy(agent + 0x164, &topo2, 4);
        memcpy(agent + 0x26c, &replan2, 4);
        cwatch_sample();
        assert(cwatch_path[0] == path[0] && cwatch_path[1] == path[1] && !strcmp(cwatch_poly[0], "1:wiIe") &&
               cwatch_inpoly == 1 && !strcmp(cwatch_poly[1], "1:"));
        assert(cwatch_dtopo > 0.049f && cwatch_dtopo < 0.051f && cwatch_dreplan > 0.049f &&
               cwatch_dreplan < 0.051f && cwatch_incl == 1 && !cwatch_excl);
        assert(!cwatch_mas_asked && !strcmp(cwatch_verts, "0.000,0.000;2.000,0.000;2.000,2.000;0.000,2.000"));
        /* the corridor's move asked again: X4's moveAlongSurface (a stand-in here) from the corridor's place
         * to npos + vel*dt */
        {
            const float npos[3] = {0.5f, 0.0f, 1.5f}, vel[3] = {3.0f, 0.0f, 0.0f};
            const double h0 = 200.0, h1 = 200.5;
            memcpy(agent + CWATCH_AGENT_NPOS, npos, 12);
            memcpy(agent + CWATCH_AGENT_VEL, vel, 12);
            cwatch_mas_test = test_cw_mas;
            memcpy(helper[0] + CWATCH_HELPER_TIME, &h0, 8);
            cwatch_sample();
            memcpy(helper[0] + CWATCH_HELPER_TIME, &h1, 8);
            cwatch_sample();
        }
        assert(cwatch_mas_asked == 1 && cwatch_mas_status == 0x40000000u && test_cw_mas_ref == path[0] &&
               test_cw_mas_end[0] == 2.0f && cwatch_mas_res[0] == 0.5f && cwatch_mas_n == 1 &&
               cwatch_mas_vis[0] == path[0]);
        assert(cwatch_status(row, sizeof(row)) > 0 &&
               strstr(row,
                      " mas=1/40000000 end=2.0000,1.5000 res=0.5000,1.5000 nvis=1 vis=10000,0,0,0 verts=0.000,0.000;"));
        cwatch_mas_test = NULL;
        const float out[3] = {2.5f, 0.0f, 1.5f};
        memcpy(agent + CWATCH_AGENT_AT, out, 12);
        const uint32_t stale = (2u << 16) | 0u;
        path[0] = stale;
        cwatch_sample();
        assert(cwatch_inpoly == -1 && !strcmp(cwatch_poly[0], "salt"));
        assert(cwatch_status(row, sizeof(row)) > 0 &&
               strstr(row, " filter=1/0 path=20000,10001 poly0=salt in0=-1 poly1=1:"));
        p = NULL;
        memcpy(crowd + 0x13c8, &p, 8);
        memcpy(agent + 0x20, &p, 8);
    }
    assert(cwatch_arm(0) && !cwatch_on && !strcmp(cwatch_why, "off"));
    /* gate.crowd_watch(1) is called before the boot, when the gate knows no UI thread yet (a live run once
     * refused there): it arms all the same; a value that is neither 0 nor 1 does not. */
    {
        void (*const old_push)(lua_State *, double) = p_lua_pushnumber;
        double (*const old_to)(lua_State *, int) = p_lua_tonumber;
        const DWORD old_ui = ui_thread;
        p_lua_pushnumber = test_cw_pushnumber;
        p_lua_tonumber = test_cw_tonumber;
        ui_thread = 0;
        test_cw_argument = 1;
        test_cw_pushed = -1;
        assert(lua_crowd_watch(NULL) == 1 && test_cw_pushed == 1 && cwatch_on);
        test_cw_argument = 2;
        test_cw_pushed = -1;
        assert(lua_crowd_watch(NULL) == 1 && test_cw_pushed == 0 && cwatch_on);
        test_cw_argument = 0;
        test_cw_pushed = -1;
        assert(lua_crowd_watch(NULL) == 1 && test_cw_pushed == 1 && !cwatch_on);
        p_lua_pushnumber = old_push;
        p_lua_tonumber = old_to;
        ui_thread = old_ui;
    }
    cwatch_figure = NULL;
    cwatch_cache_test = NULL;
    cwatch_vtable_test = NULL;
    test_cw_npc = NULL;
    cwatch_reset();
    puts("crowd watch: the figure's controller, helper and agent read as X4 lays them out; torn reads counted; tests PASS");
}
