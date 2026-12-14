/* FP attack capture: records the out-of-sight attack computation call by call, to find where floats part.
 * Each captured call keeps its inputs, outputs and the thread's random and time words as bits, for a census.
 * Use it when one ship's shield or hull differs by an ulp between two PCs after combat nobody saw.
 * Turn on: native_gate_fp_attack_capture = {first tick, last tick}; off by default (D.DIAGNOSTIC).
 * Limits: arms after native_gate_fp_redirect, with world identities; 16,384 records, 32 watched IDs at most.
 * History: docs/native/history/fp_attack.md */

/* How it works.
 * Each hooked call site of the chain (get_attackstrength, its weapon loop, damage, add, draw, distance,
 * apply) leads to a stub on the fp redirect page and on to a C hook. The hook calls the original once and
 * records around it. A get_attackstrength call is captured in the tick window when its attacker or target is
 * watched (every call without a watch list); the other kinds only inside a captured call on the same thread.
 * The arguments are normalized so both platforms print the same positions (per kind: the history).
 * The platform parts (fp_attack_win.h, linux/gate_fp_attack.h) hold the sites, hooks and install. */

/* Entry points.
 *   fa_gas_enter / _exit, fa_apply_enter    the hooks of get_attackstrength and apply, any X4 thread
 *   fa_sub_enter / _exit, fa_wl_enter / _exit, fa_rng_exit, fa_obj, fa_label
 *                                           the hooks inside a captured call
 *   fa_watch(id)                            lua_fp_attack_watch, at the arm before fa_arm (UI thread)
 *   fa_arm_ready(first, last)               fa_arm (the platform part), from lua_fp_attack
 *   fa_status(out, size)                    lua_fp_attack_status: the FP_ATTACK status row
 *   fa_row(index, out, size)                lua_fp_attack_row, every tick: one FP_ATTACK_ROW
 * tools/dev/census_fp_attack.py aligns two clients' rows. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_fp_attack_capture  diagnostic: {first tick, last tick}; needs native_gate_fp_redirect
 *   native_gate_fp_attack_watch    diagnostic: up to 32 saved IDs; needs native_gate_world_identities */

/* ---- Limits and kinds ---- */

#define FA_RECORDS 16384u
#define FA_IDS 32u
#define FA_THREADS 128u
#define FA_ARGS 16u
#define FA_BLOB 0x40u /* +0x8..+0x47 of a damage struct */
enum {
    FA_GAS = 1,
    FA_WL,
    FA_DPS,
    FA_ADD,
    FA_RNG,
    FA_DIST,
    FA_APPLY,
    FA_KINDS
};
enum {
    FA_IN_EXEC = 0,
    FA_IN_GAS,
    FA_IN_WL,
    FA_IN_DRONES,
    FA_IN_MISSILES,
    FA_IN_APPLY,
    FA_SCOPES
};
enum {
    FA_LABEL_NONE = 0,
    FA_LABEL_GAS1,
    FA_LABEL_GAS2,
    FA_LABEL_WL1,
    FA_LABEL_WL2,
    FA_LABEL_LOCAL
};
static const char *const fa_kind_names[FA_KINDS] = {"?", "gas", "wl", "dps", "add", "rng", "dist", "apply"};
static const char *const fa_scope_names[FA_SCOPES] = {"exec", "gas", "wl", "drones", "missiles", "apply"};
static const char *const fa_label_names[6] = {"-", "gas.out1", "gas.out2", "wl.out1", "wl.out2", "local"};

/* ---- State ---- */

/* One captured call; fa_put copies everything after ready in one piece. */
typedef struct {
    volatile LONG64 ready;
    uint64_t tick, call, seq;
    uint32_t kind, scope, thread, label, nargs, blobs; /* blobs: bit i = blob i present */
    uint64_t rt[4], key[4]; /* attacker, target, obj, obj2: runtime ID and saved key (0: none) */
    uint64_t time, rng_in, rng_out, ret;
    uint64_t args[FA_ARGS];
    unsigned char blob[4][FA_BLOB];
} fa_record;
typedef struct {
    unsigned depth; /* 1 while a captured gas call runs on this thread */
    uint64_t call, seq;
    uint64_t rt[2], key[2]; /* its attacker and target */
    const unsigned char *gas_out[2], *wl_out[2];
} fa_ctx;
static volatile LONG64 fa_thread_keys[FA_THREADS];
static fa_ctx fa_ctxs[FA_THREADS];
static fa_record fa_ring[FA_RECORDS];
static uint64_t fa_ids[FA_IDS], fa_first, fa_last;
static unsigned fa_id_count, fa_installed, fa_restored;
static const char *fa_stage = "idle";
static volatile LONG64 fa_open; /* captured gas calls in progress, all threads: the sub-hooks' fast path */
static volatile LONG64 fa_records, fa_dropped, fa_calls_captured, fa_nested, fa_no_context, fa_outside,
        fa_unread;
