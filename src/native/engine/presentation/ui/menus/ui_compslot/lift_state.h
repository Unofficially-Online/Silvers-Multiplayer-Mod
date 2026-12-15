#define pflift_state uics_parts.lift
#define pflift pflift_state.rides
#define pflift_ground_ship pflift_state.ground
#define pflift_ground_at pflift_state.sampled
#define pflift_windows pflift_state.windows
#define pflift_moved pflift_state.moved
#define pflift_held pflift_state.held
#define pflift_ended pflift_state.ended
#define pflift_why pflift_state.why
#define pflift_on pflift_state.on
#define pflift_armed pflift_state.armed
#define pflift_cockpit pflift_state.cockpit
#define pflift_relative pflift_state.relative
#define pflift_shapes pflift_state.shapes
#define pflift_shape_count pflift_state.shape_count
#define pflift_forced pflift_state.forced
#define pflift_future pflift_state.future
#define pflift_native pflift_state.native
#define pflift_timed pflift_state.timed
#define pflift_untimed pflift_state.untimed
#define pflift_hull_on pflift_state.hull_on
#define pflift_floor_on pflift_state.floor_on
#define pflift_floor_used pflift_state.floor_used
#define pflift_floor_changed pflift_state.floor_changed
#define pflift_module_on pflift_state.module_on
#define pflift_module_rides pflift_state.module_rides
#define pflift_module_missed pflift_state.module_missed
static void pflift_reset(void) {
    memset(pflift, 0, sizeof(pflift));
    memset(pflift_ground_ship, 0, sizeof(pflift_ground_ship));
    memset(pflift_ground_at, 0, sizeof(pflift_ground_at));
    pflift_windows = pflift_moved = pflift_held = pflift_ended = 0;
    pflift_why = "-";
    pflift_floor_used = pflift_floor_changed = 0;
    pflift_module_rides = pflift_module_missed = 0;
    pflift_shape_count = 0;
    pflift_forced = pflift_future = pflift_native = 0;
}
static void pflift_switch_read(void) {
    char text[8];
    DWORD n = GetEnvironmentVariableA("X4LS_LIFT_RIDE", text, sizeof(text));
    pflift_on = !(n == 1 && text[0] == '0');
    n = GetEnvironmentVariableA("X4LS_LIFT_HULL", text, sizeof(text)); /* the lift under a cockpit room */
    pflift_hull_on = !(n == 1 && text[0] == '0');
    n = GetEnvironmentVariableA("X4LS_LIFT_FLOOR", text, sizeof(text)); /* the rider's floor's room: 1 on */
    pflift_floor_on = n == 1 && text[0] == '1';
    /* A carrier's hangar platform: on by default (live T1C/T1D), X4LS_LIFT_MODULE=0 restores the old ride. */
    n = GetEnvironmentVariableA("X4LS_LIFT_MODULE", text, sizeof(text));
    pflift_module_on = !(n == 1 && text[0] == '0');
    /* A guest's nearby door at rest: on by default (live T1F/T1G), X4LS_DOOR_REST=0 restores the old door pass. */
    n = GetEnvironmentVariableA("X4LS_DOOR_REST", text, sizeof(text));
    uics_door_rest_on = !(n == 1 && text[0] == '0');
    uics_door_opened = uics_door_closed = uics_door_busy = 0;
}
static void pflift_clear(unsigned k, int stepped_off) {
    memset(&pflift[k], 0, sizeof(pflift[k]));
    if (stepped_off) {
        InterlockedIncrement64(&pflift_ended);
    }
}
static void pflift_anchor(unsigned k, float x, float z) {
    pflift[k].x = x;
    pflift[k].z = z;
    pflift[k].anchored = 1;
}

/* Publish the list with the view points after replay. Workers only compare the live owner and ID. */
static void pflift_shape_latch(double now) {
    pflift_shape_count = 0;
    if (!pflift_on) {
        return;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        const pflift_window *w = &pflift[k];
        if (!w->room || !w->ship || !w->ship_id || !(now <= w->until) || !pslots[k].player ||
            !pslots[k].walking) {
            continue;
        }
        pflift_shapes[pflift_shape_count].ship = w->ship;
        pflift_shapes[pflift_shape_count].id = w->ship_id;
        ++pflift_shape_count;
    }
}
static int pflift_shape_match(uics_part_object owner, uint64_t runtime) {
    for (unsigned i = 0; i < pflift_shape_count; i++) {
        if (pflift_shapes[i].ship == owner && pflift_shapes[i].id == runtime) {
            return 1;
        }
    }
    return 0;
}
