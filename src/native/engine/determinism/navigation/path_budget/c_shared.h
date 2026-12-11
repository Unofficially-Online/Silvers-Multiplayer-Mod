/* Path budget, part: the armed N and the installed flag, which path_parallel (its tentative definitions in
 * state.h, walk.h, install.h), gate.c, the hot join and the tests use by name: they stay C's in both builds
 * (included by path_budget.h in the C build, by rust.h in the Rust build): every reader sees ONE variable. */

/* Set on the UI thread at arm and restore. */
static unsigned pbud_n;
static int pbud_installed;
