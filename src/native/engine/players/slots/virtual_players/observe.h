/* Virtual players, part: 'observe': the InputMapping census, arming, and each pass's hashes and guard-page
 * diff. */

/* Census of the three multimaps (node: +0 parent, +8 left, +0x10 right, +0x20
 * key, +0x28 handler; the map object's +8 is the root, as 1255cd0 walks it). */
static int vpl_census_tree(unsigned char *header, unsigned kind, const unsigned char *base) {
    unsigned char *x = NULL, *next = NULL;
    unsigned steps = 0;
    if (!sample_read(header + 8, &x, 8)) {
        return 0;
    }
    if (!x) {
        return 1;
    }
    for (;;) {
        if (!sample_read(x + 8, &next, 8)) {
            return 0;
        }
        if (!next) {
            break;
        }
        x = next;
        if (++steps > 4096) {
            return 0;
        }
    }
    while (x && x != header) {
        int key = 0;
        void *handler = NULL;
        unsigned char *right = NULL;
        if (++steps > 8192 || !sample_read(x + 0x20, &key, 4) || !sample_read(x + 0x28, &handler, 8) ||
            !sample_read(x + 0x10, &right, 8)) {
            return 0;
        }
        unsigned cls = vpl_handler_kind((uintptr_t)handler, base);
        ++vpl_census[kind][cls];
        ++vpl_census_nodes;
        if (cls == VPL_H_UNKNOWN || cls == VPL_H_ADDON) {
            if (vpl_census_listed < VPL_CENSUS_LIST) {
                uintptr_t h = (uintptr_t)handler, b = (uintptr_t)base;
                vpl_census_list[vpl_census_listed].kind = (unsigned char)kind;
                vpl_census_list[vpl_census_listed].cls = (unsigned char)cls;
                vpl_census_list[vpl_census_listed].id = (unsigned short)key;
                vpl_census_list[vpl_census_listed].rva =
                        h >= b && h - b < VPL_IMAGE_SPAN ? (unsigned)(h - b) : 0xffffffffu;
                ++vpl_census_listed;
            } else {
                ++vpl_census_dropped;
            }
        }
        if (right) {
            x = right;
            for (;;) {
                if (!sample_read(x + 8, &next, 8)) {
                    return 0;
                }
                if (!next) {
                    break;
                }
                x = next;
                if (++steps > 8192) {
                    return 0;
                }
            }
        } else {
            unsigned char *p = NULL, *c = x, *pl = NULL;
            for (;;) {
                if (!sample_read(c, &p, 8) || !p || !sample_read(p + 8, &pl, 8)) {
                    return 0;
                }
                if (pl == c) {
                    break;
                }
                c = p;
                if (++steps > 8192) {
                    return 0;
                }
            }
            x = p;
        }
    }
    return 1;
}
static int vpl_census_take(unsigned char *base) {
    unsigned char *input = NULL;
    memset(vpl_census, 0, sizeof(vpl_census));
    vpl_census_nodes = vpl_census_listed = vpl_census_dropped = 0;
    if (!sample_read(X4B(base, VPL_INPUT), &input, 8) || !input) {
        return 0;
    }
    for (unsigned k = 0; k < 3; k++) {
        if (!vpl_census_tree(input + VPL_MAPPING + 0x40 * k, k, base)) {
            return 0;
        }
    }
    return 1;
}
static int vpl_pins(void) {
    if (!vpl_pins_checked) {
        int ok = 1;
        for (unsigned i = 0; ok && i < VPL_PIN_COUNT; i++) {
            if (!(ok = hash_ok(X4P(vpl_pin_table[i].rva), vpl_pin_table[i].size, vpl_pin_table[i].sha))) {
                pin_failed_rva = vpl_pin_table[i].rva;
            }
        }
        vpl_pins_checked = ok ? 1 : -1;
    }
    return vpl_pins_checked == 1;
}
static void vpl_guard_setup(void) {
    memset(vpl_guard_declared, 0, sizeof(vpl_guard_declared));
    for (unsigned g = 0; g < VPL_GUARD_COUNT; g++) {
        for (unsigned i = 0; i < VPL_REGION_COUNT; i++) {
            const vpl_region *r = &vpl_regions[i];
            if (r->base != VPL_BASE_IMAGE) {
                continue;
            }
            for (unsigned j = 0; j < r->size; j++) {
                unsigned a = r->offset + j;
                if (a >= vpl_guard_pages[g] && a < vpl_guard_pages[g] + 4096u) {
                    vpl_guard_declared[g][a - vpl_guard_pages[g]] = 1;
                }
            }
        }
    }
    for (unsigned g = 0; g < VPL_GUARD_COUNT; g++) {
        if (VPL_REENTRY >= vpl_guard_pages[g] && VPL_REENTRY < vpl_guard_pages[g] + 4096u) {
            vpl_guard_declared[g][VPL_REENTRY - vpl_guard_pages[g]] = 1;
        }
    }
    /* Neighbour k owns its guard bytes as 2+k (never a declared byte: the tables are disjoint). */
    for (unsigned k = 0; k < VPL_NEIGHBOUR_COUNT; k++) {
        for (unsigned g = 0; g < VPL_GUARD_COUNT; g++) {
            unsigned lo = vpl_neighbours[k].offset, hi = lo + vpl_neighbours[k].size,
                     page = vpl_guard_pages[g];
            for (unsigned a = lo > page ? lo : page; a < hi && a < page + 4096u; a++) {
                if (!vpl_guard_declared[g][a - page]) {
                    vpl_guard_declared[g][a - page] = (unsigned char)(2u + k);
                }
            }
        }
    }
    vpl_guard_have = 0;
    memset(vpl_guard_ever, 0, sizeof(vpl_guard_ever));
    vpl_undeclared_changes = 0;
    memset(vpl_neighbour_changes, 0, sizeof(vpl_neighbour_changes));
}
static int vpl_arm_using(unsigned char *base, vpl_controller_fn controller) {
    if (vpl_armed) {
        return vpl_e.base == base;
    }
    if (!base || !controller || vpl_block_bytes(0xffu) > (int)VPL_BLOCK_MAX) {
        return 0;
    }
    vpl_e.base = base;
    vpl_e.controller = controller;
    vpl_guard_setup();
    vpl_armed = 1;
    vpl_stage = "armed";
    return 1;
}
/* gate.virtual_players('observe'): before the first admitted tick, MoveWorker,
 * pins intact. An identical rerun after a loading-UI reload succeeds. */
