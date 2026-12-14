/* FP environment state shared with gate, worker visits and C tests. */

static int fpenv_mode, fpenv_installed, fpenv_restored;
static unsigned fpenv_ui_before, fpenv_threads, fpenv_set_at_arm, fpenv_mismatch_at_arm, fpenv_record_count;
static fpenv_record fpenv_records[FPENV_MAX_RECORDS];
static uint64_t fpenv_last_sample;
static volatile LONG64 fpenv_repairs_ui, fpenv_repairs_worker, fpenv_started, fpenv_samples, fpenv_failures;
static unsigned fpenv_values[8], fpenv_counts[8], fpenv_value_kinds;
static const char *fpenv_stage = "idle";
