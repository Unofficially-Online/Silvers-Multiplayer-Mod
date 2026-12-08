/* Virtual players, part: the status row and the measurement rows. */

static int vps_status(char *out, size_t capacity) {
    int n = snprintf(
            out, capacity,
            " spike=construct spike_stage=%s why=%s at=%llu due=%llu p1_refs=%d p2_refs=%d singleton=%d rng=%d render=%d "
            "context=%d guard=%llu checks=%llu",
            vps_stage, vps_why, (unsigned long long)vps_at, (unsigned long long)vps_tick, vps_p1_refs,
            vps_p2_refs, vps_singleton_moved, vps_rng_moved, vps_render_moved, vps_context_moved,
            (unsigned long long)vps_guard_bytes, (unsigned long long)vps_checks);
    if (n <= 0 || (size_t)n >= capacity) {
        return 0;
    }
    for (unsigned i = 0; i < vps_guard_listed; i++) {
        int more = snprintf(out + n, capacity - (size_t)n, "%s%x", i ? "," : " guard_at=", vps_guard_rva[i]);
        if (more < 0 || (size_t)(n + more) >= capacity) {
            return 0;
        }
        n += more;
    }
    return n;
}
/* One observation per admitted frame (MoveWorker, pathing pass not released);
 * 0 = the spike failed (the gate stops with VPS_STOP_REASON). */
static int vpl_pass_using(uint64_t tick, unsigned char *base) {
    if (!vpl_armed) {
        return 1;
    }
    if (!vps_pass(tick, base)) {
        return 0;
    }
    ++vpl_passes;
    vpl_last_tick = tick;
    unsigned char *player = vpl_player_of(base), *controller = NULL, *component = NULL;
    uintptr_t vtable = 0;
    unsigned char bound = 0, reentry = 1;
    if (!sample_read(X4B(base, VPL_REENTRY), &reentry, 1) || reentry) {
        ++vpl_reentry_seen;
    }
    if (!player) {
        ++vpl_missing;
        vpl_stage = "no_player";
        vpl_have_prev = 0;
        return 1;
    }
    controller = (unsigned char *)vpl_e.controller(X4B(base, VPL_GAME));
    if (controller &&
        (!sample_read(controller, &vtable, 8) || vtable != (uintptr_t)(X4B(base, VPL_CONTROLLER_VTABLE)))) {
        controller = NULL;
    }
    if (controller &&
        (!sample_read(controller + 0x28, &component, 8) || !sample_read(controller + 0xe0, &bound, 1))) {
        controller = NULL;
    }
    if (controller && !bound) {
        ++vpl_unbound;
    }
    if (vpl_seen_player &&
        (player != vpl_seen_player || controller != vpl_seen_controller || component != vpl_seen_component)) {
        ++vpl_identity_changes;
    }
    vpl_seen_player = player;
    vpl_seen_controller = controller;
    vpl_seen_component = component;
    int n = vpl_gather(base, player, 0xffu, vpl_now, sizeof(vpl_now));
    if (n < 0) {
        ++vpl_read_failures;
        vpl_stage = "read_failed";
        vpl_have_prev = 0;
        return 1;
    }
    uint64_t hash[VPL_CLASSES];
    for (unsigned c = 0; c < VPL_CLASSES; c++) {
        hash[c] = 0xcbf29ce484222325ULL;
    }
    size_t at = 0;
    vpl_changed_mask = 0;
    for (unsigned i = 0; i < VPL_REGION_COUNT; i++) {
        const vpl_region *r = &vpl_regions[i];
        hash[r->cls] = vpl_region_hash(r, vpl_now + at, hash[r->cls]);
        if (vpl_have_prev && memcmp(vpl_now + at, vpl_prev + at, r->size)) {
            vpl_changed_mask |= 1ULL << i;
            if (!vpl_region_changes[i]++) {
                vpl_region_first[i] = tick;
            }
            vpl_region_last[i] = tick;
            ++vpl_class_changes[r->cls];
            if (r->cls == VPL_CONFIG) {
                ++vpl_config_changes;
            }
        }
        at += r->size;
    }
    memcpy(vpl_class_hash, hash, sizeof(hash));
    memcpy(vpl_prev, vpl_now, (size_t)n);
    vpl_have_prev = 1;
    vpl_guard_pass(base);
    if (!vpl_census_done && !vpl_census_take(base)) {
        if (++vpl_census_failures >= 600) {
            vpl_census_done = -1;
        }
    } /* retried while the input object settles */
    else if (!vpl_census_done) {
        vpl_census_done = 1;
    }
    vpl_stage = vpl_config_changes ? "config_changed" : controller ? "observing" : "no_controller";
    return 1;
}
static int vpl_pass(uint64_t tick) {
    return !vpl_armed || GetCurrentThreadId() != ui_thread || vpl_pass_using(tick, vpl_e.base);
}
/* gate.virtual_players('construct', tick): 'observe' plus the spike; an identical
 * rerun after a loading-UI reload succeeds, any other combination is refused. */
