/* World wait, part: the installation state, which ai_wait_rng (its kept C part ai_wait_install writes it
 * under the lock), gate.c and the tests use by name: it stays C's in both builds (included by world_wait.h
 * in the C build, by rust.h in the Rust build): every reader sees ONE variable. */

static unsigned world_wait_installed;
static int world_wait_restoring;
static SRWLOCK world_wait_lock = SRWLOCK_INIT;
static uint64_t world_wait_original, world_wait_patched;