static volatile LONG64
        fa_unwound; /* captured gas calls an exception unwound (closed without a row; Windows) */
static volatile LONG64 fa_hits[FA_KINDS], fa_kept[FA_KINDS];
static uint64_t fa_scan, fa_emitted;
static unsigned fa_sites_hooked, fa_sites_skipped;
static uint64_t *fa_tls_rng(void);
static double *fa_tls_time(void);
static uint64_t *fa_test_rng;
static double *fa_test_time; /* tests only: the thread's words (NULL: the real ones) */

/* ---- Thread contexts ---- */

/* This thread's context; claim: take a free one when it has none. */
static fa_ctx *fa_context(int claim) {
    const LONG64 key = (LONG64)GetCurrentThreadId() + 1;
    for (unsigned i = 0; i < FA_THREADS; i++) {
        if (fa_thread_keys[i] == key) {
            return &fa_ctxs[i];
        }
    }
    if (!claim) {
        return NULL;
    }
    for (unsigned i = 0; i < FA_THREADS; i++) {
        if (!fa_thread_keys[i] && InterlockedCompareExchange64(&fa_thread_keys[i], key, 0) == 0) {
            return &fa_ctxs[i];
        }
    }
    return NULL;
}

/* ---- Keys and the window ---- */

/* An object's runtime ID (+8) and saved key (0 when it has none). */
static uint64_t fa_key(const void *object, uint64_t *runtime) {
    uint64_t r = 0;
    unsigned klass = WORLD_KEY_NONE;
    *runtime = 0;
    if (!object || !read_local((const unsigned char *)object + 8, &r, 8) || !r) {
        return 0;
    }
    *runtime = r;
    const uint64_t k = world_identity_installed ? world_identity_key(r, &klass) : 0;
    return k && klass == WORLD_KEY_SAVED ? k : 0;
}
static int fa_watched(uint64_t key) {
    if (!key) {
        return 0;
    }
    for (unsigned i = 0; i < fa_id_count; i++) {
        if (fa_ids[i] == key) {
            return 1;
        }
    }
    return 0;
}
static int fa_window(void) {
    const uint64_t t = stats.issued;
    return fa_installed && stats.active && t >= fa_first && t <= fa_last;
}

/* ---- Records ---- */

/* Damage struct i (+0x8..+0x47) as bits. */
static void fa_blob(fa_record *r, unsigned i, const void *structure) {
    if (!structure || !read_local((const unsigned char *)structure + 8, r->blob[i], FA_BLOB)) {
        InterlockedIncrement64(&fa_unread);
        return;
    }
    r->blobs |= 1u << i;
}
static void fa_words_in(fa_record *r) {
    const uint64_t *rng = fa_tls_rng();
    const double *time = fa_tls_time();
    if (rng) {
        r->rng_in = *rng;
    }
    if (time) {
        /* The double's bits, never its value converted. */
        memcpy(&r->time, time, 8);
    }
}
static void fa_words_out(fa_record *r) {
    const uint64_t *rng = fa_tls_rng();
    if (rng) {
        r->rng_out = *rng;
    }
}
static void fa_put(fa_record *r) {
    InterlockedIncrement64(&fa_kept[r->kind < FA_KINDS ? r->kind : 0]);
    const LONG64 index = InterlockedIncrement64(&fa_records) - 1;
    if (index >= (LONG64)FA_RECORDS) {
        InterlockedIncrement64(&fa_dropped);
        return;
    }
    fa_record *slot = &fa_ring[index];
    memcpy((unsigned char *)slot + sizeof(slot->ready), (const unsigned char *)r + sizeof(r->ready),
           sizeof(*r) - sizeof(r->ready));
    InterlockedExchange64(&slot->ready, index + 1);
}
static void fa_begin_record(fa_record *r, unsigned kind, unsigned scope) {
    memset(r, 0, sizeof(*r));
    r->kind = kind;
    r->scope = scope;
    r->tick = stats.issued;
    r->thread = GetCurrentThreadId() == ui_thread ? 0 : 1;
}

/* ---- The capture (the platform hooks call these around the original) ---- */

