/* Pilot inputs, part: joining inside the window: the control state noted for the rows, and the
 * joiner's resume (players/slots/pilot_join.h). */

/* The join save's tick T (the body guard takes the bodies off in T's pass,
 * players/on_foot/pilot_foot_body.h), and X4's control state at T's pass, on the session and at a joiner's
 * first pass, for the status rows. */
#ifndef X4MP_RUST_PILOT_INPUTS /* Rust: state.rs */
static uint64_t pjoin_park_tick, pjoin_last_park;
static volatile LONG64 pjoin_parks;
static char pjoin_controls[192];
/* The joiner's resume (players/slots/pilot_join.h), armed by gate.pilot_join_in_window(1): pending from the
 * first pass inside the window until it ran once, after the slots' resolve. */
static int pjoin_in_window_diag, pjoin_resume_pending, pjoin_resume_done;
/* native_gate_join_slotk_quats (experiment): slot k also takes the three double quaternions. */
static int pjoin_slotk_quats;
/* native_gate_join_slotk_words (experiment): which slot-1-only word groups slot k takes. */
static unsigned pjoin_slotk_mask;
#endif
#ifndef X4MP_RUST_PILOT_INPUTS /* only this module's C calls it before players/slots/pilot_join.h */
static int pjoin_resume(uint64_t tick, unsigned char *controller);
#endif
/* X4's control state at this pass, for the status row (join_controls=). */
#ifndef X4MP_RUST_PILOT_INPUTS /* Rust: controls_apply.rs */
static void pjoin_note_controls(const char *side, uint64_t tick, uint32_t *counter,
                                const unsigned char *contexts, const unsigned char *flight,
                                unsigned char (*authority)(void *), void *controller) {
    uint32_t count = 0xffffffffu;
    unsigned char requested = 0xff, control = 0xff;
    int auth = -1;
    (void)read_local(counter, &count, 4);
    (void)read_local(contexts, &requested, 1);
    (void)read_local(flight, &control, 1);
    if (authority && controller) {
        auth = authority(controller) != 0;
    }
    snprintf(pjoin_controls, sizeof(pjoin_controls),
             "%s:%llu:count=%u:requested=%u:flight=%u:authority=%d:owned=%d:controller=%d", side,
             (unsigned long long)tick, count, requested, control, auth, pilot_controls_owned,
             controller != NULL);
}
#endif
