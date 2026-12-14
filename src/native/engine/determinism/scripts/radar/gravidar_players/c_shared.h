/* Gravidar players, part: the kept C part's page and the two sites' bytes; they stay C's in both builds
 * (included by gravidar_players.h in the C build, by rust.h in the Rust build). */

static unsigned char *gplay_page, gplay_original[2][GPLAY_TURN_SIZE], gplay_patched[2][GPLAY_TURN_SIZE];
