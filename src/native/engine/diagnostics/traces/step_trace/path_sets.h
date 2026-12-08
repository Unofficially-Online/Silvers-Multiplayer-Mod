/* Step trace, part: path building and pending point creation. */

/* ---- Path sets and pending point creations (FR20, FR21, FR24) ---- */

/* FR20: an agent's first path point (0x80 bytes, 0xff when none) and its address (Windows' path set hook
 * only). */
__attribute__((unused)) static const unsigned char *st_ps_point(const unsigned char *agent, uint32_t *out) {
    const unsigned char *point = NULL;
    if (!agent || !read_local(agent + ST_AGENT_POINT, &point, 8) || !point || !read_local(point, out, 0x80)) {
        memset(out, 0xff, 0x80);
        return NULL;
    }
    return point;
}
/* FR20: a finished path-set entry into the ship's slot. */
__attribute__((unused)) static void st_ps_publish(int w, uint32_t *e) {
    st_slot_lock(w);
    if (st_fm[w].ps_tick != e[1]) {
        st_fm[w].ps_tick = e[1];
        st_fm[w].ps_in_tick = 0;
    }
    e[233] = st_fm[w].ps_in_tick++;
    const uint32_t n = st_fm[w].ps_calls++;
    if (n < ST_PS_ENTRIES) {
        e[6] = n;
        memcpy(st_fm[w].pathset + n * ST_PS_WORDS, e, ST_PS_WORDS * 4u);
        InterlockedIncrement64(&st_ps_kept);
    }
    st_slot_unlock(w);
}
/* FR24: the watched index of a ship given by its runtime id in the window (its key in *key), or -1. */
static int st_oc_watched(uint64_t ship, uint64_t *key) {
    const uint64_t tick = stats.issued;
    unsigned klass = WORLD_KEY_NONE;
    *key = 0;
    if (!stats.active || boot_phase != 3 || tick < st_from || tick > st_ticks || !ship) {
        return -1;
    }
    const uint64_t saved = world_identity_key(ship, &klass);
    if (!saved || klass != WORLD_KEY_SAVED) {
        return -1;
    }
    for (unsigned i = 0; i < st_id_count; i++) {
        if (st_ids[i] == saved) {
            *key = saved;
            return (int)i;
        }
    }
    return -1;
}
/* FR24: a creation's entry (see ST_OC_TAG): stack = the 33 words [7..39] (frames, then return addresses), or
 * NULL (then [7] 1, [8] caller). */
static void st_oc_note(int w, uint64_t key, unsigned site, const unsigned char *point, uint64_t issuer,
                       const unsigned char *offset, const unsigned char *leader, const uint32_t *stack,
                       uint32_t caller) {
    uint32_t e[ST_PS_WORDS];
    memset(e, 0, sizeof(e));
    e[0] = ST_OC_TAG;
    e[1] = (uint32_t)stats.issued;
    e[2] = GetCurrentThreadId() == ui_thread ? 0 : 1;
    e[3] = site;
    memcpy(e + 4, &key, 8);
    if (stack) {
        memcpy(e + 7, stack, 33u * 4u);
    } else {
        e[7] = 1;
        e[8] = caller;
        for (unsigned i = 9; i < 40; i++) {
            e[i] = 0xffffffffu;
        }
    }
    uint64_t runtime = 0, k = 0;
    if (point && read_local(point + ST_PT_REF, &runtime, 8)) {
        k = st_runtime_key(runtime);
    }
    memcpy(e + 40, &k, 8);
    k = st_runtime_key(issuer);
    memcpy(e + 42, &k, 8);
    e[44] = ST_OC_LAYOUT;
    if (!point || !read_local(point + 0x20, e + 48, 0x40)) {
        memset(e + 48, 0xff, 0x40);
    }
    if (!point || !read_local(point, e + 64, 0x90)) {
        memset(e + 64, 0xff, 0x90);
    }
    if (!offset || !read_local(offset, e + 100, 0x40)) {
        memset(e + 100, 0xff, 0x40);
    }
    if (!leader || !read_local(leader + 0x20, e + 116, 0x40)) {
        memset(e + 116, 0xff, 0x40);
    }
    runtime = 0;
    k = 0;
    if (leader && read_local(leader + ST_PT_REF, &runtime, 8)) {
        k = st_runtime_key(runtime);
    }
    memcpy(e + 132, &k, 8);
    st_ps_publish(w, e);
    InterlockedIncrement64(&st_oc_kept);
}
