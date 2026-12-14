/* Step trace, part: the step hook, watch, arm, restore. */

/* ---- The step hook, watch, arm, restore ---- */

/* The Linear model's step: a watched ship's record around X4's original. */
static void st_step(void *model, const void *vector, float dt, double time) {
    const st_step_fn native = (st_step_fn)st_native;
    InterlockedIncrement64(&st_calls);
    const uint64_t tick = stats.issued;
    const unsigned char *agent;
    uint64_t key;
    int watched;
    if (!stats.active || boot_phase != 3 || tick < st_from || tick > st_ticks ||
        (watched = st_watched((const unsigned char *)model, &agent, &key)) < 0) {
        native(model, vector, dt, time);
        return;
    }
    InterlockedIncrement64(&st_watched_calls);
    LONG64 index = InterlockedIncrement64(&st_records) - 1;
    if (index >= (LONG64)ST_RECORDS) {
        InterlockedIncrement64(&st_dropped);
        native(model, vector, dt, time);
        return;
    }
    st_record_t *r = &st_ring[index];
    r->tick = tick;
    r->key = key;
    r->thread = GetCurrentThreadId() == ui_thread ? 0 : 1;
    r->dt = dt;
    r->time = time;
    r->has_agent = agent != NULL;
    if (st_ordinal_tick[watched] != tick) {
        st_ordinal_tick[watched] = tick;
        st_ordinals[watched] = 0;
    }
    r->ordinal = (uint32_t)st_ordinals[watched]++; /* one ship's steps run on one thread at a time */
    if (!vector || !read_local(vector, r->vector, 16)) {
        memset(r->vector, 0xff, 16);
    }
    if (!read_local(model, r->model_pre, ST_MODEL_BYTES)) {
        memset(r->model_pre, 0xff, ST_MODEL_BYTES);
    }
    if (!agent || !read_local(agent, r->agent_pre, ST_AGENT_BYTES)) {
        memset(r->agent_pre, 0xff, ST_AGENT_BYTES);
    }
    if (!agent || !read_local(agent + ST_AGENT_POSE, r->pose_pre, ST_POSE_BYTES)) {
        memset(r->pose_pre, 0xff, ST_POSE_BYTES);
    }
    st_banks(r->banks_pre);
    int live = -1;
    st_record_t *prior = NULL;
    if (st_chain_installed) {
        memset(r->chain, 0, sizeof(r->chain));
        r->chain[0] = ST_CHAIN_TAG;
        live = st_live_begin(r, &prior);
    }
    native(model, vector, dt, time);
    st_live_end(live, prior);
    if (st_chain_installed) {
        st_spline_read((const unsigned char *)model, r->spline);
        st_fm_take(watched, r);
    }
    if (!read_local(model, r->model_post, ST_MODEL_BYTES)) {
        memset(r->model_post, 0xff, ST_MODEL_BYTES);
    }
    if (!agent || !read_local(agent, r->agent_post, ST_AGENT_BYTES)) {
        memset(r->agent_post, 0xff, ST_AGENT_BYTES);
    }
    if (!agent || !read_local(agent + ST_AGENT_POSE, r->pose_post, ST_POSE_BYTES)) {
        memset(r->pose_post, 0xff, ST_POSE_BYTES);
    }
    st_banks(r->banks_post);
    InterlockedExchange64(&r->ready, index + 1);
}
/* A saved ID to watch; before arming. A loading-UI reload reruns the configuration: once armed, an ID already
 * watched is accepted and a new one refused. */
static int st_watch(uint64_t id) {
    if (!id) {
        return 0;
    }
    for (unsigned i = 0; i < st_id_count; i++) {
        if (st_ids[i] == id) {
            return 1;
        }
    }
    if (st_installed || st_id_count >= ST_IDS) {
        return 0;
    }
    st_ids[st_id_count++] = id;
    return 1;
}
/* A saved ID in the list (the warp watch of determinism/random/warp_rng.h reads it too). */
static int st_key_watched(uint64_t key) {
    for (unsigned i = 0; key && i < st_id_count; i++) {
        if (st_ids[i] == key) {
            return 1;
        }
    }
    return 0;
}
static int st_watching(void) {
    return st_id_count != 0;
}
/* Before the first admitted frame, on the UI thread; a rerun with the same ticks is accepted. */
static int st_arm(uint64_t ticks) {
    if (st_installed) {
        return stats.active && ticks == st_ticks;
    }
    if (!ticks || ticks > ST_TICKS_MAX || !st_id_count || !stats.active || (boot_mode && boot_phase) ||
        stats.issued || GetCurrentThreadId() != ui_thread || !world_identity_installed) {
        st_stage = "refused";
        return 0;
    }
    void *entry = *(void *volatile *)(X4P(ST_SLOT));
    if (entry != (void *)(X4P(ST_STEP))) {
        st_stage = "entry";
        return 0;
    }
    if (!st_ring && !(st_ring = calloc(ST_RECORDS, sizeof(st_record_t)))) {
        st_stage = "memory";
        return 0;
    }
    st_native = entry;
    st_ticks = ticks;
    st_from = ticks > ST_TICKS_DIRECT ? ticks - ST_WINDOW_TICKS + 1 : 1;
    st_records = st_calls = st_watched_calls = st_dropped = 0;
    memset(st_ordinal_tick, 0, sizeof(st_ordinal_tick));
    memset((void *)st_fm, 0, sizeof(st_fm));
    st_fm_kept = st_pt_kept = st_pt_conversions = st_pt_no_slot = st_sg_calls = st_sg_kept = 0;
    st_pt_levels_probed = st_ps_kept = st_hw_calls = st_hw_kept = st_hw_banking = st_pc_kept = st_oc_kept = 0;
    st_sp_kept = st_sp_caps = st_sp_solver = st_sp_gated = st_sp_sequence = 0;
    st_sp_gate_clear();
    /* FR8's sites first: the entry leads into them only once they are all in place. */
    if (st_chain_wanted && !st_chain_installed && !st_chain_arm()) {
        st_stage = "chain";
        return 0;
    }
    /* FR19: SetTarget's slot with the chain, after its sites. */
    if (st_chain_installed && !st_sg_installed && !st_sg_arm()) {
        st_chain_restore();
        st_stage = "settarget";
        return 0;
    }
    /* FR21: the Highway's point map with the chain, after SetTarget's slot. */
    if (st_chain_installed && !st_hw_installed && !st_hw_arm()) {
        st_sg_restore();
        st_chain_restore();
        st_stage = "highway";
        return 0;
    }
    if (!st_slot_swap(entry, (void *)st_step)) {
        st_hw_restore();
        st_sg_restore();
        if (st_chain_installed) {
            st_chain_restore();
        }
        st_stage = "cas";
        return 0;
    }
    st_chunks = st_chain_installed ? ST_CHUNKS + 1 + ST_SPLINE_CHUNKS + ST_FM_CHUNKS + ST_PT_CHUNKS +
                                             ST_SG_CHUNKS + ST_PS_CHUNKS + ST_HW_CHUNKS + ST_SP_CHUNKS
                                   : ST_CHUNKS;
    st_installed = 1;
    st_restored = 0;
    st_stage = "armed";
    return 1;
}
static void st_restore(void) {
    if (st_installed && st_slot_swap((void *)st_step, st_native)) {
        st_installed = 0;
        st_restored = 1;
    }
    st_hw_restore();
    st_sg_restore();
    if (st_chain_installed) {
        st_chain_restore();
    }
}
