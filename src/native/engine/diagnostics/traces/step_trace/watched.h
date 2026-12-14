/* Step trace, part: which ship a model or Agent belongs to; per-ship slots and their lock. */

/* ---- Which ship is watched; the per-ship slots ---- */

/* The agent's ship's saved ID in *key (0 if none) and its watched index, or -1. */
static int st_agent_watched(const unsigned char *agent, uint64_t *key) {
    const unsigned char *ship = NULL;
    uint64_t runtime = 0;
    unsigned klass = WORLD_KEY_NONE;
    *key = 0;
    if (!agent || !read_local(agent + ST_AGENT_OWNER, &ship, 8) || !ship ||
        !read_local(ship + 8, &runtime, 8) || !runtime) {
        return -1;
    }
    const uint64_t saved = world_identity_key(runtime, &klass);
    if (!saved || klass != WORLD_KEY_SAVED) {
        return -1;
    }
    *key = saved;
    for (unsigned i = 0; i < st_id_count; i++) {
        if (st_ids[i] == saved) {
            return (int)i;
        }
    }
    return -1;
}
/* The watched index of the model's ship, or -1. */
static int st_watched(const unsigned char *model, const unsigned char **agent_out, uint64_t *key_out) {
    const unsigned char *agent = NULL;
    uint64_t key = 0;
    int i;
    *agent_out = NULL;
    *key_out = 0;
    if (!model || !read_local(model + ST_MODEL_AGENT, &agent, 8) || !agent ||
        (i = st_agent_watched(agent, &key)) < 0) {
        return -1;
    }
    *agent_out = agent;
    *key_out = key;
    return i;
}
/* Each watched ship's kept calls since its previous step record. The calls run on worker threads and may
 * overlap the ship's own step, so an entry is built on the caller's stack and published complete under the
 * slot's lock; the step record's take holds the same lock. */
static struct {
    volatile LONG64 lock;
    uint32_t calls, pt_calls, pt_tick, pt_in_tick, sg_calls, sg_tick, sg_in_tick, ps_calls, ps_tick,
            ps_in_tick, hw_calls;
    uint32_t hwcap[ST_HW_WORDS];
    uint32_t words[ST_FM_ENTRIES * ST_FM_WORDS];
    uint32_t path[ST_PT_ENTRIES * ST_PT_WORDS];
    uint32_t settarget[ST_SG_ENTRIES * ST_SG_WORDS];
    uint32_t pathset[ST_PS_ENTRIES * ST_PS_WORDS];
    uint32_t sp_calls, spcap[ST_SP_CAPS * ST_SP_WORDS]; /* FR25 */
} st_fm[ST_IDS];
/* The kept and seen counts of every part (interlocked). */
static volatile LONG64 st_fm_kept, st_pt_kept, st_pt_conversions, st_pt_no_slot, st_sg_calls, st_sg_kept,
        st_pt_levels_probed, st_ps_kept;
static volatile LONG64 st_hw_calls, st_hw_kept, st_hw_banking, st_pc_kept; /* FR21 */
static volatile LONG64 st_oc_kept; /* FR24 */
static volatile LONG64 st_sp_kept, st_sp_caps, st_sp_solver, st_sp_gated, st_sp_sequence; /* FR25 */
static void st_slot_lock(int w) {
    while (InterlockedCompareExchange64(&st_fm[w].lock, 1, 0) != 0) {
    }
}
static void st_slot_unlock(int w) {
    InterlockedExchange64(&st_fm[w].lock, 0);
}
/* The read bank +offset of an agent, n bytes (0xff when unreadable). */
static void st_fm_bank(const unsigned char *agent, uint32_t bank, unsigned offset, void *out, size_t n) {
    if (!agent || bank > 1 || !read_local(agent + ST_AGENT_POSE + bank * ST_BANK_STRIDE + offset, out, n)) {
        memset(out, 0xff, n);
    }
}
