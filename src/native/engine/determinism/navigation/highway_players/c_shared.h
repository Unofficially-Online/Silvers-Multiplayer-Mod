/* Highway players, part: what only the kept C part (c_kept.h) writes and the tests read; it stays C's in
 * both builds (included by highway_players.h in the C build, by rust.h in the Rust build). */

static const char *hwp_why = "-";
static unsigned char *hwp_page;
static unsigned char hwp_patched[HWP_SITES][5];
