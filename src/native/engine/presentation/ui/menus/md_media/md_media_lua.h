/* MD media, Lua surface: arming, the step's frame, a captured answer and the question, the status; and the
 * hooks of the UI's four Lua functions, whose entries jump here.
 * The probe arms presentation/ui/menus/md_media.h before the first tick and runs its frame once per step.
 * Turn on: native_gate_md_media (on in every session).
 * History: docs/native/history/md_media.md */

/* Entry points (UI thread).
 *   mdv_lua_priority, _start, _stop, _release   called by X4: GetNotificationPriority, StartCutscene,
 *                                 StopCutscene and ReleaseNotification jump here (any Lua state of the UI, on
 *                                 the frame thread). An argument that is not what the function wants reads as
 *                                 0 or NULL and goes to X4's own function, which says so.
 *   lua_md_media(1)               the probe, before the first tick; again after a UI reload; 1 armed
 *   lua_md_media_frame()          the probe, once per step in its frame; md_fullscreen's upkeep runs here too
 *   lua_md_media_answer(seq)      tools/dev/native_gate_ui_replay_core.lua: the apply of a captured answer, 1
 *                                 raised, 0 gone
 *   lua_md_media_question()       the replay core and the bots: the interaction ID of the live notification
 *                                 that asks something on this client, 0 none (the scripted tests' click)
 *   lua_md_media_status()         the probe: the MD_MEDIA_STATUS row */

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

/* ---- Lua bindings ---- */

static int lua_md_media(lua_State *L) {
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && p_lua_touserdata && accept_ui() && mdv_arm());
    return 1;
}
static int lua_md_media_frame(lua_State *L) {
    int n = 0;
    if (accept_ui()) {
        n = mdv_frame();
        (void)mfs_frame();
    } /* presentation/ui/menus/md_fullscreen.h installs and keeps its table here too */
    p_lua_pushnumber(L, n);
    return 1;
}
static int lua_md_media_answer(lua_State *L) {
    const double seq = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && seq >= 1.0 && seq <= 4294967295.0 && floor(seq) == seq
                                ? mdv_answer((unsigned)seq)
                                : 0);
    return 1;
}
static int lua_md_media_question(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() ? mdv_question() : 0);
    return 1;
}
static int lua_md_media_status(lua_State *L) {
    char out[1600];
    out[0] = 0;
    int n = srow_done("md_media_status", out, sizeof(out), mdv_status(out, sizeof(out)));
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
