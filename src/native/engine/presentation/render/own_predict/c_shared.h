/* Own predict, part: the state every part shares. With the module in Rust the Rust state owns it (the kept
 * parts and the neighbours reach it by its C names through rust.h) except the histogram edges and the open
 * swaps' X4 words, which stay here. Included by the umbrella after types.h. */

/* ---- State ---- */

/* The status row's histogram edges (m). */
static const double opred_pos_edges[OPRED_BUCKETS - 1] = {0.01, 0.03, 0.1, 0.3, 1.0, 3.0, 10.0};
#ifndef X4MP_RUST_OWN_PREDICT
/* Per slot: the frame thread writes in slot 6; slot 10 on the same thread reads. */
static opred_slot opred_slots[PILOT_SLOTS];
/* Arming and the frame: the frame thread; read everywhere. */
static int opred_mode, opred_armed, opred_others;
static unsigned opred_cap, opred_tau_ms, opred_horizon;
static uint64_t opred_frames, opred_last_tick;
static const char *opred_stage = "off";
static volatile LONG64 opred_failures;
/* The render-frames join: the display time of this slot 10 relative to the step, in steps. */
static double (*opred_display_offset)(void);
/* The throttle join (presentation/render/own_throttle.h): the own slot's smoothed throttle at tick+1..tick+h
 * from its pending records (the setpoint by X4's rules), h when that covers every throttle input of the
 * horizon, else 0 (the command model's own). */
static unsigned (*opred_throttle_path)(unsigned slot, uint64_t tick, unsigned h, double *path);
/* The solver join (determinism/flight/own_solver.h 'present'): the own ship's poses at tick+1..tick+steps by
 * X4's own flight on a private copy, with the commands u[0..steps-1]; at, rates: the ship's pose and body
 * rates at tick; again: tick is the step before this one, continued (what was drawn then). */
static int (*opred_solver_path)(uint64_t tick, unsigned steps, const double u_now[OPRED_CHANNELS],
                                const double (*u)[OPRED_CHANNELS], const predict_pose *at,
                                const double rates[OPRED_AXES], int again, predict_pose *path);
static uint64_t opred_solver_drawn, opred_solver_switches;
/* Slot 10: the entries swapped in this call (MoveWorker only). */
static __attribute__((aligned(16))) float opred_blocks[PILOT_SLOTS][32];
#endif
static unsigned char *volatile *opred_open_at[PILOT_SLOTS];
#ifndef X4MP_RUST_OWN_PREDICT
static unsigned char *opred_open_saved[PILOT_SLOTS], *opred_open_object[PILOT_SLOTS];
static int opred_open;
static uint64_t opred_present_catchup; /* present calls skipped while this client is a joiner catching up */
static uint64_t opred_present_calls, opred_present_applied, opred_present_restored, opred_present_lost,
        opred_present_refused, opred_present_stale, opred_present_previous, opred_present_thread;
/* The camera's view bank follows the presented own ship (presentation/render/render_display.h,
 * rdisp_follow_enter): bank written and put back, eye put back (render-only frames), skipped because stage
 * 2/3 wrote the bank, swapped ship not in the camera's chain, parent differs, no table, view blocks cached
 * before slot 10. */
static uint64_t opred_follow_written, opred_follow_restored, opred_follow_eye, opred_follow_rdisp,
        opred_follow_outside, opred_follow_parent, opred_follow_table, opred_follow_cached,
        opred_follow_replaced; /* replaced: X4 made the bank anew in the call */
#endif
/* The camera bank's layout pins (presentation/render/render_display.h): present and swap follow with the
 * bank. */
static int rdisp_pins(void);

static int opred_suit_vtable(const unsigned char *object) {
    void *vtable = NULL;
    return object && pnat_base && read_local(object, &vtable, 8) &&
           vtable == (void *)(X4B(pnat_base, X4_RVA_SPACE_SUIT_SPACESUIT_VTABLE));
}
static int (*opred_suit_of)(const unsigned char *object) = opred_suit_vtable;   /* a test's stand-in */
