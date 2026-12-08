/* Runtime IDs, part: removal rows (diagnostic). */

/* ---- Removal rows (diagnostic) ---- */

/* Saved objects' removals (native_gate_runtime_ids_removes, diagnostic; both gates, the same text): one
 * RUNTIME_IDS_REMOVE row per Remove of an object with a saved ID after the seal: index, tick, saved, seq (its
 * place among the tick's removals), thread, frames (X4 return addresses, innermost first). Read on the UI
 * thread from a ring; writers take one slot each. */
#define RID_REMOVE_RING 1024u
typedef struct {
    uint64_t tick, saved;
    uint32_t seq, count;
    uint32_t frames[RID_FRAMES];
    unsigned char thread;
} rid_remove_row_t;
static rid_remove_row_t rid_remove_ring[RID_REMOVE_RING];
static volatile LONG64 rid_remove_rows;
static volatile LONG rid_removes_on;
static volatile LONG64 rid_remove_seq;
static uint64_t rid_remove_tick;
static uint64_t world_identity_lookup(uint64_t runtime);
static unsigned rid_frames_of(void *caller, uint32_t *frames);
static void rid_remove_note(uint64_t id, void *caller) {
    const uint32_t seq = (uint32_t)InterlockedIncrement64(&rid_remove_seq);
    const uint64_t saved = world_identity_lookup(id);
    if (!saved) {
        return;
    }
    uint32_t frames[RID_STACK];
    const unsigned count = rid_frames_of(caller, frames);
    const DWORD thread = GetCurrentThreadId();
    const LONG64 index = InterlockedIncrement64(&rid_remove_rows) - 1;
    rid_remove_row_t *r = &rid_remove_ring[(uint64_t)index % RID_REMOVE_RING];
    r->tick = rid_remove_tick;
    r->saved = saved;
    r->seq = seq;
    r->count = count;
    r->thread = (unsigned char)(thread == ui_thread ? 0u : thread == main_thread ? 1u : 2u);
    memset(r->frames, 0, sizeof(r->frames));
    memcpy(r->frames, frames, (count < RID_FRAMES ? count : RID_FRAMES) * sizeof(*frames));
}
/* The gate boundary: the tick that the next removals belong to, their sequence from 0. */
__attribute__((unused)) static void rid_remove_frame(uint64_t tick) {
    rid_remove_tick = tick;
    InterlockedExchange64(&rid_remove_seq, 0);
}
__attribute__((unused)) static int rid_removes_arm(void) {
    if (!rid_mode || !rid_installed) {
        return 0;
    }
    InterlockedExchange(&rid_removes_on, 1);
    return 1;
}
__attribute__((unused)) static int rid_remove_row(uint64_t index, char *out, size_t capacity) {
    const LONG64 count = InterlockedCompareExchange64(&rid_remove_rows, 0, 0);
    status_row row = status_begin(out, capacity);
    if ((LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)RID_REMOVE_RING && index < (uint64_t)(count - (LONG64)RID_REMOVE_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const rid_remove_row_t *r = &rid_remove_ring[index % RID_REMOVE_RING];
    static const char *const threads[3] = {"ui", "main", "other"};
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_hex64(&row, "saved", r->saved);
    status_uint(&row, "seq", r->seq);
    status_text(&row, "thread", threads[r->thread < 3 ? r->thread : 2]);
    status_key(&row, "frames");
    for (unsigned i = 0; status_fits(&row) && i < RID_FRAMES; i++) {
        status_append_text(&row, i ? "," : "");
        status_append_hex(&row, r->frames[i]);
    }
    return status_end(&row);
}
