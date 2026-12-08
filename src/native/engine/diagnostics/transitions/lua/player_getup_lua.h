/* Get-up ledger, Lua surface: configure, one batch per tick, the state receipt and two status rows.
 * gate.player_getup_config(run, contract), gate.player_getup_batch(tick, run, epoch, word1, word2),
 * gate.player_getup_state(tick), gate.player_getup_status(), gate.player_getup_diagnostic_status().
 * Used by the fixture adapters (tools/dev/native_gate_player.lua, native_gate_player_origin.lua,
 * native_gate_getup_diagnostic.lua) when native_gate_player_probe is a get-up mode.
 * History: docs/native/history/player_getup.md */

/* Entry points (Lua methods registered in core/gate.c, UI thread).
 *   player_getup_config(run, contract)   native_gate_player_origin.lua, once at setup
 *   player_getup_batch(tick, ...)        native_gate_player.lua, every admitted tick
 *   player_getup_state(tick)             native_gate_player.lua: the PLAYER_GETUP_STATE_1 or _LOCAL_1 receipt
 *   player_getup_status()                native_gate_player_origin.lua at the stop (PLAYER_GETUP_STOP)
 *   player_getup_diagnostic_status()     native_gate_getup_diagnostic.lua */

/* ---- Configure and batch ---- */

static int lua_player_getup_config(lua_State *L) {
    size_t n = 0, cn = 0;
    const char *run = p_lua_tolstring(L, 1, &n), *contract = p_lua_tolstring(L, 2, &cn);
    p_lua_pushnumber(L, n == 64 && (!contract || (cn && cn < 24 && strlen(contract) == cn)) &&
                                getup_configure_mode(run, contract));
    return 1;
}
/* One admitted tick's input words; the stand-up at tick 30 calls X4's GetUp through the ledger. */
static int lua_player_getup_batch(lua_State *L) {
    double tick = p_lua_tonumber(L, 1), epoch = p_lua_tonumber(L, 3);
    size_t rn = 0, an = 0, bn = 0;
    const char *run = p_lua_tolstring(L, 2, &rn), *a = p_lua_tolstring(L, 4, &an),
               *b = p_lua_tolstring(L, 5, &bn);
    int ok = 0;
    if (rn == 64 && an == 8 && bn == 8 && epoch == 1 && isfinite(tick) && floor(tick) == tick && tick >= 1 &&
        tick <= 120) {
        ok = pgetup_batch(&getup_ledger, run, 1, (uint64_t)tick, a, b, getup_guard, NULL,
                          (pgetup_original)(X4P(0x1aba30)));
    } else {
        AcquireSRWLockExclusive(&getup_ledger.lock);
        ++getup_ledger.failures;
        ReleaseSRWLockExclusive(&getup_ledger.lock);
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- The state receipt ---- */

/* Colon-separated and positional, not key=value: tools parse it by position. */
static int lua_player_getup_state(lua_State *L) {
    porigin_sample sample;
    transition_state state;
    unsigned phase;
    double tick = p_lua_tonumber(L, 1);
    if (!getup_ledger.configured || !stats.active || GetCurrentThreadId() != ui_thread ||
        tick != stats.issued || getup_ledger.processed != stats.issued ||
        !getup_view(&sample, &state, &phase)) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[256];
    int n = snprintf(out, sizeof(out), "%s:%s:1:%llu:%u:%u:%u:0000000000011e12:00000000000ae79c:%x:%x:%u:%u",
                     gd_enabled ? "PLAYER_GETUP_LOCAL_1" : "PLAYER_GETUP_STATE_1", getup_ledger.run,
                     (unsigned long long)getup_ledger.processed, getup_ledger.claimed, getup_ledger.accepted,
                     phase, state.controller_type, state.model_type, state.player, state.owns_agent);
    if (n < 0 || (size_t)n >= sizeof(out)) {
        p_lua_pushnil(L);
    } else {
        p_lua_pushlstring(L, out, (size_t)n);
    }
    return 1;
}

/* ---- Status rows ---- */

static int lua_player_getup_status(lua_State *L) {
    if (!getup_ledger.configured || GetCurrentThreadId() != ui_thread) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[768];
    AcquireSRWLockShared(&getup_ledger.lock);
    pgetup_ledger *l = &getup_ledger;
    status_row row = status_begin(out, sizeof(out));
    status_key(&row, "schema");
    status_append_uint(&row, gd_enabled ? 2 : 1);
    status_append_text(&row, gd_enabled ? " contract=" GD_CONTRACT " native_clients=1 parity_checked=0" : "");
    status_text(&row, "run", l->run);
    status_text(&row, "epoch", "1");
    status_text(&row, "tick", "30");
    status_text(&row, "last", "120");
    status_u64(&row, "processed", l->processed);
    status_uint(&row, "claimed", l->claimed);
    status_uint(&row, "accepted", l->accepted);
    status_u64(&row, "calls", l->calls);
    status_u64(&row, "returns", l->returns);
    status_u64(&row, "unwinds", l->unwinds);
    status_u64(&row, "open", l->open);
    status_u64(&row, "stop_open", l->stop_open);
    status_u64(&row, "failures", l->failures);
    status_uint(&row, "closing", l->closing);
    status_text(&row, "player", "0000000000011e12");
    status_text(&row, "ship", "00000000000ae79c");
    status_text(&row, "command1", "87010000");
    status_text(&row, "command2", "00000000");
    status_text(&row, "completed_release", "0");
    status_text(&row, "independent_player", "0");
    status_text(&row, "atomic_lease", "0");
    status_text(&row, "queue_exception_cleanup", "0");
    status_text(&row, "boundary", "admitted_ui");
    ReleaseSRWLockShared(&l->lock);
    if (!status_fits(&row)) {
        p_lua_pushnil(L);
    } else {
        p_lua_pushlstring(L, out, (size_t)status_length(&row));
    }
    return 1;
}
static int lua_player_getup_diagnostic_status(lua_State *L) {
    if (!gd_enabled || !getup_ledger.configured || GetCurrentThreadId() != ui_thread) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[640];
    status_row row = status_begin(out, sizeof(out));
    status_text(&row, "schema", "1");
    status_text(&row, "contract", GD_CONTRACT);
    status_text(&row, "run", getup_ledger.run);
    status_text(&row, "epoch", "1");
    status_text(&row, "native_clients", "1");
    status_text(&row, "physical_slot", "1");
    status_u64(&row, "options", getup_session.options);
    status_u64(&row, "tick", stats.completed);
    status_u64(&row, "issued", stats.issued);
    status_u64(&row, "calls", gd_calls);
    status_u64(&row, "returns", gd_returns);
    status_u64(&row, "unwinds", gd_unwinds);
    status_u64(&row, "failures", gd_failures);
    status_uint(&row, "terminal_started", gd_terminal_started);
    status_uint(&row, "terminal_finished", gd_terminal_finished);
    status_uint(&row, "closed", gd_closed);
    status_uint(&row, "restored", gd_terminal_restored);
    status_uint(&row, "reason", stats.reason);
    status_text(&row, "stage", gd_stage);
    status_text(&row, "session_pass", "0");
    status_text(&row, "parity_checked", "0");
    status_text(&row, "independent_native_players", "0");
    status_text(&row, "completed_release", "0");
    if (!status_fits(&row)) {
        p_lua_pushnil(L);
    } else {
        p_lua_pushlstring(L, out, (size_t)status_length(&row));
    }
    return 1;
}