static int vps_arm(uint64_t tick) {
    if (tick < 2 || tick > 18000) {
        return 0;
    }
    if (vps_mode) {
        return vpl_armed && vps_tick == tick;
    }
    if (vpl_armed || !vps_pins() || !vpl_arm()) {
        return 0;
    }
    vps_create = (vps_create_fn)(X4P(VPS_FACTORY));
    vps_rng_word = vps_tls_rng;
    vps_mode = 1;
    vps_tick = tick;
    vps_stage = "waiting";
    vps_why = "-";
    return 1;
}

static int vpl_status(char *out, size_t capacity) {
    if (!vpl_armed) {
        return 0;
    }
    int n = snprintf(
            out, capacity,
            "mode=%s stage=%s passes=%llu tick=%llu player=%d controller=%d missing=%llu unbound=%llu reentry=%llu "
            "identity=%llu sim=%016llx device=%016llx local=%016llx option=%016llx shared=%016llx config=%016llx changed=%llx "
            "changes=%llu/%llu/%llu/%llu/%llu config_changes=%llu undeclared=%llu census=%d nodes=%u read_failures=%llu",
            vps_mode ? "construct" : "observe", vpl_stage, (unsigned long long)vpl_passes,
            (unsigned long long)vpl_last_tick, vpl_seen_player != NULL, vpl_seen_controller != NULL,
            (unsigned long long)vpl_missing, (unsigned long long)vpl_unbound,
            (unsigned long long)vpl_reentry_seen, (unsigned long long)vpl_identity_changes,
            (unsigned long long)vpl_class_hash[VPL_SIM], (unsigned long long)vpl_class_hash[VPL_DEVICE],
            (unsigned long long)vpl_class_hash[VPL_LOCAL], (unsigned long long)vpl_class_hash[VPL_OPTION],
            (unsigned long long)vpl_class_hash[VPL_SHARED], (unsigned long long)vpl_class_hash[VPL_CONFIG],
            (unsigned long long)vpl_changed_mask, (unsigned long long)vpl_class_changes[VPL_SIM],
            (unsigned long long)vpl_class_changes[VPL_DEVICE],
            (unsigned long long)vpl_class_changes[VPL_LOCAL],
            (unsigned long long)vpl_class_changes[VPL_OPTION],
            (unsigned long long)vpl_class_changes[VPL_SHARED], (unsigned long long)vpl_config_changes,
            (unsigned long long)vpl_undeclared_changes, vpl_census_done, vpl_census_nodes,
            (unsigned long long)vpl_read_failures);
    if (n <= 0 || (size_t)n >= capacity) {
        return 0;
    }
    if (vps_mode) {
        int more = vps_status(out + n, capacity - (size_t)n);
        if (!more) {
            return 0;
        }
        n += more;
    }
    return n;
}
/* name:class:changes:first:last per region. */
static int vpl_regions_text(char *out, size_t capacity) {
    int n = 0;
    out[0] = 0;
    for (unsigned i = 0; i < VPL_REGION_COUNT; i++) {
        int more = snprintf(out + n, capacity - (size_t)n, "%s%s:%s:%llu:%llu:%llu", n ? "," : "",
                            vpl_regions[i].name, vpl_class_names[vpl_regions[i].cls],
                            (unsigned long long)vpl_region_changes[i],
                            (unsigned long long)vpl_region_first[i], (unsigned long long)vpl_region_last[i]);
        if (more < 0 || (size_t)(n + more) >= capacity) {
            return 0;
        }
        n += more;
    }
    return n;
}
/* Per-region FNV-1a of the last pass, in table order (lanes compare these to find a differing region). */
static int vpl_hashes_text(char *out, size_t capacity) {
    int n = 0;
    size_t at = 0;
    out[0] = 0;
    if (!vpl_have_prev) {
        return 0;
    }
    for (unsigned i = 0; i < VPL_REGION_COUNT; i++) {
        uint64_t h = vpl_region_hash(&vpl_regions[i], vpl_prev + at, 0xcbf29ce484222325ULL);
        at += vpl_regions[i].size;
        int more = snprintf(out + n, capacity - (size_t)n, "%s%s:%016llx", n ? "," : "", vpl_regions[i].name,
                            (unsigned long long)h);
        if (more < 0 || (size_t)(n + more) >= capacity) {
            return 0;
        }
        n += more;
    }
    return n;
}
/* Raw bytes of one class from the last pass (hex, table order): config/option values to diff lanes. */
static int vpl_raw_text(unsigned cls, char *out, size_t capacity) {
    size_t at = 0;
    int n = 0;
    out[0] = 0;
    if (!vpl_have_prev || cls < VPL_SIM || cls >= VPL_CLASSES) {
        return 0;
    }
    for (unsigned i = 0; i < VPL_REGION_COUNT; i++) {
        const vpl_region *r = &vpl_regions[i];
        if (r->cls == cls) {
            if ((size_t)n + 2u * r->size + 1u >= capacity) {
                return 0;
            }
            pilot_hex(vpl_prev + at, r->size, out + n);
            n += (int)(2u * r->size);
        }
        at += r->size;
    }
    return n;
}
/* name:passes for every neighbour (passes in which any of its guard bytes changed). */
static int vpl_neighbours_text(char *out, size_t capacity) {
    int n = 0;
    out[0] = 0;
    for (unsigned k = 0; k < VPL_NEIGHBOUR_COUNT; k++) {
        int more = snprintf(out + n, capacity - (size_t)n, "%s%s:%llu", n ? "," : "", vpl_neighbours[k].name,
                            (unsigned long long)vpl_neighbour_changes[k]);
        if (more < 0 || (size_t)(n + more) >= capacity) {
            return 0;
        }
        n += more;
    }
    return n;
}
/* Undeclared guard-page bytes that ever changed, as RVA ranges (at most 64). */
static int vpl_undeclared_text(char *out, size_t capacity) {
    int n = 0;
    unsigned ranges = 0;
    out[0] = 0;
    for (unsigned g = 0; g < VPL_GUARD_COUNT; g++) {
        for (unsigned i = 0; i < 4096u;) {
            if (!(vpl_guard_ever[g][i >> 3] >> (i & 7) & 1u)) {
                ++i;
                continue;
            }
            unsigned j = i;
            while (j < 4096u && (vpl_guard_ever[g][j >> 3] >> (j & 7) & 1u)) {
                ++j;
            }
            if (ranges++ >= 64) {
                return n;
            }
            int more = snprintf(out + n, capacity - (size_t)n, "%s%x+%u", n ? "," : "",
                                vpl_guard_pages[g] + i, j - i);
            if (more < 0 || (size_t)(n + more) >= capacity) {
                return n;
            }
            n += more;
            i = j;
        }
    }
    return n;
}
/* kind:class=count per kind, then the unknown/addon registrations kind:id:rva. */
static int vpl_census_text(char *out, size_t capacity) {
    static const char *const kinds[3] = {"action", "state", "range"};
    int n = snprintf(out, capacity, "census=%d nodes=%u", vpl_census_done, vpl_census_nodes);
    if (n < 0 || (size_t)n >= capacity) {
        return 0;
    }
    for (unsigned k = 0; k < 3; k++) {
        for (unsigned c = 0; c < VPL_H_KINDS; c++) {
            if (vpl_census[k][c]) {
                int more = snprintf(out + n, capacity - (size_t)n, " %s.%s=%u", kinds[k],
                                    vpl_handler_names[c], vpl_census[k][c]);
                if (more < 0 || (size_t)(n + more) >= capacity) {
                    return 0;
                }
                n += more;
            }
        }
    }
    for (unsigned i = 0; i < vpl_census_listed; i++) {
        int more = snprintf(out + n, capacity - (size_t)n, "%s%s:%s:0x%x:%x",
                            i ? "," : " list=", kinds[vpl_census_list[i].kind],
                            vpl_handler_names[vpl_census_list[i].cls], vpl_census_list[i].id,
                            vpl_census_list[i].rva);
        if (more < 0 || (size_t)(n + more) >= capacity) {
            return 0;
        }
        n += more;
    }
    if (vpl_census_dropped) {
        int more = snprintf(out + n, capacity - (size_t)n, " dropped=%u", vpl_census_dropped);
        if (more < 0 || (size_t)(n + more) >= capacity) {
            return 0;
        }
        n += more;
    }
    return n;
}
