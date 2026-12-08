/* World find RNG, part: rows.
 * The status row, the event rows (WORLD_FIND_EVENT, WORLD_FIND_IDENTITY) and the Lua methods
 * world_find_rng_config, _status and _row; UI thread only. */

/* ---- Rows ---- */

/* The number of events complete before the first one still open. */
static unsigned world_find_ready(void) {
    unsigned n = 0, limit = world_find_reserved > WORLD_FIND_CAP ? WORLD_FIND_CAP : world_find_reserved;
    while (n < limit && InterlockedCompareExchange(&world_find_events[n].complete, 0, 0)) {
        ++n;
    }
    return n;
}
static int world_find_status(char *out, size_t size) {
    char digest[65];
    hex32(world_find_digest, digest);
    AcquireSRWLockShared(&world_find_lock);
    status_row row = status_begin(out, size);
    status_uint(&row, "schema", world_find_composition);
    status_uint(&row, "capacity", WORLD_FIND_CAP);
    status_uint(&row, "reserved", world_find_reserved);
    status_uint(&row, "complete", world_find_ready());
    status_uint(&row, "rows", world_find_exported);
    status_u64(&row, "calls", world_find_calls);
    status_u64(&row, "open", world_find_open);
    status_u64(&row, "restore_open", world_find_restore_open);
    status_u64(&row, "failures", world_find_failures);
    status_u64(&row, "dropped", world_find_dropped);
    status_flag(&row, "closed", world_find_closed);
    status_uint(&row, "used", world_find_used);
    status_u64(&row, "anchor_calls", world_find_anchor_calls);
    status_uint(&row, "anchor_ready", world_find_anchor_ready);
    status_uint(&row, "anchor_pending", world_find_anchor_pending);
    status_uint(&row, "anchor_errors", world_find_anchor_errors);
    status_hex64(&row, "seed", world_find_seed);
    status_text(&row, "digest", digest);
    status_hex64(&row, "saved_pilot", WORLD_FIND_SAVED);
    status_hex64(&row, "saved_order", WORLD_FIND_ORDER);
    status_uint(&row, "saved_script_decimal", WORLD_FIND_SAVED_SCRIPT);
    status_uint(&row, "scope_exception_cleanup", WORLD_FIND_SCOPE_CLEANUP);
    status_uint(&row, "enclosing_exception_cleanup", WORLD_FIND_ENCLOSING_CLEANUP);
    if (world_find_composition == 2) {
        status_text(&row, "composition", WORLD_FIND_THIRD_CONTRACT);
    }
    ReleaseSRWLockShared(&world_find_lock);
    return status_end_or_negative(&row);
}
/* Four rows per event: part 0 the event, parts 1..3 the identities (the anchor, before, after). */
static int world_find_format(const world_find_event *e, unsigned number, unsigned part, char *out,
                             size_t size) {
    if (part > 3) {
        return -1;
    }
    status_row row = status_begin(out, size);
    if (!part) {
        status_word(&row, "WORLD_FIND_EVENT");
        status_uint(&row, "event", number);
        status_text(&row, "part", "0");
        status_uint(&row, "errors", e->errors);
        status_uint(&row, "applied", e->applied);
        status_uint(&row, "restored", e->restored);
        status_uint(&row, "abnormal", e->abnormal);
        status_uint(&row, "thread", e->thread);
        status_uint(&row, "action", e->action);
        status_uint(&row, "candidate", e->candidate);
        status_uint(&row, "ordinal", e->ordinal);
        status_hex64(&row, "caller_before", e->caller_before);
        status_hex64(&row, "seed", e->seed);
        status_hex64(&row, "scoped_before", e->scoped_before);
        status_hex64(&row, "scoped_after", e->scoped_after);
        status_hex64(&row, "caller_after", e->caller_after);
        status_hex64(&row, "result", e->result);
        status_hex64(&row, "assigned", e->assigned);
    } else {
        const world_find_identity *i = part == 1 ? &world_find_anchor : part == 2 ? &e->before : &e->after;
        status_word(&row, "WORLD_FIND_IDENTITY");
        status_uint(&row, "event", number);
        status_uint(&row, "part", part);
        status_hex_u64(&row, "context", i->context);
        status_hex_u64(&row, "lifetime", i->context_id);
        status_hex_u64(&row, "entity", i->entity);
        status_hex_u64(&row, "runtime", i->runtime);
        status_hex64(&row, "saved", i->saved);
        status_hex_u64(&row, "script", i->script);
        status_uint(&row, "version", i->version);
        status_hex_u64(&row, "exec", i->exec);
        status_hex_u64(&row, "program", i->program);
        status_hex_u64(&row, "order", i->order);
        status_hex_u64(&row, "order_id", i->order_id);
        status_uint(&row, "state", i->state);
        status_hex_u64(&row, "backlink", i->backlink);
        status_hex_u64(&row, "registry", i->registry);
        status_hex_u64(&row, "group", i->group);
        status_hex(&row, "flags", i->flags);
        status_hex(&row, "generation", i->generation);
    }
    return status_end_or_negative(&row);
}

/* ---- Lua methods ---- */

static int lua_world_find_rng_config(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L, world_find_configure(text, length));
    return 1;
}
static int lua_world_find_rng_status(lua_State *L) {
    if (GetCurrentThreadId() != ui_thread || !world_find_started) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[1024];
    int n = world_find_status(out, sizeof(out));
    if (n < 0) {
        p_lua_pushnil(L);
    } else {
        p_lua_pushlstring(L, out, (size_t)n);
    }
    return 1;
}
static int lua_world_find_rng_row(lua_State *L) {
    double row = p_lua_tonumber(L, 1);
    unsigned ready = world_find_ready() * 4;
    if (GetCurrentThreadId() != ui_thread || !world_find_started || !isfinite(row) || row < 0 ||
        floor(row) != row) {
        p_lua_pushnil(L);
        return 1;
    }
    if (!row) {
        p_lua_pushnumber(L, ready);
        return 1;
    }
    if (row > ready || row != world_find_exported + 1) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned nrow = (unsigned)row - 1;
    char out[1536];
    int n = world_find_format(&world_find_events[nrow / 4], nrow / 4 + 1, nrow % 4, out, sizeof(out));
    if (n < 0) {
        p_lua_pushnil(L);
    } else {
        ++world_find_exported;
        p_lua_pushlstring(L, out, (size_t)n);
    }
    return 1;
}
