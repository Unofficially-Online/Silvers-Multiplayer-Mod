/* Pilot foot doors, part: what the C tests read of it in both builds: the presence test's first instruction as
 * X4 has it (the Rust module reads it through an import). */

static const unsigned char pfdoor_head[5] = {0x48, 0x89, 0x4c, 0x24, 0x08}; /* mov [rsp+8],rcx */

static pflock_refresh_fn pflock_native; /* X4's refresh at the arming, a test's */
static unsigned char pflock_patched[5];
static unsigned char *pflock_truth(void) {
    return pslot_p1;
}
static unsigned char *(*pflock_truth_of)(void) =
        pflock_truth; /* X4's own player (a test may stand in its own) */
static SRWLOCK pflock_lock = SRWLOCK_INIT;
