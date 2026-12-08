/* Virtual players, part: slot k's scope: its SIM regions swapped in, the canonical bytes given back at the
 * end (tests only). */

/* While slot k's scope is open the live SIM regions hold slot k's state and its store the canonical (slot 1)
 * state. Only the MoveWorker opens one, never nested, never inside d95180 (reentry flag 0); leaving gives back
 * exactly the canonical bytes it took. Reached from tests only, hence the unused attributes. */
typedef struct {
    unsigned char data[VPL_BLOCK_MAX];
    unsigned length;
    int valid;
} vpl_store;
static vpl_store vpl_stores[VPL_SLOTS_MAX + 1];
static unsigned vpl_scope_slot; /* 0: none open */
static DWORD vpl_scope_thread;
static uint64_t vpl_scope_hash;
static unsigned char *vpl_scope_player;
static uint64_t vpl_scope_opened, vpl_scope_refused;
static DWORD vpl_thread_now(void) {
    return GetCurrentThreadId();
}
static DWORD (*vpl_thread_fn)(void) = vpl_thread_now;
static int vpl_reentry_clear(unsigned char *base) {
    unsigned char r = 1;
    return sample_read(X4B(base, VPL_REENTRY), &r, 1) && r == 0;
}
/* A slot's store starts as a copy of the live SIM block (the stock reset path of
 * a newly bound controller then rewrites it inside its own scope). */
__attribute__((unused)) static int vpl_store_init(unsigned slot, unsigned char *base, unsigned char *player) {
    if (slot < 2 || slot > VPL_SLOTS_MAX || vpl_scope_slot) {
        return 0;
    }
    int n = vpl_gather(base, player, 1u << VPL_SIM, vpl_stores[slot].data, sizeof(vpl_stores[slot].data));
    if (n < 0) {
        return 0;
    }
    vpl_stores[slot].length = (unsigned)n;
    vpl_stores[slot].valid = 1;
    return 1;
}
static uint64_t vpl_sim_hash(unsigned char *base, unsigned char *player, int *ok) {
    unsigned char block[VPL_BLOCK_MAX];
    int n = vpl_gather(base, player, 1u << VPL_SIM, block, sizeof(block));
    *ok = n >= 0;
    return n >= 0 ? vpl_fnv(block, (size_t)n, 0xcbf29ce484222325ULL) : 0;
}
__attribute__((unused)) static int vpl_enter(unsigned slot, unsigned char *base, unsigned char *player,
                                             DWORD worker) {
    int ok = 0;
    if (vpl_scope_slot || slot < 2 || slot > VPL_SLOTS_MAX || !vpl_stores[slot].valid || !player ||
        vpl_thread_fn() != worker || !vpl_reentry_clear(base)) {
        ++vpl_scope_refused;
        return 0;
    }
    uint64_t hash = vpl_sim_hash(base, player, &ok);
    if (!ok ||
        vpl_exchange(base, player, 1u << VPL_SIM, vpl_stores[slot].data, vpl_stores[slot].length) < 0) {
        ++vpl_scope_refused;
        return 0;
    }
    vpl_scope_slot = slot;
    vpl_scope_thread = worker;
    vpl_scope_hash = hash;
    vpl_scope_player = player;
    ++vpl_scope_opened;
    return 1;
}
__attribute__((unused)) static int vpl_leave(unsigned char *base) {
    int ok = 0;
    unsigned slot = vpl_scope_slot;
    if (!slot || vpl_thread_fn() != vpl_scope_thread || !vpl_reentry_clear(base)) {
        ++vpl_scope_refused;
        return 0;
    }
    if (vpl_exchange(base, vpl_scope_player, 1u << VPL_SIM, vpl_stores[slot].data, vpl_stores[slot].length) <
        0) {
        ++vpl_scope_refused;
        return 0;
    }
    vpl_scope_slot = 0;
    uint64_t hash = vpl_sim_hash(base, vpl_scope_player, &ok);
    vpl_scope_player = NULL;
    if (!ok || hash != vpl_scope_hash) {
        ++vpl_scope_refused;
        return 0;
    } /* canonical bytes changed while stored: fail */
    return 1;
}
