/* Script RNG, part: one census row as text. */

/* One census row per call (never one huge line per tick): the probe walks
 * absolute indices until nil. Evicted rows report evicted=1 so it keeps going. */
static int script_rng_row(uint64_t index, char *out, size_t cap) {
    LONG64 cursor = InterlockedCompareExchange64(&script_rng_cursor, 0, 0);
    if ((LONG64)index >= cursor) {
        return 0;
    }
    status_row row = status_begin(out, cap);
    if (cursor > (LONG64)SCRIPT_RNG_RING && index < (uint64_t)(cursor - (LONG64)SCRIPT_RNG_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
    } else {
        const script_rng_row_t *r = &script_rng_ring[index % SCRIPT_RNG_RING];
        char name[sizeof(r->name)];
        memcpy(name, r->name, sizeof(name));
        name[sizeof(name) - 1] = 0;
        for (size_t i = 0; name[i]; i++) {
            if ((unsigned char)name[i] <= 32 || (unsigned char)name[i] > 126 || name[i] == '|') {
                name[i] = '_';
            }
        }
        status_u64(&row, "index", index);
        status_u64(&row, "tick", r->tick);
        status_uint(&row, "src", r->source);
        status_uint(&row, "state", r->state);
        status_uint(&row, "kind", r->kind);
        status_uint(&row, "inst", r->instance);
        status_uint(&row, "depth", r->depth);
        status_hex64(&row, "owner", r->owner);
        status_hex64(&row, "stream", r->stream);
        status_hex64(&row, "detail", r->detail);
        status_u64(&row, "ord", r->ordinal);
        status_hex64(&row, "key", r->key);
        status_hex64(&row, "parent", r->parent);
        status_uint(&row, "seeded", r->seeded);
        status_hex64(&row, "seed", r->seed);
        status_hex64(&row, "exit", r->exit);
        status_i64(&row, "draws", r->draws == UINT32_MAX ? -1LL : (long long)r->draws);
        status_text(&row, "name", name[0] ? name : "-");
        status_hex64(&row, "caller", r->caller);
        status_uint(&row, "why", r->why);
        if (script_rng_options & SCRIPT_RNG_OPT_TRACE) {
            status_key(&row, "pc");
            status_append_hex_u64(&row, r->pc_begin);
            status_append_text(&row, "..");
            status_append_hex_u64(&row, r->pc_end);
            status_key(&row, "range");
            status_append_hex_u64(&row, r->range_begin);
            status_append_text(&row, "..");
            status_append_hex_u64(&row, r->range_end);
        }
    }
    return status_end(&row);
}
