/* Speech local, part: one comm line at a time per player. The cut of another line and the request's
 * first walk. */

/* ---- One comm line at a time, per player: the cut ---- */

/* A request to speak to the player first ends one other line in progress. X4 takes the first one in a tree
 * ordered by heap addresses, each client's own; here the requesting player's line with the lowest portable
 * key is ended, the same on every client. Another player's line goes on. */
/* call 0x562ba0: mov edx,0x7fffffff / mov rcx,r9 (the line the walk met) before it */
static spl_cut_fn spl_cut_original; /* tests: in place of X4's cut */
static unsigned char *spl_cut_begin,
        *spl_cut_end; /* tests: the set's first node and its header (NULL: X4's) */
static unsigned char spl_cut_patched[5];
static int spl_cut_installed;
static volatile LONG64 spl_cut_calls, spl_cut_ended, spl_cut_none, spl_cut_plain;
static int spl_cut_pins(const unsigned char *base) {
    unsigned char next[SPL_CUT_NEXT_SIZE];
    memcpy(next, X4B(base, SPL_CUT_NEXT), sizeof(next));
    const int32_t rel = X4D(SPL_CUT, SPL_CUT_SITE + 5u);
    next[SPL_CUT_SITE - SPL_CUT_NEXT] = 0xe8;
    memcpy(next + (SPL_CUT_SITE - SPL_CUT_NEXT) + 1, &rel, 4); /* X4's call, also while ours */
    return hash_ok(X4B(base, SPL_CUT), SPL_CUT_SIZE, SPL_CUT_SHA) &&
           hash_ok(X4B(base, SPL_CUT_WALK), SPL_CUT_WALK_SIZE, SPL_CUT_WALK_SHA) &&
           hash_ok(next, sizeof(next), SPL_CUT_NEXT_SHA);
}
/* X4's acceptance in its walk. */
static int spl_cut_accepts(const unsigned char *sd, const void *self) {
    if (!sd || sd == self || sd[0x5e] || !*(const uint32_t *)(sd + 0x10)) {
        return 0;
    }
    const uintptr_t begin = *(const uintptr_t *)(sd + 0x38), end = *(const uintptr_t *)(sd + 0x40);
    return end >= begin && *(const uint32_t *)(sd + 0x50) < (uint64_t)((end - begin) / 0x30u);
}
/* The tree's in-order step (X4's own: right then leftmost, else up while coming from the right). */
static unsigned char *spl_set_next(unsigned char *node) {
    unsigned char *next = *(unsigned char **)(node + 0x10);
    if (next) {
        while (*(unsigned char **)(next + 8)) {
            next = *(unsigned char **)(next + 8);
        }
        return next;
    }
    unsigned char *child = node;
    next = *(unsigned char **)node;
    for (unsigned up = 0; next && *(unsigned char **)(next + 8) != child && up < 64u; up++) {
        child = next;
        next = *(unsigned char **)next;
    }
    return next;
}
static uint64_t spl_data_speaker(const void *data) {
    uint64_t id = 0;
    if (!data || !read_local((const unsigned char *)data + 8, &id, 8)) {
        id = 0;
    }
    return id;
}
static void spl_cut_row(void *self, const void *first, const void *chosen, unsigned all, unsigned same) {
    const unsigned at = spl_row(2, self, NULL, spl_request_owner, -1) % SPL_ROWS;
    spl_rows[at].first = spl_data_speaker(first);
    spl_rows[at].chosen = spl_data_speaker(chosen);
    spl_rows[at].all = all;
    spl_rows[at].same = same;
}
static unsigned char spl_cut(void *first, int priority) {
    const spl_cut_fn cut = spl_cut_original ? spl_cut_original : (spl_cut_fn)(void *)(X4P(SPL_CUT));
    if (!spl_armed || !stats.active || GetCurrentThreadId() != ui_thread || !spl_request_data) {
        InterlockedIncrement64(&spl_cut_plain);
        return cut(first, priority);
    }
    InterlockedIncrement64(&spl_cut_calls);
    unsigned char *node = spl_cut_begin ? spl_cut_begin : *(unsigned char **)(X4P(SPL_PICK_BEGIN)),
                  *const end = spl_cut_end ? spl_cut_end : X4P(SPL_PICK_END);
    unsigned char *best = NULL;
    unsigned best_class = 0, all = 0, same = 0;
    uint64_t best_key = 0;
    for (unsigned guard = 0; node && node != end && guard < 4096u; guard++, node = spl_set_next(node)) {
        unsigned char *const sd = *(unsigned char **)(node + 0x20);
        if (!spl_cut_accepts(sd, spl_request_data)) {
            continue;
        }
        ++all;
        const unsigned owner = spl_speaker_owner(sd);
        if ((owner ? owner : 1u) != spl_request_owner) {
            continue;
        }
        ++same;
        const uint64_t runtime = *(const uint64_t *)(sd + 8);
        unsigned klass = WORLD_KEY_NONE;
        uint64_t key = runtime ? world_identity_key(runtime, &klass) : 0;
        if (!key) {
            key = runtime;
            klass = WORLD_KEY_NONE;
        }
        if (!best || klass < best_class || (klass == best_class && key < best_key)) {
            best = sd;
            best_class = klass;
            best_key = key;
        }
    }
    spl_cut_row(spl_request_data, first, best, all, same);
    if (!best) {
        InterlockedIncrement64(&spl_cut_none);
        return 1;
    } /* nothing of this player's: another player's line goes on */
    InterlockedIncrement64(&spl_cut_ended);
    return cut(best, priority);
}

/* ---- The request's first walk, per player too ---- */

/* X4 refuses a new line while any line in progress has a higher priority, whoever's it is. Here another
 * player's line never holds a request back; the requesting player's lines meet X4's own compare. */
static unsigned char spl_first_patched[5];
static int spl_first_installed;
static volatile LONG64 spl_first_same_n, spl_first_other, spl_first_plain;
static int spl_first_pins(const unsigned char *base) {
    return hash_ok(X4B(base, SPL_FIRST_WALK), SPL_FIRST_WALK_SIZE, SPL_FIRST_WALK_SHA);
}
/* 1: X4's compare decides (the requesting player's line, or no request of ours); 0: another player's line
 * goes on. */
static unsigned char spl_first_same(const unsigned char *sd) {
    if (!spl_armed || !stats.active || GetCurrentThreadId() != ui_thread || !spl_request_data) {
        InterlockedIncrement64(&spl_first_plain);
        return 1;
    }
    const unsigned owner = spl_speaker_owner((void *)sd);
    if ((owner ? owner : 1u) == spl_request_owner) {
        InterlockedIncrement64(&spl_first_same_n);
        return 1;
    }
    InterlockedIncrement64(&spl_first_other);
    return 0;
}
