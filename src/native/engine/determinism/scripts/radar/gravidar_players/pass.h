/* Gravidar players, part: the pass's list, the sectors of players 2..N as indices into X4's sector list. */

static void *gplay_sector(unsigned point) {
    if (gplay_sector_test) {
        return gplay_sector_test(point);
    }
    uint64_t id = 0;
    void *object = x4_component_pointer(view_points[point]);
    return object && x4_component_read_runtime_id_at(object, &id, 8) && id && id == view_ids[point]
                   ? rc_ancestor(object, X4_COMPONENT_CLASS_SECTOR)
                   : NULL;
}
/* The list indices of the sectors of players 2..N into out (slot order, each once, player 1's own left out).
 * counts: 1 for the pass itself (the counters and the hash of their keys). */
static unsigned gplay_indices(unsigned char *worker, uint64_t out[GPLAY_MAX], uint64_t *own_index,
                              int counts) {
    unsigned char **begin, **end;
    uint64_t own;
    unsigned n = 0;
    uint64_t hash = 0xcbf29ce484222325ULL;
    memcpy(&begin, worker + GPLAY_W_LIST, 8);
    memcpy(&end, worker + GPLAY_W_LIST + 8, 8);
    memcpy(&own, worker + GPLAY_W_ENTRY, 8);
    const uint64_t records = begin && end > begin ? (uint64_t)(end - begin) / 4u : 0;
    const unsigned points = gplay_sector_test ? gplay_points_test : view_latched ? view_count : 0;
    for (unsigned p = 0; p < points && p < VIEW_MAX && n < GPLAY_MAX; p++) {
        void *sector = gplay_sector(p);
        uint64_t at = 0;
        int listed = 0;
        while (sector && at < records && begin[at * 4u] != sector) {
            ++at;
        }
        if (!sector || at >= records) {
            gplay_nowhere += counts != 0;
            continue;
        }
        for (unsigned k = 0; k < n; k++) {
            if (out[k] == at) {
                listed = 1;
            }
        }
        if (at == own || listed) {
            gplay_shared += counts != 0;
            continue;
        }
        out[n++] = at;
        if (counts && !gplay_sector_test) {
            uint64_t id = 0;
            read_local((unsigned char *)sector + 8, &id, 8);
            hash = (hash ^ world_identity_portable(id)) * 0x100000001b3ULL;
        }
    }
    if (counts) {
        gplay_list = hash;
    }
    *own_index = own;
    return n;
}
static void gplay_kick(void *worker_pointer) {
    if (!gplay_installed) {
        return;
    }
    uint64_t own;
    gplay_state.count = 0;
    unsigned n = gplay_indices(worker_pointer, gplay_state.index, &own, 1);
    /* native_gate_gravidar_players_test = N (a measurement; every client alike): on for N ticks, off for N.
     */
    if (gplay_every && (stats.issued / gplay_every) & 1u) {
        n = 0;
    }
    gplay_state.own = own;
    gplay_state.pos = 0;
    MemoryBarrier();
    gplay_state.count = n;
    ++gplay_passes;
    gplay_extra += n;
    gplay_last = n;
}

/* ---- After the radar join ---- */

/* Its wait, by whether the pass had extra sectors. */
static void gplay_done(void) {
    const unsigned on = gplay_state.count != 0;
    gplay_wait_us[on] += gravidar_overlap_wait_us;
    ++gplay_wait_n[on];
    gplay_state.count = 0;
}
