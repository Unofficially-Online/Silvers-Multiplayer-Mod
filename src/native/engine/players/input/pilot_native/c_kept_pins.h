/* Pilot native, part: kept C in both builds, at the place of the statics they were: the first failing pin
 * of any table (written and read by the other modules' pin checks and their tests), whether stock mode's own
 * pins held (tests reset it) and why the arming refused (about 25 modules' arming write it).
 * Rust: pins_verify.rs. */

/* The first pin that failed in the table that refused (any stock piloting table). */
static unsigned pin_failed_rva;
/* Stock mode's own pins: 0 not checked yet, 1 held, -1 failed. */
static int pstk_pins_checked;
/* Why gate.pilot_stock or a pin table refused (pstk_arm_refuse). */
static char pstk_arm_why[48] = "-";