/* gas: the attacker, its two damage structs and the target; NULL when this call is not captured. */
static fa_ctx *fa_gas_enter(fa_record *r, const void *attacker, const void *target, const void *out1,
                            const void *out2) {
    InterlockedIncrement64(&fa_hits[FA_GAS]);
    if (!fa_window()) {
        return NULL;
    }
    uint64_t art, trt;
    const uint64_t ak = fa_key(attacker, &art), tk = fa_key(target, &trt);
    if (fa_id_count && !fa_watched(ak) && !fa_watched(tk)) {
        InterlockedIncrement64(&fa_outside);
        return NULL;
    }
    fa_ctx *c = fa_context(1);
    if (!c) {
        InterlockedIncrement64(&fa_no_context);
        return NULL;
    }
    if (c->depth) {
        InterlockedIncrement64(&fa_nested);
        return NULL;
    }
    fa_begin_record(r, FA_GAS, FA_IN_EXEC);
    c->depth = 1;
    c->call = (uint64_t)InterlockedIncrement64(&fa_calls_captured);
    c->seq = 0;
    c->rt[0] = art;
    c->rt[1] = trt;
    c->key[0] = ak;
    c->key[1] = tk;
    c->gas_out[0] = (const unsigned char *)out1;
    c->gas_out[1] = (const unsigned char *)out2;
    c->wl_out[0] = c->wl_out[1] = NULL;
    r->call = c->call;
    r->seq = c->seq++;
    r->rt[0] = art;
    r->rt[1] = trt;
    r->key[0] = ak;
    r->key[1] = tk;
    fa_blob(r, 0, out1);
    fa_blob(r, 2, out2);
    fa_words_in(r);
    InterlockedIncrement64(&fa_open);
    return c;
}
static void fa_gas_exit(fa_ctx *c, fa_record *r, const void *out1, const void *out2) {
    fa_blob(r, 1, out1);
    fa_blob(r, 3, out2);
    fa_words_out(r);
    c->depth = 0;
    c->gas_out[0] = c->gas_out[1] = c->wl_out[0] = c->wl_out[1] = NULL;
    InterlockedAdd64(&fa_open, -1);
    fa_put(r);
}
/* A call inside a captured gas call on this thread; NULL otherwise. */
static fa_ctx *fa_sub_enter(fa_record *r, unsigned kind, unsigned scope) {
    InterlockedIncrement64(&fa_hits[kind]);
    if (!InterlockedCompareExchange64(&fa_open, 0, 0)) {
        return NULL;
    }
    fa_ctx *c = fa_context(0);
    if (!c || !c->depth) {
        return NULL;
    }
    fa_begin_record(r, kind, scope);
    r->call = c->call;
    r->seq = c->seq++;
    r->rt[0] = c->rt[0];
    r->rt[1] = c->rt[1];
    r->key[0] = c->key[0];
    r->key[1] = c->key[1];
    fa_words_in(r);
    return c;
}
static void fa_sub_exit(fa_record *r) {
    fa_words_out(r);
    fa_put(r);
}
static void fa_obj(fa_record *r, unsigned i, const void *object) {
    r->key[i] = fa_key(object, &r->rt[i]);
}
static unsigned fa_label(const fa_ctx *c, const void *acc) {
    const unsigned char *a = (const unsigned char *)acc;
    if (a && a == c->gas_out[0]) {
        return FA_LABEL_GAS1;
    }
    if (a && a == c->gas_out[1]) {
        return FA_LABEL_GAS2;
    }
    if (a && a == c->wl_out[0]) {
        return FA_LABEL_WL1;
    }
    if (a && a == c->wl_out[1]) {
        return FA_LABEL_WL2;
    }
    return FA_LABEL_LOCAL;
}
/* The weapon loop: the platform passes its normalized arguments (FA_WL_ARGS of them) and its two structs. */
#define FA_WL_ARGS 14u
static fa_ctx *fa_wl_enter(fa_record *r, const void *out1, const void *out2, const void *a13,
                           const uint64_t args[FA_WL_ARGS]) {
    fa_ctx *c = fa_sub_enter(r, FA_WL, FA_IN_GAS);
    if (!c) {
        return NULL;
    }
    c->wl_out[0] = (const unsigned char *)out1;
    c->wl_out[1] = (const unsigned char *)out2;
    fa_obj(r, 2, a13);
    r->nargs = FA_WL_ARGS;
    memcpy(r->args, args, FA_WL_ARGS * 8);
    fa_blob(r, 0, out1);
    fa_blob(r, 2, out2);
    return c;
}
static void fa_wl_exit(fa_ctx *c, fa_record *r, const void *out1, const void *out2) {
    fa_blob(r, 1, out1);
    fa_blob(r, 3, out2);
    c->wl_out[0] = c->wl_out[1] = NULL;
    fa_sub_exit(r);
}
/* A draw: rng_in/rng_out are the state the draw steps (the hook sets rng_in), not the thread's word. */
static void fa_rng_exit(fa_record *r, const uint64_t *state) {
    if (state) {
        r->rng_out = *state;
    } else {
        fa_words_out(r);
    }
    fa_put(r);
}
/* apply: captured on its own (call 0) by the window and the watch list. */
static int fa_apply_enter(fa_record *r, const void *attacker, const void *target, const void *damage) {
    InterlockedIncrement64(&fa_hits[FA_APPLY]);
    if (!fa_window()) {
        return 0;
    }
    uint64_t art, trt;
    const uint64_t ak = fa_key(attacker, &art), tk = fa_key(target, &trt);
    if (fa_id_count && !fa_watched(ak) && !fa_watched(tk)) {
        return 0;
    }
    fa_begin_record(r, FA_APPLY, FA_IN_APPLY);
    r->rt[0] = art;
    r->rt[1] = trt;
    r->key[0] = ak;
    r->key[1] = tk;
    fa_blob(r, 0, damage);
    fa_words_in(r);
    return 1;
}

