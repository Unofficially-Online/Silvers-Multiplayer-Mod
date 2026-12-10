/* Pilot attack, shared C part of the own companies (C in both builds: at its place in pilot_attack.h, at the
 * end of the Rust build's rust.h): the tests' player faction cell (a function answering a pointer to a
 * volatile, which the shell cannot spell). The Rust module calls it through an import. */

static void *volatile *(*patk_true_cell_test)(void); /* tests: X4's player faction */
