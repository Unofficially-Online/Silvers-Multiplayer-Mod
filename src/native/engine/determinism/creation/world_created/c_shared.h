/* World created, part (both builds): two variables that stay C while the module is Rust, because neighbours
 * have struct fields of the same names (session/join's join_gate_rec.created_live, join_rx.created_failures),
 * which the Rust build's `#define name (*getter())` would rewrite. The Rust publishes the live table's
 * address into created_live and counts failures here, through imports. */

static created_live_t *created_live;
static volatile LONG64 created_failures;
