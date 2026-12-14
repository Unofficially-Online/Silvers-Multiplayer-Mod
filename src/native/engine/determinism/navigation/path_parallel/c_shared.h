/* Parallel pathing, part: the variables and prototypes of other pathing modules that path_parallel reads and
 * writes by name (path_budget, path_pass, path_stamp): they stay C's in both builds, so every reader sees ONE
 * variable (included by state.h in the C build, by rust.h in the Rust build). */

/* ---- Other pathing modules' state (this file is included first) ---- */

/* determinism/navigation/path_budget.h: tentative definitions. */
static unsigned pbud_n;
static int pbud_installed; /* determinism/navigation/path_budget.h */
/* determinism/navigation/path_pass.h (native_gate_path_pass): RunPass's own walks in this pass's stages.
 * ppass_manager: not NULL while the pass being run is that module's, under the manager's write lock. */
static unsigned char *ppass_manager;
static uint64_t ppass_tail_us, ppass_sum_tail_us;
static void ppass_agent(ppar_task *k);
static int ppass_stage_enter(uint64_t *saved);
static void ppass_stage_leave(uint64_t saved);
static int ppass_keyed(int fault);
static int ppass_tail_range(uint32_t lo, uint32_t hi);
static void ppass_upgrade(unsigned char *l);
static int ppass_owned(void);
/* determinism/navigation/path_stamp.h (NULL: not armed): set once a pass's batches are laid out. */
static HANDLE ppar_lists_event;
