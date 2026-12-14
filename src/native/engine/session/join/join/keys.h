/* Join part: refusal notes, context and cue keys. Included by session/join/join.h only. */

/* ---- Refusal notes ---- */

/* The record a refusal stopped at: the check that failed and the raw fields it read, as comma-separated
 * name=value pairs without spaces or '|'. Shown in the saver's JOIN_RESULT detail and the joiner's
 * JOIN_STATUS rx_detail. */
static char join_fault[256] = "-";
static int join_note(const char *format, ...) {
    va_list list;
    va_start(list, format);
    vsnprintf(join_fault, sizeof(join_fault), format, list);
    va_end(list);
    return 0;
}
#ifndef X4MP_RUST_JOIN /* admit_ai_md's and capture's (Rust in session/join/join) */
/* The record's own fields in front of the check its key refused with. */
static int join_note_record(const char *format, ...) {
    char inner[sizeof(join_fault)], head[128];
    memcpy(inner, join_fault, sizeof(inner));
    va_list list;
    va_start(list, format);
    vsnprintf(head, sizeof(head), format, list);
    va_end(list);
    snprintf(join_fault, sizeof(join_fault), "%s,%s", head, inner);
    return 0;
}
#endif /* X4MP_RUST_JOIN */
/* More fields after the note. */
static void join_note_more(const char *format, ...) {
    size_t used = strlen(join_fault);
    if (used + 1 >= sizeof(join_fault)) {
        return;
    }
    va_list list;
    va_start(list, format);
    vsnprintf(join_fault + used, sizeof(join_fault) - used, format, list);
    va_end(list);
}
#define JOIN_P(p) ((unsigned long long)(uintptr_t)(p))

/* ---- Context and cue keys ---- */

#ifndef X4MP_RUST_JOIN /* the keys' C; Rust: src/native/rust/engine (the notes above: both builds) */

/* 1: key read; 0: not a live context (join_ctx_check names why). A context whose script is unreadable keeps
 * script 0 and flags 1. */
static const char *join_ctx_check = "-";
static int join_ctx_key(const join_engine *e, uintptr_t ctx, join_ctx_rec *k, unsigned *flags) {
    uintptr_t vtable = 0, entity = 0, script = 0;
    uint64_t lifetime = 0, runtime = 0;
    memset(k, 0, sizeof(*k));
    *flags = 0;
    if (!ctx) {
        join_ctx_check = "null";
        return 0;
    }
    if (!join_read((void *)ctx, &vtable, 8) || vtable != e->ctx_vtable) {
        join_ctx_check = "vtable";
        return 0;
    }
    if (!join_read((void *)(ctx + 8), &lifetime, 8) || !lifetime) {
        join_ctx_check = "id";
        return 0;
    }
    unsigned klass = WORLD_KEY_NONE;
    if (join_read((void *)(ctx + JOIN_CTX_ENTITY), &entity, 8) && entity &&
        join_read((void *)(entity + 8), &runtime, 8) && runtime) {
        k->owner = join_key(runtime, &klass);
    }
    k->klass = klass;
    if (klass == WORLD_KEY_NONE) {
        k->owner = 0;
    }
    if (join_read((void *)(ctx + JOIN_CTX_SCRIPT), &script, 8) && script) {
        k->script = join_script(ctx);
        if (!k->script) {
            *flags |= 1;
        }
        if (!join_read((void *)(script + 0x58), &k->version, 4)) {
            *flags |= 1;
        }
    }
    return 1;
}
/* The ctx's raw fields after join_ctx_key refused it. */
static void join_note_ctx(const char *where, unsigned index, uintptr_t ctx) {
    uintptr_t vtable = 0;
    uint64_t id = 0;
    if (ctx) {
        (void)join_read((void *)ctx, &vtable, 8);
        (void)join_read((void *)(ctx + 8), &id, 8);
    }
    join_note("%s#%u,check=ctx_%s,ctx=%llx,vtable=%llx,id=%llx", where, index, join_ctx_check, JOIN_P(ctx),
              JOIN_P(vtable), (unsigned long long)id);
}
/* Every AIScriptContext in the order of the global list; every link is checked both ways. 0 with join_fault
 * set. */