/* ---- Configuration ---- */

static int fa_watch(uint64_t id) {
    if (!id) {
        return 0;
    }
    for (unsigned i = 0; i < fa_id_count; i++) {
        if (fa_ids[i] == id) {
            return 1;
        }
    }
    if (fa_installed || fa_id_count >= FA_IDS) {
        return 0;
    }
    fa_ids[fa_id_count++] = id;
    return 1;
}
/* Shared arm checks: after fp_redirect, before the first admitted frame on the UI thread, with world
 * identities. */
static int fa_arm_ready(uint64_t first, uint64_t last) {
    if (!first || first > last) {
        fa_stage = "window";
        return 0;
    }
    if (!fr_installed || !stats.active || (boot_mode && boot_phase) || stats.issued ||
        GetCurrentThreadId() != ui_thread) {
        fa_stage = "refused";
        return 0;
    }
    if (!world_identity_installed) {
        fa_stage = "needs";
        return 0;
    }
    fa_first = first;
    fa_last = last;
    fa_records = fa_dropped = fa_calls_captured = fa_nested = fa_no_context = fa_outside = fa_unread =
            fa_unwound = 0;
    fa_open = 0;
    for (unsigned k = 0; k < FA_KINDS; k++) {
        fa_hits[k] = fa_kept[k] = 0;
    }
    fa_scan = fa_emitted = 0;
    return 1;
}

/* ---- Status and rows ---- */

