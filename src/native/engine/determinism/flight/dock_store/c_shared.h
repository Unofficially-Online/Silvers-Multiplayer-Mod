/* Dock store, C-shared: the test hooks the tests set (X4's answer, the players, the walking controllers);
 * C-owned while the module is Rust. */

/* Test hooks: X4's answer, the players and the walking controllers. */
static dks_may_fn dks_may_test; /* tests: X4's answer */
static unsigned char *(*dks_player_test)(unsigned k), *(*dks_fpc_test)(unsigned k);