static int join_ctx_list(const join_engine *e, uintptr_t **out, uint32_t *count) {
    uintptr_t cur = 0, tail = 0, prev = 0, *items = NULL;
    uint32_t n = 0, cap = 0;
    *out = NULL;
    *count = 0;
    if (!e->ctx_head || !e->ctx_tail || !join_read((void *)e->ctx_head, &cur, 8) ||
        !join_read((void *)e->ctx_tail, &tail, 8)) {
        return join_note("check=list_head,head=%llx,tail=%llx", JOIN_P(e->ctx_head), JOIN_P(e->ctx_tail));
    }
    while (cur) {
        uintptr_t back = 0, next = 0;
        if (!join_read((void *)(cur + JOIN_CTX_PREV), &back, 8) || back != prev) {
            free(items);
            return join_note("check=list_prev,index=%u,ctx=%llx,prev=%llx,expected=%llx", n, JOIN_P(cur),
                             JOIN_P(back), JOIN_P(prev));
        }
        if (!join_read((void *)(cur + JOIN_CTX_NEXT), &next, 8)) {
            free(items);
            return join_note("check=list_next,index=%u,ctx=%llx", n, JOIN_P(cur));
        }
        if (!JOIN_PUSH(items, n, cap, cur)) {
            free(items);
            return join_note("check=list_length,index=%u,ctx=%llx", n, JOIN_P(cur));
        }
        prev = cur;
        cur = next;
    }
    if (prev != tail) {
        free(items);
        return join_note("check=list_tail,count=%u,last=%llx,tail=%llx", n, JOIN_P(prev), JOIN_P(tail));
    }
    *out = items;
    *count = n;
    return 1;
}
/* Pointer vectors (sub-cue slots, created lists) read once per capture or admission. Root keys are computed
 * once per root and static cue keys once per static cue, cached by address; a full cache recomputes. */
typedef struct {
    uintptr_t at;
    uintptr_t *items;
    uint32_t n;
} join_vec_cache;
#define JOIN_VECS 64u
static join_vec_cache join_vecs[JOIN_VECS];
static unsigned join_vecs_next;
static join_key_cache join_roots[JOIN_ROOTS], join_statics[JOIN_ROOTS];
static void join_keys_reset(void) {
    for (unsigned i = 0; i < JOIN_VECS; i++) {
        free(join_vecs[i].items);
    }
    memset(join_vecs, 0, sizeof(join_vecs));
    join_vecs_next = 0;
    memset(join_roots, 0, sizeof(join_roots));
    memset(join_statics, 0, sizeof(join_statics));
}
static int join_cache_get(const join_key_cache *cache, uintptr_t at, uint64_t *key) {
    for (unsigned n = 0, i = (unsigned)(lockstep_mix(at) % JOIN_ROOTS); n < JOIN_ROOTS;
         n++, i = (i + 1) % JOIN_ROOTS) {
        if (cache[i].at == at) {
            *key = cache[i].key;
            return 1;
        }
        if (!cache[i].at) {
            return 0;
        }
    }
    return 0;
}
static void join_cache_put(join_key_cache *cache, uintptr_t at, uint64_t key) {
    for (unsigned n = 0, i = (unsigned)(lockstep_mix(at) % JOIN_ROOTS); n < JOIN_ROOTS;
         n++, i = (i + 1) % JOIN_ROOTS) {
        if (!cache[i].at) {
            cache[i].at = at;
            cache[i].key = key;
            return;
        }
    }
}
static const join_vec_cache *join_vector(uintptr_t at) {
    for (unsigned i = 0; i < JOIN_VECS; i++) {
        if (at && join_vecs[i].at == at) {
            return &join_vecs[i];
        }
    }
    uintptr_t begin = 0, end = 0;
    if (!at || !join_read((void *)at, &begin, 8) || !join_read((void *)(at + 8), &end, 8) || end < begin ||
        (end - begin) % 8 || (end - begin) / 8 > JOIN_CUE_LIST_MAX) {
        return NULL;
    }
    uint32_t n = (uint32_t)((end - begin) / 8);
    uintptr_t *items = n ? malloc(n * sizeof(*items)) : NULL;
    if (n && (!items || !join_read((void *)begin, items, n * 8u))) {
        free(items);
        return NULL;
    }
    join_vec_cache *c = &join_vecs[join_vecs_next++ % JOIN_VECS];
    free(c->items);
    c->at = at;
    c->items = items;
    c->n = n;
    return c;
}
/* The item's position in the vector: every slot counted (sub-cue slots), or only the non-empty ones (a
 * created list, as the save writes it); -1 absent, -2 unreadable. *count: the vector's length. */