static int fa_status(char *out, size_t cap) {
    status_row row = status_begin(out, cap);
    status_uint(&row, "installed", fa_installed);
    status_uint(&row, "restored", fa_restored);
    status_text(&row, "stage", fa_stage);
    status_key(&row, "window");
    status_append_u64(&row, fa_first);
    status_append_text(&row, "..");
    status_append_u64(&row, fa_last);
    status_uint(&row, "ids", fa_id_count);
    status_uint(&row, "sites", fa_sites_hooked);
    status_uint(&row, "skipped", fa_sites_skipped);
    status_i64(&row, "captured", fa_calls_captured);
    status_i64(&row, "nested", fa_nested);
    status_i64(&row, "no_context", fa_no_context);
    status_i64(&row, "outside", fa_outside);
    status_i64(&row, "unread", fa_unread);
    status_i64(&row, "open", fa_open);
    status_i64(&row, "records", fa_records < (LONG64)FA_RECORDS ? fa_records : (LONG64)FA_RECORDS);
    status_i64(&row, "dropped", fa_dropped);
    status_u64(&row, "rows", fa_emitted);
    status_key(&row, "hits");
    status_append_text(&row, "gas:");
    status_append_i64(&row, fa_hits[FA_GAS]);
    status_append_text(&row, ",wl:");
    status_append_i64(&row, fa_hits[FA_WL]);
    status_append_text(&row, ",dps:");
    status_append_i64(&row, fa_hits[FA_DPS]);
    status_append_text(&row, ",add:");
    status_append_i64(&row, fa_hits[FA_ADD]);
    status_append_text(&row, ",rng:");
    status_append_i64(&row, fa_hits[FA_RNG]);
    status_append_text(&row, ",dist:");
    status_append_i64(&row, fa_hits[FA_DIST]);
    status_append_text(&row, ",apply:");
    status_append_i64(&row, fa_hits[FA_APPLY]);
    status_key(&row, "kept");
    status_append_text(&row, "gas:");
    status_append_i64(&row, fa_kept[FA_GAS]);
    status_append_text(&row, ",wl:");
    status_append_i64(&row, fa_kept[FA_WL]);
    status_append_text(&row, ",dps:");
    status_append_i64(&row, fa_kept[FA_DPS]);
    status_append_text(&row, ",add:");
    status_append_i64(&row, fa_kept[FA_ADD]);
    status_append_text(&row, ",rng:");
    status_append_i64(&row, fa_kept[FA_RNG]);
    status_append_text(&row, ",dist:");
    status_append_i64(&row, fa_kept[FA_DIST]);
    status_append_text(&row, ",apply:");
    status_append_i64(&row, fa_kept[FA_APPLY]);
    status_i64(&row, "unwound", fa_unwound);
    return status_end(&row);
}
static char *fa_id_text(char *out, uint64_t key, uint64_t runtime) {
    if (key) {
        snprintf(out, 24, "%016llx", (unsigned long long)key);
    } else if (runtime) {
        snprintf(out, 24, "r%llx", (unsigned long long)runtime);
    } else {
        memcpy(out, "-", 2);
    }
    return out;
}
static char *fa_blob_text(char *out, const fa_record *r, unsigned i) {
    static const char digits[] = "0123456789abcdef";
    if (!((r->blobs >> i) & 1u)) {
        memcpy(out, "-", 2);
        return out;
    }
    for (unsigned k = 0; k < FA_BLOB; k++) {
        out[2 * k] = digits[r->blob[i][k] >> 4];
        out[2 * k + 1] = digits[r->blob[i][k] & 15];
    }
    out[2 * FA_BLOB] = 0;
    return out;
}
/* The index-th record in ring order (asked from 0, the probe's cursor); a record not yet complete ends the
 * scan. */
static int fa_row(uint64_t index, char *out, size_t cap) {
    if (index != fa_emitted || fa_scan >= FA_RECORDS) {
        return 0;
    }
    const LONG64 count = InterlockedCompareExchange64(&fa_records, 0, 0);
    if ((LONG64)fa_scan >= count) {
        return 0;
    }
    const fa_record *r = &fa_ring[fa_scan];
    if (InterlockedCompareExchange64((volatile LONG64 *)&r->ready, 0, 0) != (LONG64)fa_scan + 1) {
        return 0;
    }
    char ids[4][24], args[FA_ARGS * 17 + 2], blobs[4][2 * FA_BLOB + 1];
    size_t at = 0;
    args[0] = '-';
    args[1] = 0;
    for (unsigned k = 0; k < r->nargs && k < FA_ARGS; k++) {
        at += (size_t)snprintf(args + at, sizeof(args) - at, "%s%llx", k ? "," : "",
                               (unsigned long long)r->args[k]);
    }
    status_row row = status_begin(out, cap);
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_u64(&row, "call", r->call);
    status_u64(&row, "seq", r->seq);
    status_text(&row, "kind", fa_kind_names[r->kind < FA_KINDS ? r->kind : 0]);
    status_text(&row, "in", fa_scope_names[r->scope < FA_SCOPES ? r->scope : 0]);
    status_text(&row, "thread", r->thread ? "other" : "ui");
    status_text(&row, "attacker", fa_id_text(ids[0], r->key[0], r->rt[0]));
    status_text(&row, "target", fa_id_text(ids[1], r->key[1], r->rt[1]));
    status_text(&row, "obj", fa_id_text(ids[2], r->key[2], r->rt[2]));
    status_text(&row, "obj2", fa_id_text(ids[3], r->key[3], r->rt[3]));
    status_text(&row, "label", fa_label_names[r->label < 6 ? r->label : 0]);
    status_hex64(&row, "time", r->time);
    status_key(&row, "rng");
    status_append_hex64(&row, r->rng_in);
    status_append_text(&row, ":");
    status_append_hex64(&row, r->rng_out);
    status_hex_u64(&row, "ret", r->ret);
    status_text(&row, "args", args);
    status_text(&row, "b0", fa_blob_text(blobs[0], r, 0));
    status_text(&row, "b1", fa_blob_text(blobs[1], r, 1));
    status_text(&row, "b2", fa_blob_text(blobs[2], r, 2));
    status_text(&row, "b3", fa_blob_text(blobs[3], r, 3));
    if (!status_fits(&row)) {
        return 0;
    }
    ++fa_scan;
    ++fa_emitted;
    return status_length(&row);
}
