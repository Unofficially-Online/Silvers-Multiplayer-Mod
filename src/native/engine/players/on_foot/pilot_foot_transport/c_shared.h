/* Pinned callbacks are also replaceable by the synthetic carry test. */
typedef struct {
    pftr_effect_fn deactivate, unlock;
} pftr_callbacks;
static pftr_callbacks *pftr_ending(void) {
    static pftr_callbacks effects;
    return &effects;
}
#define pftr_deactivate (pftr_ending()->deactivate)
#define pftr_unlock (pftr_ending()->unlock)
static int uics_transporter_rest(unsigned char *player, unsigned char *component, unsigned char *connection);
static unsigned uics_transporter_rest_all(unsigned char *from, unsigned char *source, unsigned char *to,
                                          unsigned char *target);
static int pftr_effects_bind(void) {
    if (!hash_ok(X4B(image, PFTR_END_CALLS), PFTR_END_CALLS_SIZE, PFTR_END_CALLS_SHA) ||
        !hash_ok(X4B(image, PFTR_DEACTIVATE), PFTR_DEACTIVATE_SIZE, PFTR_DEACTIVATE_SHA) ||
        !hash_ok(X4B(image, PFTR_UNLOCK), PFTR_UNLOCK_SIZE, PFTR_UNLOCK_SHA)) {
        return 0;
    }
    pftr_deactivate = (pftr_effect_fn)(X4B(image, PFTR_DEACTIVATE));
    pftr_unlock = (pftr_effect_fn)(X4B(image, PFTR_UNLOCK));
    return 1;
}
