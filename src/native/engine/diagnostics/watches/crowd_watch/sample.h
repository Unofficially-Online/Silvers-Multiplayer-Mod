/* Crowd watch, part: reset, arming, the helper lookup and the sample. */

/* Every count and figure back to its start (at arming). */
static void cwatch_reset(void) {
    cwatch_samples = cwatch_figures = cwatch_walking = cwatch_helpers = cwatch_active = cwatch_target =
            cwatch_time_changes = cwatch_agent_changes = cwatch_torn = cwatch_nav_id = 0;
    cwatch_ctl_rva = 0;
    cwatch_attention = 0;
    cwatch_index = -1;
    cwatch_state = cwatch_body = cwatch_span_first = cwatch_span_last = 0;
    cwatch_last_time = 0;
    cwatch_have_time = cwatch_have_agent = 0;
    cwatch_walk_state = 0;
    cwatch_agent_state = cwatch_partial = cwatch_crowd_active = 0;
    cwatch_npath = cwatch_crowd_size = 0;
    cwatch_tref = 0;
    memset(cwatch_at, 0, sizeof(cwatch_at));
    memset(cwatch_npos, 0, sizeof(cwatch_npos));
    cwatch_htime = cwatch_hdt = cwatch_game = cwatch_gdt = cwatch_tls = 0;
    cwatch_topo = cwatch_replan = cwatch_dtopo = cwatch_dreplan = 0;
    cwatch_ncorners = cwatch_nsegs = cwatch_nneis = 0;
    cwatch_cflags = cwatch_uflags = cwatch_qf = cwatch_incl = cwatch_excl = 0;
    cwatch_path[0] = cwatch_path[1] = 0;
    cwatch_inpoly = -1;
    cwatch_verts[0] = 0;
    cwatch_mas_asked = 0;
    cwatch_mas_status = 0;
    cwatch_mas_n = -1;
    strcpy(cwatch_poly[0], "-");
    strcpy(cwatch_poly[1], "-");
    memset(cwatch_dvel, 0, sizeof(cwatch_dvel));
    memset(cwatch_nvel, 0, sizeof(cwatch_nvel));
    memset(cwatch_corner, 0, sizeof(cwatch_corner));
    memset(cwatch_params, 0, sizeof(cwatch_params));
    memset(cwatch_vel, 0, sizeof(cwatch_vel));
    memset(cwatch_tpos, 0, sizeof(cwatch_tpos));
}
/* gate.crowd_watch(on): 1 armed or already as asked; 0 refused on another build than the pinned 9.00, whose
 * offsets these are. */
static int cwatch_arm(int on) {
    if (on != 0 && on != 1) {
        return 0;
    }
    if (on && x4_build && !cwatch_cache_test) {
        cwatch_why = "build";
        return 0;
    }
    if (on && !cwatch_on) {
        cwatch_reset();
    }
    if (!on) {
        cwatch_agent_at = NULL;
        cwatch_site_uninstall();
        cwatch_site_tried = 0;
    }
    cwatch_on = on;
    cwatch_why = on ? "-" : "off";
    return 1;
}
/* The helper of the object with this ID, found as X4 finds it (pure reads, no lock); NULL none.
 * *torn when a read failed. */
static const unsigned char *cwatch_helper(const unsigned char *cache, uint64_t id, int *torn) {
    const unsigned char *head = cache + CWATCH_CACHE_MAP, *best = head, *at = NULL, *helper = NULL;
    uint64_t key = 0;
    *torn = 0;
    if (!sample_read(head + CWATCH_NODE_LEFT, &at, 8)) {
        *torn = 1;
        return NULL;
    }
    for (unsigned depth = 0; at; depth++) {
        const unsigned char *next = NULL;
        if (depth >= CWATCH_DEPTH || !sample_read(at + CWATCH_NODE_KEY, &key, 8)) {
            *torn = 1;
            return NULL;
        }
        if (key < id) {
            if (!sample_read(at + CWATCH_NODE_RIGHT, &next, 8)) {
                *torn = 1;
                return NULL;
            }
        } else {
            best = at;
            if (!sample_read(at + CWATCH_NODE_LEFT, &next, 8)) {
                *torn = 1;
                return NULL;
            }
        }
        at = next;
    }
    if (best == head) {
        return NULL;
    }
    if (!sample_read(best + CWATCH_NODE_KEY, &key, 8) ||
        !sample_read(best + CWATCH_NODE_HELPER, &helper, 8)) {
        *torn = 1;
        return NULL;
    }
    return id < key ? NULL : helper;
}
/* Once a step: presentation/render/render_display.h rdisp_sample in a step frame, the MoveWorker, the
 * simulation at rest. A read that does not hold together counts torn= and the sample stops there. */
