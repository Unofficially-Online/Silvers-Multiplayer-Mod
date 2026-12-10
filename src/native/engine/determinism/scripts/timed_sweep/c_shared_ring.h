/* Timed sweep, kept C part (both builds): the ring of observed rows and its lock (the tests initialise
 * it). */
static tsw_row_t tsw_ring[TSW_ROWS];
static CRITICAL_SECTION tsw_lock;
static volatile LONG tsw_lock_ready;
