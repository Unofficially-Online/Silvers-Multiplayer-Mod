/* Mission owners, part: the variable C neighbours read before this module is included (ui_missions,
 * ui_replay and ui_build read mpp_armed; ui_missions.h and ui_replay/state.h declare it ahead). It stays C's
 * in both builds; the Rust module reaches it by imports. Variables only. */

static int mpp_armed;