static int64_t join_vector_index(uintptr_t at, uintptr_t item, int dense, uint32_t *count) {
    const join_vec_cache *v = join_vector(at);
    *count = 0;
    if (!v) {
        return -2;
    }
    int64_t seen = 0;
    *count = v->n;
    for (uint32_t i = 0; i < v->n; i++) {
        if (v->items[i] == item) {
            return dense ? seen : (int64_t)i;
        }
        if (v->items[i]) {
            ++seen;
        }
    }
    return -1;
}
/* A static cue's path key: FNV-1a 64 of "<script>.<root>.<...>.<cue>", from its script's name and the own
 * name of every static cue from its root down to it. A nameless one below the root is "#<slot>" in its
 * parent's slots. Every level must be a static cue of the same script. The path is
 * determinism/scripts/md/cue_name.h's, shared with the modules' cue names. 0 with join_fault naming the
 * check. */
/* Text for a diagnostic row: appended with truncation, ' ' and '|' as '_' (rows are space-separated
 * name=value pairs). */
static size_t join_append(char *out, size_t cap, size_t used, const char *text, size_t n) {
    for (size_t i = 0; i < n && used + 1 < cap; i++) {
        out[used++] = text[i] == ' ' || text[i] == '|' ? '_' : text[i];
    }
    if (cap) {
        out[used < cap ? used : cap - 1] = 0;
    }
    return used;
}
/* The key, and with out the path text "<script>.<root>...<cue>" for rows; the cache serves only calls without
 * it. */
static int join_static_path(const join_engine *e, uintptr_t s, uint64_t *key, char *out, size_t cap) {
    if (!out && join_cache_get(join_statics, s, key)) {
        return 1;
    }
    cue_path p;
    char text[512];
    if (out && cap) {
        out[0] = 0;
    }
    if (!cue_path_with(join_read, e->cue_vtable, s, out ? text : NULL, out ? sizeof(text) : 0, &p)) {
        char why[sizeof(join_fault)];
        cue_path_text(&p, why, sizeof(why));
        return join_note("%s", why);
    }
    if (out) {
        join_append(out, cap, 0, text, strlen(text));
    }
    *key = p.key;
    if (!out) {
        join_cache_put(join_statics, s, p.key);
    }
    return 1;
}
static int join_static_key(const join_engine *e, uintptr_t s, uint64_t *key) {
    return join_static_path(e, s, key, NULL, 0);
}
static int join_root_key(const join_engine *e, uintptr_t root, uint64_t *key, unsigned depth);
/* A cue's key (name, root, ordinal) with its state and activation. 0 with join_fault naming the check and its
 * fields. */
