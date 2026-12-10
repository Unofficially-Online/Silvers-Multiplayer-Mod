/* Periodic save, kept C part: the engine's checks and X4's save call (join's pins, X4's countdown,
 * IsSavingPossible). It stays C while the core has no such Windows call (CORE-REQUESTS.md "session lane,
 * session/periodic_save"). The C module includes this file at its old spot; with the module in Rust
 * periodic_save/c_kept.h includes it and the code reaches the Rust state by its C names. */

/* The engine's side of the boundary; tests put their own in. */
static int psave_checks_native(char *why, size_t capacity) {
    if (!join_pins_check(why, capacity)) {
        return 0;
    }
    if (*(volatile int *)(X4P(JOIN_SAVE_COUNTDOWN))) {
        snprintf(why, capacity, "engine_save_pending");
        return 0;
    }
    /* X4's answer is a code (1 = yes); 8 = an animation camera on X4's player (a sit-down or stand-up still playing), 5 no
     * player, 6/7 another save or load running, 9 a cutscene, 10 a conversation: kept in the row as is_saving_possible_<code>. */
    {
        const unsigned possible =
                (unsigned)((join_possible_fn)(X4P(JOIN_SAVE_POSSIBLE)))(X4P(JOIN_SAVE_GAME), 0);
        if (possible != 1u) {
            snprintf(why, capacity, "is_saving_possible_%u", possible);
            return 0;
        }
    }
    if (*(volatile unsigned char *)(X4P(JOIN_SAVE_MODIFIED))) {
        *(volatile unsigned char *)(X4P(JOIN_SAVE_MODIFIED)) = 0; /* as the join save */
    }
    return 1;
}
static int psave_save_native(const char *file, const char *title) {
    return join_save_with_tls(file, title, psave.mw_tls);
}
