/* Pilot bomb, shared C part (C in both builds: at its place in pilot_bomb.h, at the top of the Rust build's
 * rust.h): the arming state and X4's Move, written by the kept C part, read by the Rust through imports. */

static int pbomb_armed, pbomb_failed;
static const char *pbomb_why = "-", *pbomb_check_why = "-";
static pbomb_move_fn pbomb_original;
