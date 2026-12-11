/* Nested action, part: the installation state, which npc_rng (its install checks the word), gate.c and the
 * tests use by name: it stays C's in both builds (included by nested_action.h in the C build, by rust.h in
 * the Rust build): every reader sees ONE variable. The words are 16 bytes (one compare-and-swap). */

static int nested_action_installed, nested_action_restored;
static unsigned __int128 nested_action_original, nested_action_patched;
