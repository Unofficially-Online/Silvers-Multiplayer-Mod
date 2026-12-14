/* Anim clock, part: the ANIM_CLOCK status row, the held samples' rows and the definitions' rows. */

/* ---- Status and rows ---- */

/* Row `index` as an ANIM_CLOCK_HOLD_ROW; 0 when not there. */
static int animc_hold_row_text(uint64_t index, char *out, size_t cap) {
    const LONG64 count = InterlockedCompareExchange64(&animc_hold_rows, 0, 0);
    if (!animc_hold_ring ||
        index >= (uint64_t)(count < (LONG64)ANIMC_HOLD_RING ? count : (LONG64)ANIMC_HOLD_RING)) {
        return 0;
    }
    const animc_hold_row r = animc_hold_ring[index];
    unsigned klass = WORLD_KEY_NONE;
    const uint64_t key = r.owner ? world_identity_key(r.owner, &klass) : 0;
    double end;
    memcpy(&end, &r.end_bits, 8);
    status_row row = status_begin(out, cap);
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r.tick);
    status_char(&row, "kind", (char)r.kind);
    status_uint(&row, "context", r.context);
    status_hex64(&row, "key", key);
    status_uint(&row, "klass", klass);
    status_fixed(&row, "end", end, 4);
    status_uint(&row, "listeners", r.count);
    status_key(&row, "classes");
    status_append_hex(&row, r.classes[0]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.classes[1]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.classes[2]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.classes[3]);
    status_key(&row, "frames");
    status_append_hex(&row, r.frames[0]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[1]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[2]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[3]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[4]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[5]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[6]);
    status_append_text(&row, ",");
    status_append_hex(&row, r.frames[7]);
    return status_end(&row);
}
/* Kept definition i as an ANIM_CLOCK_DEF_ROW; 0 past the last. The first state's key is the asset's. */
static int animc_definition_row_text(unsigned index, char *out, size_t cap) {
    AcquireSRWLockShared(&animc_definitions_lock);
    const unsigned count = animc_definition_count;
    animc_definition_t d;
    memset(&d, 0, sizeof(d));
    if (index < count) {
        d = animc_definitions[animc_definition_order[index]];
    }
    ReleaseSRWLockShared(&animc_definitions_lock);
    if (index >= count) {
        return 0;
    }
    char types[ANIMC_DEF_TYPES * 9 + 1];
    size_t at = 0;
    types[0] = 0;
    for (unsigned i = 0; i < d.type_count && i < ANIMC_DEF_TYPES; i++) {
        at += (size_t)snprintf(types + at, sizeof(types) - at, i ? ",%x" : "%x", d.types[i]);
    }
    status_row row = status_begin(out, cap);
    status_uint(&row, "index", index);
    status_uint(&row, "states", d.states);
    status_hex64(&row, "first", d.first_key);
    status_int(&row, "takes", d.takes);
    status_key(&row, "types");
    status_append_uint(&row, d.type_count);
    status_append_text(&row, ":");
    status_append_text(&row, at ? types : "-");
    status_hex(&row, "owner", d.owner_vt);
    status_int(&row, "weapon", animc_weapon_class(d.owner_vt));
    status_i64(&row, "holds", d.holds);
    status_i64(&row, "passed", d.passed);
    return status_end(&row);
}
/* The ANIM_CLOCK row. */
static int animc_status(char *out, size_t capacity) {
    unsigned defs, weapons = 0;
    AcquireSRWLockShared(&animc_definitions_lock);
    defs = animc_definition_count;
    for (unsigned i = 0; i < defs; i++) {
        weapons += animc_weapon_class(animc_definitions[animc_definition_order[i]].owner_vt);
    }
    ReleaseSRWLockShared(&animc_definitions_lock);
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", animc_installed);
    status_i64(&row, "calls", animc_calls);
    status_i64(&row, "earlier", animc_earlier);
    status_i64(&row, "later", animc_later);
    status_i64(&row, "same", animc_same);
    status_i64(&row, "native", animc_native);
    status_i64(&row, "held", animc_held);
    status_i64(&row, "local", animc_local);
    status_i64(&row, "events", animc_local_events);
    status_i64(&row, "passed", animc_events_passed);
    status_text(&row, "rule",
                animc_local_rule == 3   ? "events"
                : animc_local_rule == 2 ? "next"
                : animc_local_rule      ? "any"
                                        : "ends");
    status_int(&row, "present", animc_present_render);
    status_uint(&row, "defs", defs);
    status_uint(&row, "weapons", weapons);
    status_text(&row, "why", animc_why);
    status_text(&row, "check", animc_check_why);
    status_i64(&row, "catchups", animc_catchups);
    status_i64(&row, "caught", animc_caught);
    status_i64(&row, "picks", animc_picks);
    status_i64(&row, "picks_local", animc_picks_local);
    status_i64(&row, "forwarded", animc_forwarded);
    status_i64(&row, "skipped", animc_loops_skipped);
    status_key(&row, "rest");
    status_append_int(&row, animc_rest);
    status_append_text(&row, "/");
    status_append_i64(&row, animc_rests);
    return status_end(&row);
}
