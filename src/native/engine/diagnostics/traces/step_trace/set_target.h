/* Step trace, part: the Linear model's SetTarget. */

/* ---- The Linear model's SetTarget (FR19) ---- */

/* FR19: the Linear model's SetTarget slot (platform: ST_SG_SLOT holding image+ST_SG_FN, st_sg_swap). */
static void *st_sg_native;
static unsigned st_sg_installed;
static int st_sg_swap(void *expected, void *value);
static int st_watched(const unsigned char *model, const unsigned char **agent_out, uint64_t *key_out);
static void st_settarget(void *model, const void *mat, void *a3, void *a4) {
    const uintptr_t caller = (uintptr_t)__builtin_return_address(0);
    InterlockedIncrement64(&st_sg_calls);
    const st_sg_fn native = (st_sg_fn)st_sg_native;
    const uint64_t tick = stats.issued;
    const unsigned char *agent = NULL, *point = NULL;
    uint64_t key = 0;
    int w = -1;
    if (!stats.active || boot_phase != 3 || tick < st_from || tick > st_ticks ||
        (w = st_watched((const unsigned char *)model, &agent, &key)) < 0) {
        native(model, mat, a3, a4);
        return;
    }
    uint32_t e[ST_SG_WORDS];
    memset(e, 0, sizeof(e));
    e[0] = ST_SG_TAG;
    e[1] = (uint32_t)tick;
    e[2] = caller >= (uintptr_t)image && X4R(caller) < 0x10000000u ? (uint32_t)(X4R(caller)) : 0xffffffffu;
    e[3] = GetCurrentThreadId() == ui_thread ? 0 : 1;
    uint32_t bank = 0xffffffffu;
    if (!read_local(ST_BANK_READ, &bank, 4)) {
        bank = 0xffffffffu;
    }
    e[4] = bank;
    memcpy(e + 6, &key, 8);
    uint64_t k = (uint64_t)(uintptr_t)a3;
    memcpy(e + 8, &k, 8);
    k = st_object_key((const unsigned char *)a3);
    memcpy(e + 10, &k, 8);
    k = (uint64_t)(uintptr_t)a4;
    memcpy(e + 12, &k, 8);
    if (!mat || !read_local(mat, e + 16, 0x40)) {
        memset(e + 16, 0xff, 0x40);
    }
    if (!read_local((const unsigned char *)model + ST_MODEL_TARGET, e + 32, 0x50)) {
        memset(e + 32, 0xff, 0x50);
    }
    if (!agent || !read_local(agent + ST_AGENT_POINT, &point, 8) || !point ||
        !read_local(point, e + 52, 0x80)) {
        memset(e + 52, 0xff, 0x80);
    }
    st_fm_bank(agent, bank, 0, e + 84, 0x40);
    native(model, mat, a3, a4);
    if (!read_local((const unsigned char *)model + ST_MODEL_TARGET, e + 100, 0x40)) {
        memset(e + 100, 0xff, 0x40);
    }
    st_slot_lock(w);
    if (st_fm[w].sg_tick != e[1]) {
        st_fm[w].sg_tick = e[1];
        st_fm[w].sg_in_tick = 0;
    }
    e[5] = st_fm[w].sg_in_tick++;
    const uint32_t n = st_fm[w].sg_calls++;
    if (n < ST_SG_ENTRIES) {
        e[14] = n;
        memcpy(st_fm[w].settarget + n * ST_SG_WORDS, e, sizeof(e));
        InterlockedIncrement64(&st_sg_kept);
    }
    st_slot_unlock(w);
}
/* With the chain, after its sites and before the step's entry: the slot must hold SetTarget (and on Windows
 * its bytes their pin). */
static int st_sg_arm(void) {
    void *now = *(void *volatile *)(X4P(ST_SG_SLOT));
    if (now != (void *)(X4P(ST_SG_FN))) {
        return 0;
    }
#ifdef ST_SG_SHA
    if (!hash_ok(X4P(ST_SG_FN), ST_SG_SIZE, ST_SG_SHA)) {
        return 0;
    }
#endif
    if (!st_sg_swap(now, (void *)st_settarget)) {
        return 0;
    }
    st_sg_native = now;
    st_sg_installed = 1;
    return 1;
}
static void st_sg_restore(void) {
    if (st_sg_installed && st_sg_swap((void *)st_settarget, st_sg_native)) {
        st_sg_installed = 0;
    }
}
