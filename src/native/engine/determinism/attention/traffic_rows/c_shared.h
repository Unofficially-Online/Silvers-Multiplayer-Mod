/* Traffic rows, part: the view buffers, pass state and test callbacks. */

static int tp_mode;
static volatile DWORD tp_thread; /* the thread inside the pass's own 0x82f1e0 call, else 0 */
/* The thunk skips the observe pass thread. In view mode only the pass thread may run the
 * hook, with 1 meaning no thread between passes. The counters describe render calls in view. */
static struct {
    volatile DWORD skip, only;
    volatile LONG64 calls, held, full;
} tp_render_state;
static __declspec(align(16)) unsigned char tp_eyes[VIEW_MAX][0x90];
static tp_view_t tp_views[VIEW_MAX];
static volatile LONG64 tp_zones, tp_calls, tp_late[2], tp_early[2], tp_place[2], tp_place_skipped,
        tp_filter[2], tp_filter_skipped, tp_draw_skipped, tp_relative, tp_grown;
/* tests only: replace the native functions */
static tp_traffic_fn tp_traffic_native;
static tp_relative_fn tp_relative_native;
static tp_place_fn tp_place_native;
static tp_filter_fn tp_filter_native;
static tp_draw_fn tp_draw_native;
