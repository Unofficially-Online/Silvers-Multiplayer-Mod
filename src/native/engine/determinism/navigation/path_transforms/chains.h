/* Path transforms, part: portable keys, live chains and the rows of a call. */

/* ---- Portable keys and live chains ---- */

/* The portable key of a component or of its nearest keyed ancestor (+0x70), depth walked; 0 none. */
static ptf_ref_t ptf_ref(const unsigned char *component) {
    ptf_ref_t r = {0, WORLD_KEY_NONE, 0};
    for (unsigned depth = 0; component && depth <= 8u; depth++) {
        uint64_t id = 0;
        unsigned klass;
        unsigned char *parent = NULL;
        if (!read_local(component + 8, &id, 8)) {
            break;
        }
        uint64_t key = id ? world_identity_key(id, &klass) : 0;
        if (key) {
            r.key = key;
            r.klass = klass;
            r.depth = depth;
            return r;
        }
        if (!read_local(component + PTF_PARENT, &parent, 8)) {
            break;
        }
        component = parent;
    }
    r.depth = 0xffu;
    return r;
}
/* a's live chain up to b. 1: b is an ancestor within PTF_DEPTH links and no link is an agent's object;
 * 0: not an ancestor; -1: a link with a NavigationController. *object: the first class-0x49 link without one
 * (its controller's vtable RVA in *ctrl_vt), else NULL. */
static int ptf_chain(unsigned char *a, const unsigned char *b, unsigned char **object, uint32_t *ctrl_vt) {
    *object = NULL;
    *ctrl_vt = 0;
    unsigned char *link = a;
    for (unsigned depth = 0; depth < PTF_DEPTH && link; depth++) {
        if (link == b) {
            return 1;
        }
        void **vtable = NULL;
        ptf_class_fn is_of = NULL;
        char is_object = 0;
        if (!read_local(link, &vtable, 8) || !vtable ||
            !read_local((unsigned char *)vtable + PTF_CLASS_SLOT, &is_of, 8) || !is_of) {
            return 0;
        }
        __try {
            is_object = is_of(link, PTF_CLASS_OBJECT);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return 0;
        }
        if (is_object) {
            unsigned char *controller = NULL, *back = NULL;
            uintptr_t vt = 0;
            if (read_local(link + PTF_CONTROLLER, &controller, 8) && controller &&
                read_local(controller, &vt, 8)) {
                if (pslot_canonical_vtable(vt) == (uintptr_t)(X4P(PTF_NAV_VTABLE)) &&
                    read_local(controller + 0x28, &back, 8) && back == link) {
                    return -1;
                }
                if (!*object) {
                    *object = link;
                    const unsigned char *v = (const unsigned char *)pslot_canonical_vtable(vt);
                    *ctrl_vt = v >= image && v < X4P(0x6fa9000) ? (uint32_t)(X4R(v)) : 0xffffffffu;
                }
            } else if (!*object) {
                *object = link;
            }
        }
        unsigned char *parent = NULL;
        if (!read_local(link + PTF_PARENT, &parent, 8)) {
            return 0;
        }
        link = parent;
    }
    return 0;
}
/* b is a live ancestor of a within PTF_DEPTH links. */
static int ptf_is_ancestor(const unsigned char *a, const unsigned char *b) {
    const unsigned char *link = a;
    for (unsigned depth = 0; depth < PTF_DEPTH && link; depth++) {
        if (link == b) {
            return 1;
        }
        unsigned char *parent = NULL;
        if (!read_local(link + PTF_PARENT, &parent, 8)) {
            return 0;
        }
        link = parent;
    }
    return 0;
}
/* 1 when a link of x's live chain has another published parent than its live one. */
static int ptf_published_differs(const unsigned char *x) {
    uint32_t bank = 0;
    if (ptf_test_bank) {
        bank = *ptf_test_bank;
    } else if (!read_local(X4P(PTF_PUBLISHED_BANK), &bank, 4)) {
        return 0;
    }
    if (bank > 1u) {
        return 0;
    }
    for (unsigned depth = 0; x && depth < PTF_DEPTH; depth++) {
        unsigned char *live = NULL, *published = NULL;
        if (!read_local(x + PTF_PARENT, &live, 8) ||
            !read_local(x + PTF_PUBLISHED_PARENT + 0x80u * bank, &published, 8)) {
            return 0;
        }
        if (live != published) {
            return 1;
        }
        x = live;
    }
    return 0;
}

/* ---- Rows of a call ---- */

/* The ship whose update this thread runs: the Agent update's (agent.h), else the Steering update's. */
static unsigned char *ptf_stepping_ship(void) {
    unsigned char *agent = agent_current, *ship = NULL;
    if (!agent && flight_current_model &&
        !read_local((const unsigned char *)flight_current_model + 0x10, &agent, 8)) {
        agent = NULL;
    }
    if (!agent || !x4_navigation_agent_read_component_at(agent, &ship, 8)) {
        return NULL;
    }
    return ship;
}
/* At most PTF_ROWS_PER_TICK rows a tick; dropped= counts the rest. */
static void ptf_row(unsigned site, const unsigned char *a, const unsigned char *b,
                    const unsigned char *object, uint32_t ctrl_vt, double time, const float *sim,
                    const float *native, int differs, unsigned win) {
    if (!ptf_ring) {
        return;
    }
    if (InterlockedIncrement64(&ptf_tick_rows) > (LONG64)PTF_ROWS_PER_TICK) {
        InterlockedIncrement64(&ptf_dropped);
        return;
    }
    LONG64 index = InterlockedIncrement64(&ptf_rows) - 1;
    ptf_row_t *r = &ptf_ring[(uint64_t)index % PTF_RING];
    InterlockedExchange64(&r->ready, 0);
    r->tick = stats.issued;
    r->site = site;
    r->mode = (unsigned)ptf_mode;
    r->differs = (unsigned)differs;
    r->object = object != NULL;
    r->a = ptf_ref(a);
    r->b = ptf_ref(b);
    r->obj = ptf_ref(object);
    r->ctrl_vt = ctrl_vt;
    r->time = time;
    r->win = win;
    r->dock = 0;
    memset(&r->ship, 0, sizeof(r->ship));
    if (ptf_dock_rows) {
        r->dock = 2;
        r->ship = ptf_ref(ptf_stepping_ship());
    } /* the dock rows' option: every row names the stepping ship */
    memcpy(r->sim, sim, sizeof(r->sim));
    if (native) {
        memcpy(r->native, native, sizeof(r->native));
    } else {
        memset(r->native, 0, sizeof(r->native));
    }
    InterlockedExchange64(&r->ready, index + 1);
}
