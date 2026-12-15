/* The gate owns the call site. The renderer samples it once per picture.
 * Both implementations use this state and the same status row. */
enum {
    RRBARS_OFF,
    RRBARS_OBSERVE,
    RRBARS_DRAWN
};
#include "x4/ui/radar_bars_types.h"
static struct {
    unsigned char *page, original[5], patched[5];
    volatile LONG mode, pending;
    int armed, installed, intact, restored;
    const char *stage;
    rrbars_offset_fn offset_test;
    volatile LONG64 failures;
    uint64_t calls, radar, matched, replaced, unfinite;
    rdisp_stat rot, view_turned, view_still, dt;
    double rot_max, view_max, dt_max, view_last, turn_last;
} rrbars = {.restored = 1, .stage = "off"};

static int rrbars_install(LONG mode);
static int rrbars_site_changed(void);
static int rrbars_remove(void);
static int rrbars_fail(const char *stage) {
    rrbars.stage = stage;
    InterlockedIncrement64(&rrbars.failures);
    return 0;
}

static void rrbars_record(double rot, double view, double dt, double turn) {
    rdisp_stat_add(&rrbars.rot, rot, NULL);
    rdisp_stat_add(turn > 1e-9 ? &rrbars.view_turned : &rrbars.view_still, view, NULL);
    rdisp_stat_add(&rrbars.dt, dt, NULL);
    if (rot > rrbars.rot_max) {
        rrbars.rot_max = rot;
    }
    if (view > rrbars.view_max) {
        rrbars.view_max = view;
    }
    if (dt > rrbars.dt_max) {
        rrbars.dt_max = dt;
    }
    rrbars.view_last = view;
    rrbars.turn_last = turn;
}
