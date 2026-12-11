/* Spline flight, part: the spline phase's flag, which determinism/flight/spline_phase.h (its own tentative
 * definition), the spline calculator watch and the tests use by name: it stays C's in both builds
 * (included by spline.h in the C build, by rust.h in the Rust build): every reader sees ONE variable.
 * Set by determinism/flight/spline_phase.h: under the spline phase no update waits. */
static int scw_phase_on;
