/* Flight, part: the Steering update's observer, which diagnostics/traces/fit_trace_win.h sets and clears by
 * name: it stays C's in both builds (included by flight.h in the C build, by rust.h in the Rust build), so
 * every reader sees ONE variable. A diagnostic's view of every Steering update (native_gate_fit_rows): before
 * and after. */
static void (*flight_step_observer)(void *self, void *slot, unsigned after, unsigned char cheap);
