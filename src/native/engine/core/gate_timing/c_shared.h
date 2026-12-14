/* Counters written by the frame and reader paths in both builds. */

/* ---- Counters (the gate's main thread writes them in gate_tick_body) ---- */

/* The last frame's parts and their sums, in microseconds; pre covers created and join. */
static uint64_t ft_wait, ft_frame, ft_outside, ft_sum_wait, ft_sum_frame, ft_sum_outside, ft_frames,
        ft_last_end;
static uint64_t ft_pre, ft_created, ft_join, ft_sum_pre;
/* Parts of pre on the Windows gate: the per-tick checks, and the capture up to the permit wait. */
static uint64_t ft_checks, ft_capture, ft_sum_checks, ft_sum_capture;
/* read_local's ReadProcessMemory calls between two gate entries, from every thread without a lock. */
static uint64_t read_local_calls, ft_reads, ft_reads_last;
