/* Player navigation upkeep, kept C part (included by nav_player.h in the C build and by rust.h in the Rust
 * build): the hook X4 calls through the controller's entry (the TEB read stays out of the caller) and the
 * entry check. The hook calls nav_player_run by its C name. RESHAPE CORE-REQUESTS: nav_player. */

/* noinline keeps the TEB read out of the caller. */
static __attribute__((noinline)) void nav_player_move(void *self, double time) {
    nav_player_run(nav_player_original_override ? nav_player_original_override
                                                : (nav_player_fn)(X4P(NAV_PLAYER_MOVE)),
                   self, time, actor_all_tls_rng());
}

/* ---- Arm, check, restore ---- */

static void nav_player_move(void *self, double time);
static int nav_player_owned(void) {
    return !nav_player_installed || *(void *volatile *)(X4P(NAV_PLAYER_ENTRY)) == (void *)nav_player_move;
}
