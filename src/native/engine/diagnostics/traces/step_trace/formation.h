/* Step trace, part: the formation wingman's target. */

/* ---- The formation target (FR17) ---- */

/* A hooked call of GetTargetPositionForWingMan: the original exactly once, with the same arguments and
 * result. */
static uint64_t st_fm_call(unsigned site, unsigned which, void *native, void *formation, void *out,
                           uint64_t index, double time) {
    InterlockedIncrement64(&st_chain_hits[site]);
    const uint64_t tick = stats.issued;
    const unsigned char *f = formation, *agent = NULL, *leader = NULL;
    uint64_t begin = 0, end = 0, key = 0;
    int w = -1;
    if (stats.active && boot_phase == 3 && tick >= st_from && tick <= st_ticks && f &&
        read_local(f + ST_FM_MEMBERS, &begin, 8) && read_local(f + ST_FM_MEMBERS + 8, &end, 8) &&
        end > begin && end - begin <= 0x10000 && index < (end - begin) / 8 &&
        read_local((const void *)(uintptr_t)(begin + index * 8), &agent, 8)) {
        w = st_agent_watched(agent, &key);
    }
    if (w < 0) {
        return ((st_fm_fn)native)(formation, out, index, time);
    }
    uint32_t e[ST_FM_WORDS];
    memset(e, 0, sizeof(e));
    e[0] = ST_FM_TAG;
    e[1] = (uint32_t)tick;
    e[2] = which;
    e[3] = (uint32_t)index;
    e[4] = (uint32_t)((end - begin) / 8);
    memcpy(e + 5, &time, 8);
    e[8] = GetCurrentThreadId() == ui_thread ? 0 : 1;
    uint32_t bank = 0xffffffffu;
    if (!read_local(ST_BANK_READ, &bank, 4)) {
        bank = 0xffffffffu;
    }
    e[9] = bank;
    memcpy(e + 10, &key, 8);
    uint64_t leader_key = 0;
    const unsigned char *shape = NULL, *vtable = NULL;
    if (read_local((const void *)(uintptr_t)begin, &leader, 8) && leader) {
        st_agent_watched(leader, &leader_key);
    }
    memcpy(e + 12, &leader_key, 8);
    if (!read_local(f + ST_FM_SHAPE, &shape, 8) || !shape || !read_local(shape, &vtable, 8)) {
        vtable = NULL;
    }
    e[14] = vtable ? (uint32_t)(X4R((uintptr_t)vtable)) : 0xffffffffu;
    st_fm_bank(leader, bank, 0, e + 16, 0x40);
    if (!shape || !read_local(shape, e + 32, 0x80)) {
        memset(e + 32, 0xff, 0x80);
    }
    if (!out || !read_local(out, e + 80, 0x40)) {
        memset(e + 80, 0xff, 0x40);
    }
    st_fm_bank(agent, bank, 0, e + 96, 0x40);
    st_fm_bank(leader, bank, 0x40, e + 112, 0x3c);
    const uint64_t result = ((st_fm_fn)native)(formation, out, index, time);
    e[7] = (uint32_t)(result & 0xff);
    if (!out || !read_local(out, e + 64, 0x40)) {
        memset(e + 64, 0xff, 0x40);
    }
    st_slot_lock(w);
    const uint32_t n = st_fm[w].calls++;
    if (n < ST_FM_ENTRIES) {
        e[15] = n;
        memcpy(st_fm[w].words + n * ST_FM_WORDS, e, sizeof(e));
        InterlockedIncrement64(&st_fm_kept);
    }
    st_slot_unlock(w);
    return result;
}
