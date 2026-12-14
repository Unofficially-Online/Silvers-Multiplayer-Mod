/* NPC provenance, Lua functions: gate.npc_provenance(0) answers how many NPC_PROVENANCE rows wait and
 * npc_provenance(n) reads row n (UI thread). gate.npc_trigger_clear() empties them.
 * Module: determinism/scripts/npc/npc_provenance.h. */

#ifndef X4MP_RUST_NPC_PROVENANCE /* the C Lua methods; Rust: rust_lua.h */
static int lua_npc_provenance(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, npc_provenance_count);
        return 1;
    }
    if (ordinal > npc_provenance_count) {
        p_lua_pushnil(L);
        return 1;
    }
    npc_provenance_sample *s = &npc_provenance_samples[(unsigned)ordinal - 1];
    char out[8192];
    const char *event = s->event == 0x580   ? "object_signalled"
                        : s->event == 0x637 ? "cue_signalled"
                                            : "unresolved";
    const char *time = s->state == 2 && s->pending == 2   ? "action_block_time"
                       : s->state == 1 && s->pending == 1 ? "waiting_time"
                                                          : "state_time";
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "trigger", s->trigger);
    status_uint(&row, "flags", s->flags);
    status_uint(&row, "depth", s->depth);
    status_key(&row, "cue");
    status_append_u64(&row, s->cue.token);
    status_append_text(&row, ":");
    status_append_text(&row, s->cue.name);
    status_key(&row, "state");
    status_append_uint(&row, s->state);
    status_append_text(&row, "/");
    status_append_uint(&row, s->pending);
    status_uint(&row, "block", s->block);
    status_hex64(&row, "time", s->time);
    status_text(&row, "time_role", time);
    status_hex(&row, "event", s->event);
    status_text(&row, "event_name", event);
    const char *links[] = {"parent", "template", "root", "namespace"};
    for (unsigned i = 0; i < 4; i++) {
        status_key(&row, links[i]);
        status_append_u64(&row, s->links[i].token);
        status_append_text(&row, ":");
        status_append_text(&row, s->links[i].name);
    }
    status_key(&row, "ancestry");
    if (!s->ancestry_count) {
        status_append_text(&row, "none");
    }
    for (unsigned i = 0; i < s->ancestry_count; i++) {
        status_append_text(&row, i ? "," : "");
        status_append_u64(&row, s->ancestry[i].token);
        status_append_text(&row, ":");
        status_append_text(&row, s->ancestry[i].name);
    }
    status_key(&row, "values");
    for (unsigned i = 0; i < 4; i++) {
        status_append_text(&row, i ? "," : "");
        status_append_hex(&row, s->values[i].tag);
        status_append_text(&row, ":");
        status_append_uint(&row, s->values[i].kind);
        status_append_text(&row, ":");
        status_append_hex64(&row, s->values[i].value);
    }
    status_uint(&row, "owner_kind", s->owner_kind);
    status_uint(&row, "owner_status", s->owner_status);
    status_key(&row, "owner");
    status_append_u64(&row, s->owner.token);
    status_append_text(&row, ":");
    status_append_text(&row, s->owner.name);
    status_hex64(&row, "owner_saved", s->owner_saved);
    status_u64(&row, "owner_pc", s->owner_pc);
    status_hex_u64(&row, "owner_type", s->owner_type);
    status_hex_u64(&row, "owner_action", s->owner_action);
    status_hex_u64(&row, "owner_caller", s->owner_caller);
    status_hex_u64(&row, "owner_caller_raw", s->owner_caller_raw);
    status_uint(&row, "owner_caller_source", s->owner_caller_source);
    if (!status_fits(&row)) {
        npc_provenance_failure();
        p_lua_pushnil(L);
        return 1;
    }
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/npc/npc_provenance/rust_check.h"
#endif
#else
#include "determinism/scripts/npc/npc_provenance/rust_lua.h"
#endif
