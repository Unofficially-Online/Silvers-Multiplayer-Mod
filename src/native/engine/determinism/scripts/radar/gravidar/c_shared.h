/* Gravidar, part: the variable only the kept C part (c_kept_hold.h) writes and tests read; it stays C's in
 * both builds (included by overlap.h in the C build, by rust.h in the Rust build). */

static CRITICAL_SECTION *gravidar_held; /* 'after': the worker lock held over the pathing pass (MoveWorker) */