static int join_cue_ident(const join_engine *e, uintptr_t cue, join_md_rec *r, unsigned depth) {
    uintptr_t vtable = 0, def = 0, root = 0;
    if (!join_read((void *)cue, &vtable, 8) || vtable != e->cue_vtable) {
        return join_note("check=cue_vtable,cue=%llx,vtable=%llx", JOIN_P(cue), JOIN_P(vtable));
    }
    if (!join_read((void *)(cue + JOIN_CUE_DEF), &def, 8) || !def) {
        return join_note("check=def,cue=%llx,def=%llx", JOIN_P(cue), JOIN_P(def));
    }
    if (!join_read((void *)(cue + JOIN_CUE_STATE), &r->state, 4) ||
        !join_read((void *)(cue + JOIN_CUE_ACTIVATION), &r->activation, 8)) {
        return join_note("check=state,cue=%llx", JOIN_P(cue));
    }
    r->name = 0;
    r->root = 0;
    r->ordinal = 0;
    if (!join_static_key(e, def, &r->name)) {
        return 0; /* an instance: its static cue's */
    }
    if (def == cue) {
        return 1; /* a static cue */
    }
    if (!join_read((void *)(cue + JOIN_CUE_ROOT), &root, 8) || !root) {
        return join_note("check=root,cue=%llx,def=%llx,root=%llx", JOIN_P(cue), JOIN_P(def), JOIN_P(root));
    }
    uint64_t path = 0;
    unsigned up = 0;
    for (uintptr_t cur = cue; cur != root;) {
        uintptr_t parent = 0;
        uint32_t n = 0;
        if (++up > JOIN_CUE_DEPTH || !join_read((void *)(cur + JOIN_CUE_PARENT), &parent, 8) || !parent) {
            return join_note("check=parent,cue=%llx,at=%llx,parent=%llx,root=%llx,depth=%u", JOIN_P(cue),
                             JOIN_P(cur), JOIN_P(parent), JOIN_P(root), up);
        }
        int64_t slot = join_vector_index(parent + JOIN_CUE_CHILDREN, cur, 0, &n);
        if (slot < 0) {
            return join_note("check=slot,cue=%llx,at=%llx,parent=%llx,root=%llx,slots=%u,why=%d", JOIN_P(cue),
                             JOIN_P(cur), JOIN_P(parent), JOIN_P(root), n, (int)slot);
        }
        path = lockstep_mix(path ^ ((uint64_t)slot + 1u));
        cur = parent;
    }
    if (up) {
        r->ordinal = (uint32_t)(path >> 32) | 1u;
    }
    return join_root_key(e, root, &r->root, depth);
}
/* A root instance: its creator's key mixed with its index among the creator's created instances. */
static int join_root_key(const join_engine *e, uintptr_t root, uint64_t *key, unsigned depth) {
    if (join_cache_get(join_roots, root, key)) {
        return 1;
    }
    uintptr_t creator = 0, cdef = 0;
    uint32_t count = 0;
    uint64_t ck = 0;
    if (!join_read((void *)(root + JOIN_CUE_CREATOR), &creator, 8) || !creator) {
        return join_note("check=creator,root=%llx,creator=%llx", JOIN_P(root), JOIN_P(creator));
    }
    int64_t index = join_vector_index(creator + JOIN_CUE_INSTANCES, root, 1, &count);
    if (index < 0) {
        return join_note("check=creator_index,root=%llx,creator=%llx,created=%u,why=%d", JOIN_P(root),
                         JOIN_P(creator), count, (int)index);
    }
    if (!join_read((void *)(creator + JOIN_CUE_DEF), &cdef, 8) || !cdef) {
        return join_note("check=creator_def,root=%llx,creator=%llx,def=%llx", JOIN_P(root), JOIN_P(creator),
                         JOIN_P(cdef));
    }
    if (cdef == creator) {
        if (!join_static_key(e, creator, &ck)) {
            return 0;
        }
    } else {
        join_md_rec c;
        memset(&c, 0, sizeof(c));
        if (depth >= JOIN_CUE_CREATORS) {
            return join_note("check=creator_depth,root=%llx,creator=%llx,depth=%u", JOIN_P(root),
                             JOIN_P(creator), depth);
        }
        if (!join_cue_ident(e, creator, &c, depth + 1)) {
            return 0;
        }
        ck = lockstep_mix(c.name ^ lockstep_mix(c.root ^ ((uint64_t)c.ordinal << 1 | 1u)));
    }
    *key = lockstep_mix(ck ^ lockstep_mix((uint64_t)index + 1u)) | 1u;
    join_cache_put(join_roots, root, *key); /* after the creator's own keys went in */
    return 1;
}
static int join_cue_key(const join_engine *e, uintptr_t cue, join_md_rec *r) {
    return join_cue_ident(e, cue, r, 0);
}
#endif /* X4MP_RUST_JOIN */
