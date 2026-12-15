/* Calls under SEH and the common window storage used by the body and UI modules. */
static int pflift_arm(void) {
    if (!pflift_armed) {
        unsigned char *const cockpit = X4P(PFLIFT_COCKPIT), *const relative = X4P(PFTR_RELATIVE);
        if (!pflift_cockpit && hash_ok(cockpit, PFLIFT_COCKPIT_SIZE, PFLIFT_COCKPIT_SHA)) {
            pflift_cockpit = (pflift_cockpit_fn)cockpit;
        }
        if (!pflift_relative && hash_ok(relative, PFTR_RELATIVE_SIZE, PFTR_RELATIVE_SHA)) {
            pflift_relative = (pftr_relative_fn)relative;
        }
        pflift_armed = pflift_cockpit ? 1 : -1;
    }
    return pflift_armed > 0;
}
static void pflift_start(unsigned k, unsigned char *ship, uint64_t ship_id, unsigned char *room,
                         double until) {
    pflift_window *const w = &pflift[k];   /* a press while riding (down, then up): the new ride's window */
    memset(w, 0, sizeof(*w));
    w->ship = ship;
    w->ship_id = ship_id;
    w->room = room;
    w->until = until;
    w->move = 1;
    InterlockedIncrement64(&pflift_windows);
}
/* Slot k's place in the ship's frame (x, z): 1 read. */
static int pflift_place(unsigned k, unsigned char *ship, double now, float *x, float *z) {
    if (!pflift_relative || !ship || !pslots[k].player) {
        return 0;
    }
    __attribute__((aligned(16))) float m[16];
    int fault = 0;
    pftr_identity(m);
    __try {
        pflift_relative(pslots[k].player, m, now, ship, 0);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (fault || !isfinite(m[0]) || !isfinite(m[2])) {
        return 0;
    }
    *x = m[0];
    *z = m[2];
    return 1;
}
static int pflift_room_hold(unsigned k, unsigned char *old, unsigned char *room) {
    double now = 0;
    float x = 0, z = 0;
    if (k < 2 || k > PILOT_SLOTS || !pflift[k].room || !pnat_fn.time || !pnat_fn.time(&now)) {
        return 0;
    }
    const int placed = pflift_place(k, pflift[k].ship, now, &x, &z);
    return pflift_decide(k, old, room, now, placed, x, z);
}
/* At slot k's drive, outside any scope: a new window's body into the ship's room, its place the anchor. */
static void pflift_drive_before(unsigned k) {
    if (k < 2 || k > PILOT_SLOTS) {
        return;
    }
    pflift_window *const w = &pflift[k];
    double now = 0;
    float x = 0, z = 0;
    unsigned char *old = NULL;
    if (!w->room || !w->move || !pnat_fn.time || !pnat_fn.time(&now)) {
        return;
    }
    w->move = 0;
    if (!(now <= w->until)) {
        memset(w, 0, sizeof(*w));
        return;
    }
    if (x4_component_read_parent_at(pslots[k].player, &old, 8) && old && old != w->room &&
        pfbody_walk_to(k, w->room)) {
        InterlockedIncrement64(&pflift_moved);
    }
    if (pflift_place(k, w->ship, now, &x, &z)) {
        pflift_anchor(k, x, z);
    }
}
/* Remember the nearest ship above the floor and the time of this step. */
static void pflift_drive_after(unsigned k, unsigned char *fpc) {
    unsigned char *ground = NULL;
    double now = 0;
    if (k < 2 || k > PILOT_SLOTS || !fpc || !x4_first_person_controller_read_floor_at(fpc, &ground, 8) ||
        !ground || !pnat_fn.time || !pnat_fn.time(&now)) {
        return;
    }
    const uint64_t id = pfbody_up_id(ground, X4_COMPONENT_CLASS_OCCUPIABLE_SHIP);
    if (id) {
        pflift_ground_ship[k] = id;
        pflift_ground_at[k] = now;
    }
}
/* ---- The lift of a large ship: the part below its cockpit room (release line ec5a20107) ----
 * The fault (a live game of 14 Dec, player 2 on a large carrier): the lift from the hangar bay to the bridge passed
 * through the player. Slot 2's body went back and forth between the deck's room and the bridge (the ship's cockpit
 * room) and stayed at deck height, and every press made no window, why=ship: the pressed part's component is not the
 * ship itself (as on a small ship's cockpit lift) but lies under the ship's cockpit room. Here the window's ship is the
 * nearest ship above the component and its room is still the ship's cockpit room, when the component lies under that
 * room. A part elsewhere in the ship (a locker on a deck) gets no window: why=room. The carrier's hangar platform is on
 * its own module, handled separately (X4LS_LIFT_MODULE below).
 * Switch X4LS_LIFT_HULL: on by default, 0 off (only the ship itself). Status lift_times=timed/untimed lift_hull=on. The switch is read with X4LS_LIFT_RIDE (pflift_switch_read). */
/* The nearest component of class cls at or above a component (X4's own class test), NULL none or a fault. */
static unsigned char *pflift_up(unsigned char *c, int cls) {
    for (unsigned depth = 0; c && depth < 32; depth++) {
        x4_bool is = {0, 0};
        int fault = 0;
        __try {
            is = x4_component_is_class((x4_component){(uintptr_t)c}, cls);
        } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                     : EXCEPTION_CONTINUE_SEARCH) {
            fault = 1;
        }
        if (fault || !is.ok) {
            return NULL;
        }
        if (is.value) {
            return c;
        }
        if (!read_local(c + 0x70, &c, 8)) {
            return NULL;
        }
    }
    return NULL;
}
/* The pressed component's ship, its ID and the room its riders are held in (pflift_cockpit armed): NULL, else why
 * not. */