static void cwatch_sample(void) {
    if (!cwatch_on) {
        return;
    }
    /* the corridor move's watch goes in here, at rest; best effort, a try every 30th sample */
    if (!cwatch_site_in && !cwatch_cache_test && cwatch_site_tried < 100 && cwatch_samples % 30 == 0) {
        ++cwatch_site_tried;
        cwatch_site_install();
    }
    ++cwatch_samples;
    unsigned char *npc = cwatch_figure ? cwatch_figure() : ffig_own_component();
    const unsigned char *ctl = NULL, *nav = NULL, *cache = cwatch_cache_test, *crowd = NULL, *agents = NULL;
    const void *vt = NULL;
    cwatch_ctl_rva = 0;
    cwatch_index = -1;
    cwatch_state = 0;
    cwatch_body = 0;
    if (!npc) {
        return;
    }
    ++cwatch_figures;
    const unsigned char *body = NULL;
    if (!sample_read(npc + CWATCH_ATTENTION, &cwatch_attention, 4) ||
        !sample_read(npc + CWATCH_AGENT, &cwatch_index, 4) || !sample_read(npc + CWATCH_BODY, &body, 8) ||
        !sample_read(npc + CWATCH_CONTROLLER, &ctl, 8)) {
        ++cwatch_torn;
        return;
    }
    cwatch_body = body != NULL;
    if (!ctl) {
        return;
    }
    if (!sample_read(ctl, &vt, 8)) {
        ++cwatch_torn;
        return;
    }
    const void *crowd_vt = cwatch_vtable_test ? cwatch_vtable_test : (const void *)(X4P(CWATCH_CROWD_VTABLE));
    cwatch_ctl_rva = cwatch_vtable_test ? (vt == crowd_vt ? CWATCH_CROWD_VTABLE : 1u)
                     : (const unsigned char *)vt >= image && (const unsigned char *)vt < X4P(0x6fa9000)
                             ? (uint32_t)(X4R(vt))
                             : 0xffffffffu;
    if (vt != crowd_vt) {
        return;
    }
    ++cwatch_walking;
    if (!sample_read(ctl + CWATCH_CTL_NAV, &nav, 8) || !nav ||
        !sample_read(nav + CWATCH_ID, &cwatch_nav_id, 8)) {
        ++cwatch_torn;
        return;
    }
    if (!cache && (!sample_read(X4P(CWATCH_CACHE), &cache, 8) || !cache)) {
        ++cwatch_torn;
        return;
    }
    int torn = 0;
    const unsigned char *helper = cwatch_helper(cache, cwatch_nav_id, &torn);
    if (torn) {
        ++cwatch_torn;
        return;
    }
    if (!helper) {
        return;
    }
    uint64_t time = 0;
    int32_t count = 0;
    if (!sample_read(helper + CWATCH_HELPER_TIME, &time, 8) ||
        !sample_read(helper + CWATCH_HELPER_CROWD, &crowd, 8)) {
        ++cwatch_torn;
        return;
    }
    ++cwatch_helpers;
    if (cwatch_have_time && time != cwatch_last_time) {
        ++cwatch_time_changes;
    }
    cwatch_last_time = time;
    cwatch_have_time = 1;
    if (!crowd) {
        return;
    }
    if (!sample_read(crowd, &count, 4) || !sample_read(crowd + 8, &agents, 8) || count < 0 ||
        count > CWATCH_AGENTS_MAX) {
        ++cwatch_torn;
        return;
    }
    if (cwatch_index < 0 || cwatch_index >= count || !agents) {
        return;
    }
    unsigned char now[CWATCH_AGENT_SIZE];
    if (!sample_read(agents + (size_t)cwatch_index * CWATCH_AGENT_SIZE, now, sizeof(now))) {
        ++cwatch_torn;
        return;
    }
    cwatch_agent_at = (unsigned char *)agents + (size_t)cwatch_index * CWATCH_AGENT_SIZE;
    if (now[0]) {
        ++cwatch_active;
    }
    cwatch_agent_state = now[CWATCH_AGENT_STATE];
    cwatch_partial = now[CWATCH_AGENT_PARTIAL];
    if (now[0] && cwatch_agent_state == 1) {
        ++cwatch_walk_state;
    }
    memcpy(cwatch_at, now + CWATCH_AGENT_AT, 12);
    memcpy(&cwatch_npath, now + CWATCH_AGENT_NPATH, 4);
    memcpy(cwatch_npos, now + CWATCH_AGENT_NPOS, 12);
    memcpy(cwatch_vel, now + CWATCH_AGENT_VEL, 12);
    memcpy(&cwatch_tref, now + CWATCH_AGENT_TREF, 4);
    memcpy(cwatch_tpos, now + CWATCH_AGENT_TPOS, 12);
    {
        double h = 0, g = 0;
        float topo = 0, replan = 0;
        memcpy(&h, &time, 8);
        if (!cwatch_cache_test) {
            void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
            unsigned char *b = tls ? (unsigned char *)tls[0] : NULL;
            g = *(volatile double *)(X4P(GAME_RVA));
            if (!b || !b[0x10] || !sample_read(b + 0x300, &cwatch_tls, 8)) {
                cwatch_tls = -1;
            }
        }
        memcpy(&topo, now + 0x164, 4);
        memcpy(&replan, now + 0x26c, 4);
        cwatch_hdt = h - cwatch_htime;
        cwatch_gdt = g - cwatch_game;
        cwatch_dtopo = topo - cwatch_topo;
        cwatch_dreplan = replan - cwatch_replan;
        cwatch_htime = h;
        cwatch_game = g;
        cwatch_topo = topo;
        cwatch_replan = replan;
        memcpy(cwatch_dvel, now + 0x1b8, 12);
        memcpy(cwatch_nvel, now + 0x1c4, 12);
        memcpy(&cwatch_ncorners, now + 0x24c, 4);
        memcpy(cwatch_corner, now + 0x208, 12);
        cwatch_cflags = now[0x238];
        memcpy(&cwatch_nsegs, now + 0x11c, 4);
        memcpy(&cwatch_nneis, now + 0x198, 4);
        memcpy(&cwatch_params[0], now + 0x1e0, 4);
        memcpy(&cwatch_params[1], now + 0x1e8, 8);
        cwatch_uflags = now[0x1fc];
        cwatch_qf = now[0x1fe];
        const unsigned char *pathp = NULL;
        memcpy(&pathp, now + 0x20, 8);
        cwatch_path[0] = cwatch_path[1] = 0;
        if (pathp && cwatch_npath > 0) {
            sample_read(pathp, cwatch_path, cwatch_npath > 1 ? 8 : 4);
        }
        uint16_t fl[2] = {0, 0};
        cwatch_incl = cwatch_excl = 0xffff;
        if (cwatch_qf < 16 && sample_read(crowd + 0x380 + (size_t)cwatch_qf * 0x104 + 0x100, fl, 4)) {
            cwatch_incl = fl[0];
            cwatch_excl = fl[1];
        }
        cwatch_poly_note(crowd, cwatch_path[0], cwatch_incl, cwatch_excl, cwatch_at, cwatch_poly[0],
                         sizeof(cwatch_poly[0]), &cwatch_inpoly);
        cwatch_poly_note(crowd, cwatch_path[1], cwatch_incl, cwatch_excl, NULL, cwatch_poly[1],
                         sizeof(cwatch_poly[1]), NULL);
        cwatch_mas_status = 0;
        cwatch_mas_n = -1;
        cwatch_mas_asked = 0;
        memset(cwatch_mas_res, 0, sizeof(cwatch_mas_res));
        memset(cwatch_mas_vis, 0, sizeof(cwatch_mas_vis));
        void *query = NULL;
        const float dt = (float)(cwatch_hdt > 0 && cwatch_hdt < 1 ? cwatch_hdt : 0.0);
        for (int k = 0; k < 3; k++) {
            cwatch_mas_end[k] = cwatch_npos[k] + cwatch_vel[k] * dt;
        }
        cwatch_mas_fn mas =
                cwatch_mas_test ? cwatch_mas_test
                                : (cwatch_cache_test ? NULL : (cwatch_mas_fn)(void *)X4P(CWATCH_MOVE_ALONG));
        if (mas && cwatch_path[0] && cwatch_qf < 16 && sample_read(crowd + 0x13c8, &query, 8) && query) {
            CRITICAL_SECTION *lock = cwatch_mas_test ? NULL : (CRITICAL_SECTION *)(void *)(helper + 0x20);
            if (!lock || TryEnterCriticalSection(lock)) {
                uint32_t vis[16];
                int n = 0;
                __try {
                    cwatch_mas_status =
                            mas(query, cwatch_path[0], cwatch_at, cwatch_mas_end,
                                crowd + 0x380 + (size_t)cwatch_qf * 0x104, cwatch_mas_res, vis, &n, 16);
                    cwatch_mas_asked = 1;
                    cwatch_mas_n = n;
                    for (int k = 0; k < 4 && k < n; k++) {
                        cwatch_mas_vis[k] = vis[k];
                    }
                } __except (EXCEPTION_EXECUTE_HANDLER) {
                    cwatch_mas_status = 0xdeadu;
                }
                if (lock) {
                    LeaveCriticalSection(lock);
                }
            }
        }
    }
    cwatch_crowd_size = count;
    cwatch_crowd_active = 0;
    for (int32_t i = 0; i < count; i++) {
        unsigned char on = 0;
        if (sample_read(agents + (size_t)i * CWATCH_AGENT_SIZE, &on, 1) && on) {
            ++cwatch_crowd_active;
        }
    }
    cwatch_state = now[CWATCH_AGENT_TARGET];
    if (cwatch_state) {
        ++cwatch_target;
    }
    if (cwatch_have_agent && memcmp(now, cwatch_agent_was, sizeof(now))) {
        unsigned first = 0, last = CWATCH_AGENT_SIZE - 1;
        while (first < CWATCH_AGENT_SIZE && now[first] == cwatch_agent_was[first]) {
            ++first;
        }
        while (last > first && now[last] == cwatch_agent_was[last]) {
            --last;
        }
        cwatch_span_first = first;
        cwatch_span_last = last;
        ++cwatch_agent_changes;
    }
    memcpy(cwatch_agent_was, now, sizeof(now));
    cwatch_have_agent = 1;
}
