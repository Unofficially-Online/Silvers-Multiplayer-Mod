/* Traffic rows, part: queue callbacks and counters. */

static tq_sim_fn tq_sim_native;
static tq_check_fn tq_check_native;
static tq_late_fn tq_late_native; /* tests only */
static volatile LONG64 tq_early_count, tq_late_count, tq_sim_count, tq_outside_count;