static const char *pflift_hull(unsigned char *component, unsigned char **ship, uint64_t *ship_id,
                               unsigned char **room) {
    uics_part_object out = NULL;
    uics_part_object *cockpit = NULL;
    int fault = 0;
    *ship = pflift_up(component, X4_COMPONENT_CLASS_OCCUPIABLE_SHIP);
    *ship_id = 0;
    *room = NULL;
    if (!*ship || (*ship != component && !pflift_hull_on) ||
        !x4_component_read_runtime_id_at(*ship, ship_id, 8) || !*ship_id) {
        return "ship";
    }
    __try {
        cockpit = pflift_cockpit(*ship, &out);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (fault || !cockpit || !*cockpit) {
        return "cockpit";
    }
    *room = (unsigned char *)*cockpit;
    if (*ship == component) {
        return NULL;
    }
    unsigned char *c = component;
    for (unsigned depth = 0; c && c != *ship && depth < 32; depth++) {
        if (c == *room) {
            return NULL;
        }
        if (!read_local(c + 0x70, &c, 8)) {
            break;
        }
    }
    *room = NULL;
    return "room";
}
/* X4LS_LIFT_FLOOR (default off; read with X4LS_LIFT_RIDE). A hull action can be on a platform in a different room
 * from the cockpit. Use the current floor of this rider only. The ship below the rider must match the pressed hull,
 * and the room above that floor must be aboard a ship. A fighter docked on a carrier can have the carrier's deck
 * above it. A station floor, a stale ground sample or an unrelated hull is no reason to change the original window.
 * Parts attached to the cockpit keep their explicit owner even where a second floor overlaps the platform. Status
 * lift_floor=on:used/changed. */
static unsigned char *pflift_ride_room(unsigned char *component, unsigned char *ship, unsigned char *cockpit,
                                       unsigned char *fpc) {
    unsigned char *ground = NULL;
    if (!pflift_floor_on || component != ship || !ship || !fpc ||
        !x4_first_person_controller_read_floor_at(fpc, &ground, 8) || !ground ||
        pflift_up(ground, X4_COMPONENT_CLASS_OCCUPIABLE_SHIP) != ship) {
        return cockpit;
    }
    unsigned char *room = pflift_up(ground, X4_CLASS_ID_ROOM);
    if (!room || !pflift_up(room, X4_COMPONENT_CLASS_OCCUPIABLE_SHIP)) {
        return cockpit;
    }
    InterlockedIncrement64(&pflift_floor_used);
    if (room != cockpit) {
        InterlockedIncrement64(&pflift_floor_changed);
    }
    return room;
}
/* X4LS_LIFT_MODULE (default on, 0 off; read with X4LS_LIFT_RIDE). The carrier's hangar lift moves inside one docking bay.
 * The walkable module is both the pressed component and the controller's floor. It has no room above it. Keep the
 * rider in the bay below the module. The physics scene has compound bodies on the carrier, none on the module itself.
 * Use the carrier for the shape refresh and relative position only after checking the presser's own floor, the
 * matching bay and the ship above the module. Status lift_module=rides/missed (with the switch on); a walking
 * presser of the platform's controls off the module counts as missed and keeps the hull path. */
static int pflift_module_control(const char *name) {
    return pflift_module_on && name &&
           (!strcmp(name, "connectionforanim_elevator_01_platformbutton") ||
            !strcmp(name, "connectionforanim_elevator_01_swithbottom"));
}
static unsigned char *pflift_module_room(unsigned char *module, unsigned char *player, unsigned char *fpc,
                                         unsigned char **ship) {
    unsigned char *ground = NULL, *room = NULL, *parent = NULL;
    if (!module || !player || !fpc || !x4_first_person_controller_read_floor_at(fpc, &ground, 8) ||
        ground != module || !read_local(player + 0x70, &room, 8) || !room ||
        pflift_up(room, X4_CLASS_ID_ROOM) != room || !read_local(room + 0x70, &parent, 8) ||
        parent != module) {
        return NULL;
    }
    unsigned char *const carrier = pflift_up(module, X4_COMPONENT_CLASS_OCCUPIABLE_SHIP);
    if (!carrier || carrier == module) {
        return NULL;
    }
    *ship = carrier;
    return room;
}
/* An applied press of an animated part of a ship (any presser): its riders' windows (header above). */
static void pflift_press(unsigned char *presser, unsigned char *ship, unsigned char *entry,
                         const char *name) {
    double times[2] = {-1.0, -1.0}, now = 0;
    uint64_t ship_id = 0;
    unsigned char *const component = ship, *room = NULL;
    unsigned presser_k = 0;
    if (!pflift_on || !entry || !component) {
        pflift_why = "off";
        return;
    }
    if (!pnat_fn.time || !pnat_fn.time(&now)) {
        pflift_why = "time";
        return;
    }
    if (!pflift_arm()) {
        pflift_why = "arm";
        return;
    }
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (presser && pslots[k].player == presser) {
            presser_k = k;
        }
    }
    /* A connection name can also occur on an ordinary ship lift. Select the module path only
     * after proving the presser, floor and room match. Otherwise preserve the hull path. */
    if (pflift_module_control(name) && presser_k && pslots[presser_k].walking) {
        room = pflift_module_room(component, presser, pfslot_walking_fpc(presser_k), &ship);
        if (!room) {
            InterlockedIncrement64(&pflift_module_missed);
        }
    }
    const int module = room != NULL;
    if (module) {
        if (!x4_component_read_runtime_id_at(ship, &ship_id, 8) || !ship_id) {
            pflift_why = "module";
            return;
        }
    } else {
        /* The ship itself, or a part under its cockpit room. */
        const char *const why = pflift_hull(component, &ship, &ship_id, &room);
        if (why) {
            pflift_why = why;
            return;
        }
    }
    /* The toggle can precede the animation times. */
    const int timed =
            read_local(entry + UICS_ENTRY_TIMES, times, sizeof(times)) && times[1] > 0.0 && times[1] < 60.0;
    const double ride = pflift_duration(timed ? times[1] : -1.0);
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (!pslots[k].player || !pslots[k].walking) {
            continue;
        }
        unsigned char *hold = room;
        if (module) {
            /* Only the presser rides the platform it stands on. */
            if (k != presser_k) {
                continue;
            }
            InterlockedIncrement64(&pflift_module_rides);
        } else {
            if (!pflift_rider(k, ship_id, now, presser_k)) {
                continue;
            }
            if (pflift_floor_on) {
                hold = pflift_ride_room(component, ship, room, pfslot_walking_fpc(k));
            }
        }
        pflift_start(k, ship, ship_id, hold, now + ride + PFLIFT_AFTER);
    }
    InterlockedIncrement64(timed ? &pflift_timed : &pflift_untimed);
    pflift_why = "ok";
}
