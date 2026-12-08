/* Pilot death, part: the start of a slot's suit as X4's eject gives it, and a second of its velocity
 * (diagnostic). */

/* ---- The suit's start ---- */

/* X4's transporter "Use Spacesuit" starts the suit at the ship's exit with the ship's velocity plus 2 m/s;
 * MD's suit came out at rest. At the tick slot k is seated in its suit the same steps run for the ship it
 * leaves, on every client: the suit gets X4's exit pose and velocity.
 * Status: launch=launched/skipped/why/the last velocity. */
static uint64_t pvehk_launches, pvehk_launch_skips;
static float pvehk_launch_velocity[3];
static const char *pvehk_launch_why = "-";
static struct {
    unsigned char *suit;
    uint64_t id, until;
    void *movement;
} pvehk_watch[PILOT_SLOTS];
static int pvehk_is(void *component, int cls) {
    void **vtable = NULL;
    if (!component || !read_local(component, &vtable, 8) || !vtable) {
        return 0;
    }
    return ((unsigned char (*)(void *, int))vtable[0x11e8u / 8u])(component, cls) != 0;
}
static unsigned char *pvehk_zone_of(unsigned char *component) {
    unsigned char *p = NULL;
    if (!component || !read_local(component + 0x70, &p, 8)) {
        return NULL;
    }
    for (unsigned depth = 0; p && depth < 16; depth++) {
        if (pvehk_is(p, PVEHK_ZONE_CLASS)) {
            return p;
        }
        if (!read_local(p + 0x70, &p, 8)) {
            return NULL;
        }
    }
    return NULL;
}
static void pvehk_launch_skip(const char *why) {
    pvehk_launch_why = why;
    ++pvehk_launch_skips;
}
/* Slot k's suit, `ship` the one it leaves: X4's start (above). 1 given, 0 not (the why counted). */
static int pvehk_launch(unsigned k, unsigned char *suit, unsigned char *ship) {
    (void)k;
    if (!pvehk_lf.place || !pvehk_lf.velocity || !pvehk_lf.linear || !pvehk_lf.allocate) {
        pvehk_launch_skip("functions");
        return 0;
    }
    if (!suit || !ship || suit == ship) {
        pvehk_launch_skip("objects");
        return 0;
    }
    unsigned char *zone = pvehk_zone_of(ship);
    double now = 0;
    void **vtable = NULL; /* the eject's: the zone of the ship */
    if (!zone) {
        pvehk_launch_skip("zone");
        return 0;
    }
    if (!pnat_fn.time || !pnat_fn.time(&now)) {
        pvehk_launch_skip("time");
        return 0;
    }
    if (!read_local(suit, &vtable, 8) || !vtable || !vtable[PVEHK_SET_MOVEMENT]) {
        pvehk_launch_skip("vtable");
        return 0;
    }
    _Alignas(16) float pose[16], velocity[8];
    int fault = 0;
    void *controller = NULL;
    memset(pose, 0, sizeof(pose));
    pose[4] = pose[9] = pose[14] = 1.0f;
    memset(velocity, 0, sizeof(velocity));
    __try {
        pvehk_lf.place(ship, pose, velocity, PVEHK_PUSH, zone, now);
        void *memory = pvehk_lf.allocate(PVEHK_LINEAR_SIZE, 0, 0, 0, 0x10);
        if (memory) {
            controller = pvehk_lf.linear(memory, pose, velocity, now, 1);
            ((void (*)(void *, void *, unsigned char, unsigned char))vtable[PVEHK_SET_MOVEMENT])(
                    suit, controller, 1, 0);
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (fault) {
        pvehk_launch_skip("fault");
        return 0;
    }
    if (!controller) {
        pvehk_launch_skip("allocate");
        return 0;
    }
    memcpy(pvehk_launch_velocity, velocity, sizeof(pvehk_launch_velocity));
    pvehk_launch_why = "-";
    ++pvehk_launches;
    return 1;
}

/* ---- The suit watch (diagnostic) ---- */

/* A second of a suit's velocity after a slot got into it, as events suitv:k@x/y/z (m/s in the suit's zone),
 * and its movement controller's class at the first row and every change, suitc:k@<vtable RVA, 0 none, h
 * outside>. */
static void pvehk_watch_start(unsigned k, unsigned char *suit, uint64_t tick) {
    uint64_t id = 0;
    if (k < 1 || k > PILOT_SLOTS || !suit || !read_local(suit + 8, &id, 8)) {
        return;
    }
    pvehk_watch[k - 1].suit = suit;
    pvehk_watch[k - 1].id = id;
    pvehk_watch[k - 1].until = tick + PVEHK_WATCH_TICKS;
    pvehk_watch[k - 1].movement = (void *)1;
}
static void pvehk_watch_add(const char *kind) {
    int n = snprintf(pdeath_events + pdeath_event_length, sizeof(pdeath_events) - pdeath_event_length, "%s%s",
                     pdeath_event_length ? "," : "", kind);
    if (n > 0 && pdeath_event_length + (size_t)n < sizeof(pdeath_events)) {
        pdeath_event_length += (size_t)n;
    }
}
static void pvehk_watch_row(unsigned k, uint64_t tick) {
    if (k < 1 || k > PILOT_SLOTS || !pvehk_watch[k - 1].suit) {
        return;
    }
    unsigned char *suit = pvehk_watch[k - 1].suit;
    uint64_t id = 0;
    double now = 0;
    void *movement = NULL, *vtable = NULL;
    char kind[64];
    if (tick > pvehk_watch[k - 1].until || !read_local(suit + 8, &id, 8) || id != pvehk_watch[k - 1].id ||
        !pvehk_lf.velocity) {
        memset(&pvehk_watch[k - 1], 0, sizeof(pvehk_watch[k - 1]));
        return;
    }
    if (read_local(suit + PVEHK_MOVEMENT, &movement, 8) && movement != pvehk_watch[k - 1].movement) {
        pvehk_watch[k - 1].movement = movement;
        if (movement && !read_local(movement, &vtable, 8)) {
            vtable = NULL;
        }
        const uintptr_t at = (uintptr_t)vtable, base = (uintptr_t)image;
        if (!movement) {
            snprintf(kind, sizeof(kind), "suitc:%u@0", k);
        } else if (base && at > base && X4RB(base, at) < 0x8000000u) {
            snprintf(kind, sizeof(kind), "suitc:%u@%x", k, (unsigned)(X4RB(base, at)));
        } else {
            snprintf(kind, sizeof(kind), "suitc:%u@h", k);
        }
        pvehk_watch_add(kind);
    }
    unsigned char *zone = pvehk_zone_of(suit);
    _Alignas(16) float v[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    int fault = 0;
    if (!zone || !pnat_fn.time || !pnat_fn.time(&now)) {
        return;
    }
    __try {
        pvehk_lf.velocity(suit, v, now, zone, 0, 1, NULL);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (fault) {
        return;
    }
    snprintf(kind, sizeof(kind), "suitv:%u@%.3f/%.3f/%.3f", k, v[0], v[1], v[2]);
    pvehk_watch_add(kind);
}