static int vpl_arm(void) {
    if (vpl_armed) {
        return vpl_e.base == image;
    }
    if (stats.issued || GetCurrentThreadId() != ui_thread || !image || !vpl_pins()) {
        return 0;
    }
    return vpl_arm_using(image, (vpl_controller_fn)(X4P(VPL_CONTROLLER_RVA)));
}
static unsigned char *vpl_player_of(unsigned char *base) {
    unsigned char *universe = NULL, *player = NULL;
    if (!sample_read(X4B(base, VPL_UNIVERSE), &universe, 8)) {
        return NULL;
    }
    if (!sample_read(universe ? universe + 0x230 : X4B(base, VPL_PLAYER_NONE), &player, 8)) {
        return NULL;
    }
    return player;
}
static void vpl_guard_pass(unsigned char *base) {
    unsigned char moved[VPL_NEIGHBOUR_COUNT] = {0};
    for (unsigned g = 0; g < VPL_GUARD_COUNT; g++) {
        unsigned char page[4096];
        if (!sample_read(X4B(base, vpl_guard_pages[g]), page, sizeof(page))) {
            ++vpl_read_failures;
            continue;
        }
        if (vpl_guard_have) {
            for (unsigned i = 0; i < 4096u; i++) {
                unsigned char owner = vpl_guard_declared[g][i];
                if (owner == 1 || page[i] == vpl_guard_prev[g][i]) {
                    continue;
                }
                if (owner >= 2) {
                    moved[owner - 2] = 1;
                    continue;
                }
                if (!(vpl_guard_ever[g][i >> 3] >> (i & 7) & 1u)) {
                    vpl_guard_ever[g][i >> 3] |= (unsigned char)(1u << (i & 7));
                }
                ++vpl_undeclared_changes;
            }
        }
        memcpy(vpl_guard_prev[g], page, sizeof(page));
    }
    for (unsigned k = 0; k < VPL_NEIGHBOUR_COUNT; k++) {
        vpl_neighbour_changes[k] += moved[k];
    }
    vpl_guard_have = 1;
}
/* One region's bytes into a hash: a pointer region by its component's portable ID
 * (0 for none, 1 without one), so clients compare what it points to, not where. */
static uint64_t vpl_region_hash(const vpl_region *r, const unsigned char *bytes, uint64_t h) {
    if (!r->pointer) {
        return vpl_fnv(bytes, r->size, h);
    }
    unsigned char *object = NULL;
    uint64_t runtime = 0, portable = 0;
    memcpy(&object, bytes, 8);
    if (object) {
        portable = read_local(object + 8, &runtime, 8) && runtime ? world_identity_portable(runtime) : 0;
    }
    if (object && !portable) {
        portable = 1;
    }
    return vpl_fnv((const unsigned char *)&portable, 8, h);
}
