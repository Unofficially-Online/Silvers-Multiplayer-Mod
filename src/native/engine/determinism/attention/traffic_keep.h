/* Keep real traffic near the closest latched view point of the component's sector.
 * The native answer is left intact in observe mode, with no latch, or within the traffic distance. */
#ifndef X4MP_RUST_REGION_CAMERA
static float tk_squared(float x, float y, float z) {
    return x * x + y * y + z * z;
}
static int tk_near(float best, float near2) {
    return best >= 0 && best <= near2 * 1.0201f;
}
static float tk_answer(float native, float best, int enabled) {
    return enabled && best >= 0 && best < native ? best : native;
}
#endif
#define TK_OFF 0
#define TK_OBSERVE 1
#define TK_ON 2
#include "x4/ui/traffic_distance.h"
static void tk_reset(void) {
    tk_mode = TK_OFF;
    tk_far = tk_kept = tk_removed = tk_unread = 0;
    for (unsigned i = 0; i < VIEW_MAX; i++) {
        tk_by[i] = 0;
    }
}
/* Before the first admitted frame, after the traffic rows group: the mode for the session. A re-arm
 * (the post-load UI reload) must ask for the mode armed first. */
static int tk_arm(int mode) {
    if (mode != TK_OBSERVE && mode != TK_ON) {
        return 0;
    }
    if (tk_mode) {
        return tk_mode == mode;
    }
    if (!(rc_armed_groups & (1u << RC_TRAFFIC_ROWS)) || !stats.active || stats.issued) {
        return 0;
    }
    InterlockedExchange(&tk_mode, mode);
    return 1;
}
/* The status row: mode, calls, far (X4 would remove), kept (another view point near), removed,
 * by=kept per latched view point. */
static int tk_status(char *out, size_t capacity) {
    if (!out || !capacity) {
        return 0;
    }
    char by[VIEW_MAX * 21 + 1];
    int b = 0;
    by[0] = 0;
    for (unsigned i = 0; i < VIEW_MAX; i++) {
        b += snprintf(by + b, sizeof(by) - (size_t)b, "%s%llu", i ? "/" : "", (unsigned long long)tk_by[i]);
    }
    const int n =
            snprintf(out, capacity,
                     "mode=%s calls=%llu far=%llu kept=%llu removed=%llu by=%s unread=%llu installed=%d",
                     tk_mode == TK_ON        ? "on"
                     : tk_mode == TK_OBSERVE ? "observe"
                                             : "off",
                     (unsigned long long)rc_stub_calls[TK_CALL], (unsigned long long)tk_far,
                     (unsigned long long)tk_kept, (unsigned long long)tk_removed, by,
                     (unsigned long long)tk_unread, (rc_installed_groups >> RC_TRAFFIC_ROWS) & 1u);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
