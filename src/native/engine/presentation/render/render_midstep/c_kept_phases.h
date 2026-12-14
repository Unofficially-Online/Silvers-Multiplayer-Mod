/* Render midstep, kept C part: the stride phases' periods and display units (core/gate.c's QPC rescale
 * writes them). */

static int64_t rmid_period_ph[RMID_PHASES], rmid_unit_ph[RMID_PHASES]; /* main thread */
static volatile LONG64 rmid_period_cur; /* the running step's own phase's period (0: the mean) */
