/* Pilot eye, part kept in C in both builds: the stock vtable of X4's first-person controller, set by
 * pilot_present's arming (a `void **`, which the Rust state cannot spell; the tests and pilot_present's
 * foot part read it). */

static void **peye_fpc_stock; /* the stock vtable */
