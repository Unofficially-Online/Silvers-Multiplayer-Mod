/* Traffic rows, part: arrival callback and count. */

static tq_arrive_fn tq_arrive_native; /* tests only */
static volatile LONG64 tq_arrive_count;
