#ifndef X4MP_RUST_RADAR_WALK
static void rwalk_plan_chunk(void **at, void **stop, const rwalk_known *k, size_t bank, signed char *how) {
    for (void **p = at; p < stop; p++) {
        if (*p) {
            __builtin_prefetch(*p);
        }
    }
    for (void **p = at; p < stop; p++) {
        void *const c = *p;
        signed char h = -1;
        if (c && k) {
            const void *const a = (*(void ***)c)[RWALK_CONTAIN_SLOT];
            h = a == k->yes ? (signed char)k->stop_yes : a == k->no ? (signed char)k->stop_no : -1;
        }
        how[p - at] = h;
        if (c && h != 1) {
            __builtin_prefetch((unsigned char *)c + RWALK_CHILDREN + bank);
        }
    }
    for (void **p = at; p < stop; p++) {
        if (*p && how[p - at] != 1) {
            void **const b = *(void ***)((unsigned char *)*p + RWALK_CHILDREN + bank),
                         **const e = *(void ***)((unsigned char *)*p + RWALK_CHILDREN + 8 + bank);
            if (b != e) {
                __builtin_prefetch(b);
            }
        }
    }
}

/* The lean walk: a chunk's lines fetched together, the descend answer from the class where it is
 * known. The accept filter is asked for every child in X4's order, and what it takes is pushed the
 * same way, so the vector is X4's. */
static void rwalk_run_lean(void *component, rwalk_vector *out, void *accept, rwalk_descend *descend,
                           const rwalk_known *k, size_t bank, int own, LONG64 *children, LONG64 *taken,
                           LONG64 *known, LONG64 *asked) {
    void **at = *(void ***)((unsigned char *)component + RWALK_CHILDREN + bank),
         **const end = *(void ***)((unsigned char *)component + RWALK_CHILDREN + 8 + bank);
    while (at != end) {
        void **const stop = (size_t)(end - at) > RWALK_CHUNK ? at + RWALK_CHUNK : end;
        signed char how[RWALK_CHUNK];   /* -1 ask the filter, 0 enter, 1 stay out */
        rwalk_plan_chunk(at, stop, k, bank, how);
        for (void **p = at; p < stop; p++) {
            void *const child = *p;
            if (!child) {
                continue;
            }
            ++*children;
            if (descend && !descend->after && rwalk_ask(descend->filter, child)) {
                continue;
            }
            if (rwalk_ask(accept, child)) {
                rwalk_push(out, child, own);
                ++*taken;
            }
            if (descend && descend->after) {
                const signed char h = how[p - at];
                if (h >= 0) {
                    ++*known;
                    if (h) {
                        continue;
                    }
                } else {
                    ++*asked;
                    if (rwalk_ask(descend->filter, child)) {
                        continue;
                    }
                }
            }
            rwalk_run_lean(child, out, accept, descend, k, bank, own, children, taken, known, asked);
        }
        at = stop;
    }
}
#endif
