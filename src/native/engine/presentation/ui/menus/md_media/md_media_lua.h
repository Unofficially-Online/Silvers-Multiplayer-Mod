/* MD media, Lua surface: arming, the step's frame, a captured answer and the question, the status; and the
 * hooks of the UI's four Lua functions, whose entries jump here.
 * The probe arms presentation/ui/menus/md_media.h before the first tick and runs its frame once per step.
 * Turn on: native_gate_md_media (on in every session).
 * History: docs/native/history/md_media.md */

#ifndef X4MP_RUST_MD_MEDIA /* the C Lua methods; Rust: rust_lua.h */
static int lua_speech_line_picture(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() ? mdv_line_set(p_lua_tonumber(L, 1) == 1.0) : 0);
    return 1;
}

/* Entry points (UI thread).
 *   mdv_lua_priority, _start, _stop, _release   called by X4: GetNotificationPriority, StartCutscene,
 *                                 StopCutscene and ReleaseNotification jump here (any Lua state of the UI, on
 *                                 the frame thread). An argument that is not what the function wants reads as
 *                                 0 or NULL and goes to X4's own function, which says so.
 *   lua_md_media(1)               the probe, before the first tick; again after a UI reload; 1 armed
 *   lua_md_media_frame()          the probe, once per step in its frame; md_fullscreen's upkeep runs here too
 *   lua_md_media_answer(seq[,k]) 1 raised, 0 gone, -1 scope refused
 *   lua_md_media_actor(seq)       component ID of the person calling, as decimal text or empty
 *   lua_md_media_question([1])    newest question ID and owner, or zeros. Pass 1 for this monitor.
 *   lua_md_media_status()         the probe: the MD_MEDIA_STATUS row */
#else
#include "presentation/ui/menus/md_media/rust_lua.h"
#endif
#include "presentation/ui/menus/lua/md_media_ui_hooks.h" /* the UI's four hooks: C in both builds */
#ifndef X4MP_RUST_MD_MEDIA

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
static unsigned mdv_lua_sequence(lua_State *L) {
    const double seq = p_lua_tonumber(L, 1);
    return accept_ui() && seq >= 1.0 && seq <= 4294967295.0 && floor(seq) == seq ? (unsigned)seq : 0;
}
static int lua_md_media_answer(lua_State *L) {
    const unsigned seq = mdv_lua_sequence(L);
    const double slot = p_lua_tonumber(L, 2);
    const unsigned k = slot >= 2 && slot <= PILOT_SLOTS && floor(slot) == slot ? (unsigned)slot : 1u;
    p_lua_pushnumber(L, seq ? mdv_answer_as(seq, k) : 0);
    return 1;
}
static int lua_md_media_actor(lua_State *L) {
    const unsigned seq = mdv_lua_sequence(L);
    const uint64_t id = seq ? mdv_question_actor(seq) : 0;
    char text[24] = {0};
    if (id) {
        snprintf(text, sizeof(text), "%llu", (unsigned long long)id);
    }
    p_lua_pushlstring(L, text, strlen(text));
    return 1;
}
static int lua_md_media_question(lua_State *L) {
    unsigned owner = 0;
    const int here = p_lua_tonumber(L, 1) == 1.0;
    const int id = !accept_ui() ? 0 : here ? mdv_question_of(1, &owner) : mdv_question();
    if (id && !here) {
        (void)mdv_question_of(0, &owner);
    }
    p_lua_pushnumber(L, id);
    p_lua_pushnumber(L, (double)owner);
    return 2;
}
static int lua_md_media_status(lua_State *L) {
    char out[1600];
    out[0] = 0;
    int n = srow_done("md_media_status", out, sizeof(out), mdv_status(out, sizeof(out)));
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/menus/md_media/rust_check.h"
#endif
#endif
