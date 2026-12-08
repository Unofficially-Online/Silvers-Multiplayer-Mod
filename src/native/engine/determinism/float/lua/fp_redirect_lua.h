/* FP redirect Lua methods: the probe's calls that arm and read the fp redirect, its solver, its drone factors
 * and the attack capture.
 * One file for both gates, so the Windows and Linux probes call the same methods with the same checks.
 * Use it through tools/dev/native_gate_probe.lua; nothing here acts on the game by itself.
 * Turn on: native_gate_fp_redirect = 'shadow', 'writer', 'redirect'; 'redirect' in mixed Windows/Linux play.
 * Limits: status and rows answer only on the UI thread; arming works only before the first admitted frame.
 * History: docs/native/history/fp_redirect_lua.md */

/* Entry points: the probe's methods (tools/dev/native_gate_probe.lua), on the UI thread.
 *   fp_redirect(mode, ticks)         at the arm: rows in ticks 1..ticks (0 = the default 3, at most 600)
 *   fp_redirect_watch(id)            at the arm, before fp_redirect: a saved ID whose calls give rows
 *   fp_redirect_solver(mode)         at the arm, after fp_redirect: 'shadow' | 'redirect'
 *   fp_redirect_drones(mode)         at the arm, after fp_redirect: the same words as the solver's
 *   fp_redirect_status(), _row(i)    any tick: the status row; the i-th FP_REDIRECT_ROW
 *   fp_attack(first, last)           at the arm, after fp_redirect: the attack capture in ticks first..last
 *   fp_attack_watch(id)              at the arm, before fp_attack
 *   fp_attack_status(), _row(i)      any tick: its status row; the i-th FP_ATTACK_ROW, nil until complete
 * Included by core/gate.c, where fr_status is fr_status_win, and by linux/gate_fp_redirect.h. */

/* ---- FP redirect ---- */

/* fp_redirect(mode, ticks): mode 'shadow', 'writer' or 'redirect'. */
static int lua_fp_redirect(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    double ticks = p_lua_tonumber(L, 2);
    if (ticks == 0) {
        ticks = 3;
    }
    p_lua_pushnumber(L, isfinite(ticks) && ticks >= 1 && ticks <= 600 && floor(ticks) == ticks &&
                                fr_arm(fr_lua_mode(mode, length), (uint64_t)ticks));
    return 1;
}
/* fp_redirect_watch(id): a saved ID (16 hex digits) whose calls give rows; before fp_redirect. */
static int lua_fp_redirect_watch(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    uint64_t id = 0;
    int ok = text && length == 16;
    for (size_t i = 0; ok && i < 16; i++) {
        const char c = text[i];
        ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        id = id * 16 + (uint64_t)(c <= '9' ? c - '0' : c - 'a' + 10);
    }
    p_lua_pushnumber(L, ok && fr_watch(id));
    return 1;
}
/* fp_redirect_solver(mode): with the step chain armed, its entry hook routes the solver here. */
static int lua_fp_redirect_solver(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L, fsp_arm(fsp_lua_mode(mode, length)));
    return 1;
}
/* fp_redirect_drones(mode): the solver's parser serves, so the two mode enums must stay equal. */
_Static_assert((int)FDR_SHADOW == (int)FSP_SHADOW && (int)FDR_REDIRECT == (int)FSP_REDIRECT,
               "one mode parser");
static int lua_fp_redirect_drones(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    p_lua_pushnumber(L, fdr_arm(fsp_lua_mode(mode, length)));
    return 1;
}
static int lua_fp_redirect_status(lua_State *L) {
    char out[2048];
    int n = accept_ui() ? fr_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_fp_redirect_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[2048];
    int n = 0; /* a params row with its writer fields is about 1,100 characters */
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = fr_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Attack capture (determinism/float/fp_attack.h) ---- */

static int lua_fp_attack(lua_State *L) {
    const double first = p_lua_tonumber(L, 1), last = p_lua_tonumber(L, 2);
    const int ok = isfinite(first) && isfinite(last) && first >= 1 && last >= first && last < 1e9 &&
                   floor(first) == first && floor(last) == last;
    p_lua_pushnumber(L, ok && fa_arm((uint64_t)first, (uint64_t)last));
    return 1;
}
static int lua_fp_attack_watch(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    uint64_t id = 0;
    int ok = text && length == 16;
    for (size_t i = 0; ok && i < 16; i++) {
        const char c = text[i];
        ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        id = id * 16 + (uint64_t)(c <= '9' ? c - '0' : c - 'a' + 10);
    }
    p_lua_pushnumber(L, ok && fa_watch(id));
    return 1;
}
static int lua_fp_attack_status(lua_State *L) {
    char out[1024];
    int n = accept_ui() ? fa_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_fp_attack_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[2048];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = fa_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
