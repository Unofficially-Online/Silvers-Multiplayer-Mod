/* Rotation import, Lua side: the gate methods that arm the Windows Euler import and read its rows.
 * They let a session script arm the import, ask whether it is ready, and log its counts and first refusal.
 * Methods: gate.portable_rotation_config, _ready, _status, _rejection_enable, and _rejection(row).
 * Turn on: the methods are always registered; no probe, overlay or tool calls them today.
 * Limits: rows are read under the import's lock; the rejection rows only after the stop.
 * History: docs/native/history/rotation_win_lua.md */

/* Entry points: gate methods (registered in core/gate.c), on the UI thread.
 *   portable_rotation_rejection_enable(0 | 1)   before the configuration: keep the first refusal's record
 *   portable_rotation_rejection(i)              after the stop: row 0 the record, 1..n its reads, n+1 the end
 *   portable_rotation_config(mode, descriptor, snapshot, contract)
 *                                               before the load: the four texts of the capability
 *   portable_rotation_ready()                   before the load: the grant to go on
 *   portable_rotation_status()                  any time: the import's status row */

/* ---- Arming the first-refusal record ---- */

/* Only the import's own methods arm it; the old portable configuration never does. */
static int lua_portable_rotation_rejection_enable(lua_State *L) {
    double value = p_lua_tonumber(L, 1);
    int ok = 0;
    if (value == 0 || value == 1) {
        ok = rotation_rejection_enable((unsigned)value);
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Rejection rows ---- */

/* The caller holds rotation_lock. Only copies the DLL owns are printed; no restore or identity getter runs
 * here. */
static int rotation_rejection_text(unsigned index, char *out, size_t capacity) {
    if (!rotation_stop || rotation_scope_open || rotation_load_open) {
        return 0;
    }
    const rotation_reject_entry *e = &rotation_reject_first;
    const rotation_reject_trace *t = &e->trace;
    status_row row = status_begin(out, capacity);
    if (index == 0) {
        status_text(&row, "schema", "x4-rotation-reject-v1");
        status_uint(&row, "enabled", rotation_reject_mode == 1);
        status_uint(&row, "present", e->present);
        status_text(&row, "readout_drained", "1");
        status_text(&row, "capture_scope", "failing_stage");
        status_text(&row, "context_scope", "predicate_only");
        status_uint(&row, "stage", e->stage);
        status_uint(&row, "predicate", e->predicate);
        status_uint(&row, "helper_known", e->helper_known);
        status_int(&row, "helper_result", e->helper_result);
        status_uint(&row, "operands_known", e->operands_known);
        status_hex64(&row, "actual", e->actual);
        status_hex64(&row, "expected", e->expected);
        status_u64(&row, "serial", e->serial);
        status_uint(&row, "role", e->role);
        status_uint(&row, "class", e->present ? e->class_id : 2);
        status_uint(&row, "accounted", e->accounted);
        status_uint(&row, "owner", e->owner);
        status_uint(&row, "thread", e->thread);
        status_uint(&row, "phase", e->phase);
        status_uint(&row, "scope_open", e->scope_open);
        status_uint(&row, "load_open", e->load_open);
        status_uint(&row, "primary_failure_at_entry", e->primary_failure);
        status_u64(&row, "selected0", e->selected[0]);
        status_u64(&row, "selected1", e->selected[1]);
        status_u64(&row, "load_calls", e->load_calls);
        status_u64(&row, "load_returns", e->load_returns);
        status_hex64(&row, "image_base", e->image_base);
        status_hex64(&row, "basis", e->basis);
        status_hex64(&row, "xml", e->xml);
        status_hex64(&row, "agent", e->agent);
        status_hex64(&row, "movement", e->movement);
        status_hex64(&row, "bank", e->bank);
        status_uint(&row, "records", t->records);
        status_uint(&row, "bytes", t->bytes);
        status_uint(&row, "truncated", t->truncated);
        status_uint(&row, "failed_reads", t->failed_reads);
        status_uint(&row, "attempted_reads", t->attempted_reads);
        status_uint(&row, "dropped_records", t->dropped_records);
    } else if (e->present && index <= t->records) {
        const rotation_reject_read *r = &t->reads[index - 1];
        char hex[ROTATION_REJECT_READ_MAX * 2 + 1];
        if (r->copied > ROTATION_REJECT_READ_MAX || r->offset > t->bytes ||
            r->copied > t->bytes - r->offset) {
            return 0;
        }
        static const char digits[] = "0123456789abcdef";
        for (unsigned i = 0; i < r->copied; i++) {
            unsigned b = t->data[r->offset + i];
            hex[i * 2] = digits[b >> 4];
            hex[i * 2 + 1] = digits[b & 15];
        }
        hex[r->copied * 2] = 0;
        status_text(&row, "schema", "x4-rotation-reject-read-v1");
        status_uint(&row, "index", index);
        status_hex64(&row, "address", r->address);
        status_u64(&row, "requested_bytes", r->requested);
        status_uint(&row, "copied_bytes", r->copied);
        status_uint(&row, "ok", r->ok);
        status_text(&row, "data", r->copied ? hex : "-");
    } else if (e->present && index == t->records + 1 && rotation_reject_done.present) {
        const rotation_reject_completion *c = &rotation_reject_done;
        char raw[17];
        if (c->return_valid) {
            snprintf(raw, sizeof raw, "%016llx", (unsigned long long)c->raw_return);
        } else {
            strcpy(raw, "-");
        }
        status_text(&row, "schema", "x4-rotation-reject-completion-v1");
        status_uint(&row, "return_valid", c->return_valid);
        status_text(&row, "raw_return", raw);
        status_uint(&row, "unwind", c->unwind);
        status_uint(&row, "primary_failure_after", c->primary_failure);
        status_uint(&row, "scope_open", c->scope_open);
        status_uint(&row, "load_open", c->load_open);
        status_u64(&row, "role0_returns", c->role_returns[0]);
        status_u64(&row, "role1_returns", c->role_returns[1]);
    }
    return status_end(&row);
}
static int lua_portable_rotation_rejection(lua_State *L) {
    double value = p_lua_tonumber(L, 1);
    char text[2048];
    int n = 0;
    if (value >= 0 && value <= ROTATION_REJECT_RECORDS + 1 && value == (unsigned)value) {
        AcquireSRWLockShared(&rotation_lock);
        n = rotation_rejection_text((unsigned)value, text, sizeof text);
        ReleaseSRWLockShared(&rotation_lock);
    }
    if (n) {
        p_lua_pushlstring(L, text, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Arming the import ---- */

static int lua_portable_rotation_config(lua_State *L) {
    size_t a = 0, b = 0, c = 0, d = 0;
    const char *mode = p_lua_tolstring(L, 1, &a), *descriptor = p_lua_tolstring(L, 2, &b);
    const char *snapshot = p_lua_tolstring(L, 3, &c), *contract = p_lua_tolstring(L, 4, &d);
    p_lua_pushnumber(L, rotation_native_config(mode, a, descriptor, b, snapshot, c, contract, d));
    return 1;
}
static int lua_portable_rotation_ready(lua_State *L) {
    AcquireSRWLockShared(&rotation_lock);
    rotation_identity now;
    int ready = GetCurrentThreadId() == ui_thread && rotation_configured && !rotation_is_stopped(NULL) &&
                boot_mode && !boot_phase && !stats.issued && rotation_phase == ROTATION_WAITING &&
                !rotation_load_calls && !rotation_load_open && !rotation_tail_calls &&
                rotation_identity_read(&now, 1) && rotation_same_host(&rotation_menu, &now, 1) &&
                rotation_patch_owned(&rotation_patches[0]) && rotation_patch_owned(&rotation_patches[1]);
    ReleaseSRWLockShared(&rotation_lock);
    p_lua_pushnumber(L, ready);
    return 1;
}

/* ---- Status row ---- */

static int lua_portable_rotation_status(lua_State *L) {
    /* After the stop this only reads: it adopts no new UI thread and grants nothing. */
    char text[2048];
    AcquireSRWLockShared(&rotation_lock);
    status_row row = status_begin(text, sizeof(text));
    status_text(&row, "schema", "x4-rotation-status-v2");
    status_text(&row, "mode", X4ROT_IMPORT_MODE);
    status_text(&row, "descriptor", X4ROT_IMPORT_DESCRIPTOR_SHA256);
    status_text(&row, "contract", X4ROT_IMPORT_CONTRACT_SHA256);
    status_text(&row, "snapshot", X4ROT_IMPORT_SNAPSHOT_SHA256);
    status_int(&row, "configured", rotation_configured);
    status_uint(&row, "phase", rotation_phase);
    status_int(&row, "stop", rotation_stop);
    status_int(&row, "failure", rotation_failure);
    status_u64(&row, "load_calls", rotation_load_calls);
    status_u64(&row, "load_returns", rotation_load_returns);
    status_u64(&row, "load_true", rotation_load_true);
    status_u64(&row, "load_false", rotation_load_false);
    status_u64(&row, "load_abnormal", rotation_load_abnormal);
    status_uint(&row, "load_open", rotation_load_open);
    status_u64(&row, "role0_calls", rotation_selected[0]);
    status_u64(&row, "role0_returns", rotation_role_returns[0]);
    status_u64(&row, "role0_euler", rotation_written[0]);
    status_u64(&row, "role1_calls", rotation_selected[1]);
    status_u64(&row, "role1_returns", rotation_role_returns[1]);
    status_u64(&row, "role1_euler", rotation_written[1]);
    status_u64(&row, "foreign", rotation_foreign);
    status_uint(&row, "open", rotation_scope_open);
    status_uint(&row, "owned", rotation_patches[0].owned | (rotation_patches[1].owned << 1));
    status_uint(&row, "restore_error", rotation_restore_error);
    status_uint(&row, "restored", rotation_native_restored());
    status_uint(&row, "complete", !rotation_failure && rotation_counts_complete());
    status_text(&row, "inputs", X4ROT_IMPORT_INPUTS_SHA256);
    status_u64(&row, "role0_nav_calls", rotation_class_calls[0][0]);
    status_u64(&row, "role0_nav_returns", rotation_class_returns[0][0]);
    status_u64(&row, "role0_nav_euler", rotation_class_written[0][0]);
    status_u64(&row, "role0_player_calls", rotation_class_calls[0][1]);
    status_u64(&row, "role0_player_returns", rotation_class_returns[0][1]);
    status_u64(&row, "role0_player_euler", rotation_class_written[0][1]);
    status_u64(&row, "role1_nav_calls", rotation_class_calls[1][0]);
    status_u64(&row, "role1_nav_returns", rotation_class_returns[1][0]);
    status_u64(&row, "role1_nav_euler", rotation_class_written[1][0]);
    status_u64(&row, "role1_player_calls", rotation_class_calls[1][1]);
    status_u64(&row, "role1_player_returns", rotation_class_returns[1][1]);
    status_u64(&row, "role1_player_euler", rotation_class_written[1][1]);
    status_uint(&row, "lifetimes", rotation_lifetime_count);
    status_uint(&row, "paired", rotation_paired);
    ReleaseSRWLockShared(&rotation_lock);
    if (!status_fits(&row)) {
        p_lua_pushnil(L);
        return 1;
    }
    p_lua_pushlstring(L, text, (size_t)status_length(&row));
    return 1;
}
