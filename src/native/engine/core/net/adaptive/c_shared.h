/* Adaptive, kept C part: the variables C neighbours declare and use before this module is included
 * (players/input/pilot_early.h, presentation/render/render_frames/admit.h and config.h, the navigation and
 * pilot input replays): C-owned while the module is Rust, which reaches them as imports. Included by
 * core/net/adaptive.h at this spot, and by adaptive/rust.h. */
static int wire_adaptive; /* gate.lookahead_adaptive(kmax): protocol 5 */
static uint64_t adapt_source;
int adapt_source_set; /* the last taken permit's proposal tick (s.inputs_tick) */
static uint64_t adapt_ready; /* permits taken without waiting */
/* Journal replay (test only: X4LAN_REPLAY_INPUTS=1, read once at configure; the relay's --replay-journal):
 * the own slot carries the recorded player's proposal, so the own-slot comparison is skipped and counted. */
static int adapt_replay;
