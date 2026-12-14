/* MD media, kept C part: the hooks of the UI's four Lua functions (raw Lua ABI; they call the trampolines).
 * C in both builds: md_media/md_media_lua.h includes it outside its Rust switch (CORE-REQUESTS.md). */

/* ---- The UI's four functions ---- */

static int mdv_lua_id(lua_State *L, int index) {
    const double v = p_lua_tonumber(L, index);
    return isfinite(v) && v >= 1.0 && v < 2147483648.0 && floor(v) == v ? (int)v : 0;
}
static int
mdv_lua_priority(lua_State *L) { /* GetNotificationPriority(id): nothing for another player's notification */
    if (mdv_live()) {
        const int id = mdv_lua_id(L, 1);
        if (id && (mdv_ui_note(id, 0) & 2)) {
            return 0;
        }
    }
    return mdv_ui_original[0](L);
}
static int
mdv_lua_start(lua_State *L) { /* StartCutscene(descriptor, target[, interrupt]): ours runs already */
    if (mdv_live() && p_lua_touserdata) {
        const int id = mdv_ui_cutscene(p_lua_touserdata(L, 1));
        if (id > 0) {
            p_lua_pushnumber(L, (double)id);
            return 1;
        }
        if (!id) {
            return 0;
        }
    }
    return mdv_ui_original[1](L);
}
static int mdv_lua_stop(lua_State *L) { /* StopCutscene(id): the simulation ends ours */
    if (mdv_live()) {
        const int id = mdv_lua_id(L, 1);
        if (id && mdv_ui_keep(id)) {
            return 0;
        }
    }
    return mdv_ui_original[2](L);
}
static int mdv_lua_release(lua_State *L) { /* ReleaseNotification(id): the simulation removes ours */
    if (mdv_live()) {
        const int id = mdv_lua_id(L, 1);
        if (id && (mdv_ui_note(id, 1) & 1)) {
            return 0;
        }
    }
    return mdv_ui_original[3](L);
}
