#define TK_CALL 69u /* 0x8be887 in 0x8be450: 0x3e3a60(component, camera), the squared camera distance */
/* the parameters table pointer; +0x5358 the traffic distance (float, metres) */
#define TK_PARAMETERS 0x6cf1538u
#define TK_DISTANCE 0x5358u
typedef float (*tk_distance_fn)(void *, void *);
static tk_distance_fn tk_distance_native; /* tests only: replaces 0x3e3a60 */
static volatile LONG tk_mode;
/* calls; X4's answer beyond the distance; of those kept for another view point / still removed;
 * latched view point i nearest among those kept (latch order); the parameters table unreadable (X4's
 * answer kept). */
static volatile LONG64 tk_far, tk_kept, tk_removed, tk_by[VIEW_MAX], tk_unread;
/* 0x8be887: the squared distance of a temp component that X4 asks to keep or remove. */
static float tk_distance(void *component, void *camera) {
    InterlockedIncrement64(&rc_stub_calls[TK_CALL]);
    const float d =
            (tk_distance_native ? tk_distance_native
                                : (tk_distance_fn)(void *)(X4P(rc_calls[TK_CALL].target)))(component, camera);
    const LONG mode = tk_mode;
    if (mode == TK_OFF || !component) {
        return d;
    }
    /* The live table X4 reads in the same function (a raw read there too). */
    const unsigned char *parameters = *(const unsigned char *volatile *)(X4P(TK_PARAMETERS));
    if (!parameters) {
        InterlockedIncrement64(&tk_unread);
        return d;
    }
    float limit;
    memcpy(&limit, parameters + TK_DISTANCE, 4);
    const float near2 = limit * limit;
    if (!(d > near2)) {
        return d;
    }
    InterlockedIncrement64(&tk_far);
    const LONG count = InterlockedCompareExchange(&rc_shape_count, 0, 0);
    void *sector = count > 0 ? rc_shape_sector((unsigned char *)component) : NULL;
    float best = -1.0f;
    int at = -1;
    if (sector) {
        const double now = rc_thread_time();
        __declspec(align(16)) float b[16];
        int have = 0;
        for (LONG i = 0; i < count && i < (LONG)VIEW_MAX; i++) {
            void *point = rc_shape_points[i];
            if (!point || rc_shape_sectors[i] != sector) {
                continue;
            }
            if (!have) {
                rc_gtr(component, b, now, sector);
                have = 1;
            }
            __declspec(align(16)) float a[16];
            rc_gtr(point, a, now, sector);
            const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2], e = tk_squared(dx, dy, dz);
            if (best < 0 || e < best) {
                best = e;
                at = (int)i;
            }
        }
    }
    if (tk_near(best, near2)) {
        InterlockedIncrement64(&tk_kept);
        InterlockedIncrement64(&tk_by[at]);
    } else {
        InterlockedIncrement64(&tk_removed);
    }
    return tk_answer(d, best, mode == TK_ON);
}
