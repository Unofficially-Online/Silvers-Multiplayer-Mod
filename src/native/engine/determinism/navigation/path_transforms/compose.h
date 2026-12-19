/* Path transforms, part: composition. */

/* ---- Composition ---- */

/* The sites divert only while this is set; the restore clears it first. */
static int ptf_on(void) {
    return InterlockedCompareExchange(&ptf_active, 0, 0) != 0;
}
/* A dock site's call, the chain known to reach b (agent: it holds an Agent's object): X4's hierarchy walk. */
static void *ptf_dock_core(unsigned site, void *a, float *out, void *b, uint64_t flag, ptf_hier_fn native,
                           const unsigned char *object, uint32_t ctrl_vt, int agent,
                           const unsigned char *manager, unsigned *outcome) {
    double time = 0;
    if (!manager || !read_local(manager + PTF_PASS_TIME, &time, 8) || !isfinite(time)) {
        *outcome = PTF_OUT_FAILURE;
        ptf_stage = "pass_time";
        InterlockedIncrement64(&ptf_failures);
        return native(a, out, b, flag);
    }
    __declspec(align(16)) float sim[16];
    memcpy(sim, out, sizeof(sim));
    void *from = a, *to = b;
    int ok = 1;
    const ptf_walk_fn walk = ptf_walk_native ? ptf_walk_native : (ptf_walk_fn)(void *)(X4P(PTF_WALK));
    ++ptf_dock_depth;
    __try {
        walk(sim, NULL, &from, &to);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = 0;
    }
    --ptf_dock_depth;
    if (!ok) {
        *outcome = PTF_OUT_FAILURE;
        ptf_stage = "dock_walk";
        InterlockedIncrement64(&ptf_failures);
        return native(a, out, b, flag);
    }
    ptf_last_time = time;
    if (agent) {
        InterlockedIncrement64(&ptf_dock_agents);
    }
    if (object) {
        InterlockedIncrement64(&ptf_objects);
    }
    if (ptf_mode == PTF_OBSERVE) {
        *outcome = PTF_OUT_OBSERVE;
        void *result = native(a, out, b, flag);
        const int differs = memcmp(sim, out, sizeof(sim)) != 0;
        if (differs) {
            InterlockedIncrement64(&ptf_differs);
        }
        if (object || agent || differs) {
            ptf_row(site, a, b, object, ctrl_vt, time, sim, out, differs, 0);
        }
        return result;
    }
    *outcome = PTF_OUT_DIVERTED;
    InterlockedIncrement64(&ptf_diverted);
    memcpy(out, sim, sizeof(sim));
    if (object) {
        ptf_row(site, a, b, object, ctrl_vt, time, sim, NULL, 0, 0);
    }
    return out;
}
/* b is not above a ('all', 'observe'): both chains composed up to their first common live ancestor. */
static void *ptf_sibling_core(unsigned site, unsigned char *a, float *out, unsigned char *b, uint64_t flag,
                              ptf_hier_fn native, ptf_gtr_fn gtr, const unsigned char *manager,
                              double outside_time, unsigned *outcome) {
    unsigned char *above[PTF_DEPTH], *c = NULL, *link = a;
    unsigned n = 0;
    for (; link && n < PTF_DEPTH; n++) {
        above[n] = link;
        unsigned char *parent = NULL;
        if (!read_local(link + PTF_PARENT, &parent, 8)) {
            break;
        }
        link = parent;
    }
    link = b;
    for (unsigned depth = 0; link && depth < PTF_DEPTH && !c; depth++) {
        for (unsigned i = 0; i < n; i++) {
            if (above[i] == link) {
                c = link;
                break;
            }
        }
        unsigned char *parent = NULL;
        if (c || !read_local(link + PTF_PARENT, &parent, 8)) {
            break;
        }
        link = parent;
    }
    unsigned char *oa = NULL, *ob = NULL;
    uint32_t va = 0, vb = 0;
    const int ca = !c       ? 0
                   : a == c ? 1
                            : ptf_chain(a, c, &oa, &va),
              cb = !c       ? 0
                   : b == c ? 1
                            : ptf_chain(b, c, &ob, &vb);
    if (ca < 0 || cb < 0) {
        *outcome = PTF_OUT_NAV;
        InterlockedIncrement64(&ptf_nav);
        return native(a, out, b, flag);
    }
    if (!ca || !cb) {
        *outcome = PTF_OUT_NOT_ANCESTOR;
        InterlockedIncrement64(&ptf_not_ancestor);
        return native(a, out, b, flag);
    }
    double time = outside_time;
    if (!isfinite(time) && (!manager || !read_local(manager + PTF_PASS_TIME, &time, 8) || !isfinite(time))) {
        *outcome = PTF_OUT_FAILURE;
        ptf_stage = "pass_time";
        InterlockedIncrement64(&ptf_failures);
        return native(a, out, b, flag);
    }
    static const float identity[16] = {0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    __declspec(align(16)) float ta[16], tb[16], sim[16];
    memcpy(ta, out, sizeof(ta));
    memcpy(tb, identity, sizeof(tb));
    int ok = 1;
    __try {
        if (a != c) {
            gtr(a, ta, time, c, 0);
        }
        if (b != c) {
            gtr(b, tb, time, c, 0);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = 0;
    }
    if (!ok) {
        *outcome = PTF_OUT_FAILURE;
        ptf_stage = "compose";
        InterlockedIncrement64(&ptf_failures);
        return native(a, out, b, flag);
    }
    const float d[3] = {ta[0] - tb[0], ta[1] - tb[1], ta[2] - tb[2]};
    for (unsigned j = 0; j < 3; j++) {
        sim[j] = d[0] * tb[4 + 4 * j] + d[1] * tb[5 + 4 * j] + d[2] * tb[6 + 4 * j];
    }
    sim[3] = ta[3];
    for (unsigned i = 0; i < 3; i++) {
        for (unsigned j = 0; j < 3; j++) {
            sim[4 + 4 * i + j] = ta[4 + 4 * i] * tb[4 + 4 * j] + ta[5 + 4 * i] * tb[5 + 4 * j] +
                                 ta[6 + 4 * i] * tb[6 + 4 * j];
        }
        sim[7 + 4 * i] = ta[7 + 4 * i];
    }
    ptf_last_time = time;
    const unsigned char *object = oa ? oa : ob;
    const uint32_t ctrl_vt = oa ? va : vb;
    if (ptf_mode == PTF_OBSERVE) {
        *outcome = PTF_OUT_OBSERVE;
        void *result = native(a, out, b, flag);
        const int differs = memcmp(sim, out, sizeof(sim)) != 0;
        if (differs) {
            InterlockedIncrement64(&ptf_differs);
            ptf_row(site, a, b, object, ctrl_vt, time, sim, out, 1, 0);
        }
        return result;
    }
    *outcome = PTF_OUT_DIVERTED;
    InterlockedIncrement64(&ptf_diverted);
    InterlockedIncrement64(&ptf_siblings);
    memcpy(out, sim, sizeof(sim));
    return out;
}
/* One call of a site: cls the thread's path_thread_class, tls its TLS block, manager the PathingManager. */
static void *ptf_call_core(unsigned site, void *a, float *out, void *b, uint64_t flag, unsigned cls,
                           const unsigned char *tls, ptf_hier_fn native, ptf_gtr_fn gtr,
                           const unsigned char *manager, unsigned *outcome) {
    uint32_t view = 1;
    /* 'all+outside': a call outside a pass is composed at the thread's own game time (the time a client that
     * does not view the objects composes them at) */
    double outside_time = NAN;
    /* The route calculator's calls (its own thread, at the spline phase's points): at the pass's time */
    const int route = site == PTF_SITE_ROUTE || site == PTF_SITE_ROUTE + 1u;
    if (route) {
        if (!ptf_on() || !stats.active || boot_phase != 3 || !manager ||
            !read_local(manager + PTF_PASS_TIME, &outside_time, 8) || !isfinite(outside_time)) {
            *outcome = PTF_OUT_OUTSIDE;
            InterlockedIncrement64(&ptf_outside);
            return native(a, out, b, flag);
        }
    } else if (!ptf_on() || !stats.active || boot_phase != 3 || cls != PATH_THREAD_PASS || !tls ||
               !read_local(tls + PTF_TLS_VIEW, &view, 4) || view) {
        if (ptf_mode != PTF_ALL_OUTSIDE || site >= PTF_SITE_DOCK || !ptf_on() || !stats.active ||
            boot_phase != 3 || !tls || !read_local(tls + X4_OFF_THREAD_STATE_GAME_TIME, &outside_time, 8) ||
            !isfinite(outside_time)) {
            *outcome = PTF_OUT_OUTSIDE;
            InterlockedIncrement64(&ptf_outside);
            return native(a, out, b, flag);
        }
        view = 1;
        read_local(tls + PTF_TLS_VIEW, &view, 4);
        InterlockedIncrement64(view ? &ptf_outside_composed_view : &ptf_outside_composed);
    }
    if ((flag & 0xff) || !a || !b || a == b || !out) {
        *outcome = PTF_OUT_TRIVIAL;
        InterlockedIncrement64(&ptf_trivial);
        return native(a, out, b, flag);
    }
    unsigned char *object;
    uint32_t ctrl_vt;
    const int chain = ptf_chain(a, b, &object, &ctrl_vt);
    const unsigned nested = ptf_dock_depth; /* a call of the walk's sites from inside a dock site's walk */
    if (ptf_mode == PTF_OBSERVE && !nested) {
        InterlockedIncrement64(&ptf_parent_calls);
        if (ptf_published_differs(a) || ptf_published_differs(b)) {
            InterlockedIncrement64(&ptf_parent_differs);
        }
    }
    /* A route keeps X4's call unless the chain up to its space holds an object without an Agent (a drifting
     * wreck or fragment, whose published pose each client wrote at its own frame time). */
    if (route && (chain <= 0 || !object)) {
        *outcome = chain < 0 ? PTF_OUT_NAV : !chain ? PTF_OUT_NOT_ANCESTOR : PTF_OUT_SPACES;
        InterlockedIncrement64(chain < 0 ? &ptf_nav : !chain ? &ptf_not_ancestor : &ptf_spaces);
        return native(a, out, b, flag);
    }
    if (site >= PTF_SITE_DOCK && chain && (chain > 0 || ptf_is_ancestor(a, b))) {
        return ptf_dock_core(site, a, out, b, flag, native, object, ctrl_vt, chain < 0, manager, outcome);
    }
    if (site >= PTF_SITE_DOCK) {
        *outcome = PTF_OUT_NOT_ANCESTOR;
        InterlockedIncrement64(&ptf_not_ancestor);
        return native(a, out, b, flag);
    }
    if (chain < 0) {
        *outcome = PTF_OUT_NAV;
        InterlockedIncrement64(&ptf_nav);
        return native(a, out, b, flag);
    }
    if (!chain) {
        if (ptf_mode == PTF_SIM || nested) {
            *outcome = PTF_OUT_NOT_ANCESTOR;
            InterlockedIncrement64(&ptf_not_ancestor);
            return native(a, out, b, flag);
        }
        return ptf_sibling_core(site, a, out, b, flag, native, gtr, manager, outside_time, outcome);
    }
    /* Spaces only (zones, sectors, parts): 'sim' keeps stock's bits there; 'all' composes them too. */
    if (!object && ptf_mode == PTF_SIM && !nested) {
        *outcome = PTF_OUT_SPACES;
        InterlockedIncrement64(&ptf_spaces);
        return native(a, out, b, flag);
    }
    double time = outside_time;
    if (!isfinite(time) && (!manager || !read_local(manager + PTF_PASS_TIME, &time, 8) || !isfinite(time))) {
        *outcome = PTF_OUT_FAILURE;
        ptf_stage = "pass_time";
        InterlockedIncrement64(&ptf_failures);
        return native(a, out, b, flag);
    }
    __declspec(align(16)) float sim[16];
    memcpy(sim, out, sizeof(sim));
    int ok = 1;
    __try {
        gtr(a, sim, time, b, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = 0;
    }
    if (!ok) {
        *outcome = PTF_OUT_FAILURE;
        ptf_stage = "compose";
        InterlockedIncrement64(&ptf_failures);
        return native(a, out, b, flag);
    }
    ptf_last_time = time;
    if (object) {
        InterlockedIncrement64(&ptf_objects);
    }
    if (ptf_mode == PTF_OBSERVE && !nested) {
        *outcome = PTF_OUT_OBSERVE;
        void *result = native(a, out, b, flag);
        const int differs = memcmp(sim, out, sizeof(sim)) != 0;
        if (differs) {
            InterlockedIncrement64(&ptf_differs);
        }
        if (object || differs) {
            ptf_row(site, a, b, object, ctrl_vt, time, sim, out, differs, 0);
        }
        return result;
    }
    *outcome = PTF_OUT_DIVERTED;
    InterlockedIncrement64(&ptf_diverted);
    memcpy(out, sim, sizeof(sim));
    if (object) {
        ptf_row(site, a, b, object, ctrl_vt, time, sim, NULL, 0, 0);
    }
    return out;
}
