/* Speech local, C-owned while the module moves to Rust: the catch-up test, which C initialises with the
 * join's own function (input_feedback calls it too). */

static int join_catching_up(void);
static int (*spl_catching_up)(void) = join_catching_up; /* tests replace it */
