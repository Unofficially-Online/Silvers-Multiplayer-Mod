/* Shared display pace state. Keep one instance for C and Rust. */

static volatile LONG64
        rpace_late[RPACE_KINDS]; /* counter units; written by the main thread, read on the MoveWorker */
static uint64_t rpace_late_n[RPACE_KINDS];
static rpace_item rpace_queue[RPACE_QUEUE];
static unsigned rpace_head, rpace_count;
static SRWLOCK rpace_lock = SRWLOCK_INIT;
static double rpace_last_d;
static int64_t rpace_last_p;
static int rpace_have_last;
static uint64_t rpace_dropped, rpace_unpaired, rpace_gaps, rpace_overflow;
static rpace_stat rpace_all, rpace_win;
