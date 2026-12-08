/* Pilot inputs, part: this client's capture of its own slot's record. */

/* ---- The record from X4's input or from the device ---- */

/* Soft target (read only): saved ID, or the unmapped bit for an object without one. */
static void pilot_soft_target(pilot_record *r) {
    unsigned char *manager = NULL, *target = NULL;
    uint64_t runtime = 0;
    if (read_local(X4P(0x6cf2210), &manager, 8) && manager && read_local(manager + 0x40, &target, 8) &&
        target && read_local(target + 0x50, &runtime, 8) && runtime) {
        r->target = world_identity_lookup(runtime);
        if (!r->target) {
            r->mode |= PILOT_MODE_TARGET_UNMAPPED;
        }
    }
}
/* Local capture on the UI thread after this frame's native input update. It
 * reads the processed channels the control scheme reads; nothing is written. */
static int pilot_capture_native(uint64_t tick, pilot_record *r, const char **why) {
    unsigned char *controller = pilot_player_controller();
    float values[7];
    unsigned char triggers[4];
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    double time;
    memset(r, 0, sizeof(*r));
    if (!controller) {
        *why = "no_player_controller";
        return 0;
    }
    for (unsigned i = 0; i < 6; i++) {
        values[i] = ((pilot_value_fn)(X4P(0xd8e5b0)))(controller, 0x6c + i);
    }
    if (!read_local(X4P(0x2f4b760), &values[6], 4)) {
        *why = "throttle";
        return 0;
    }
    for (unsigned i = 0; i < 7; i++) {
        if (!isfinite(values[i])) {
            *why = "nonfinite";
            return 0;
        }
        r->q[i] = pilot_quantize(values[i]);
    }
    if (!slots || !slots[0] || !((unsigned char *)slots[0])[0x10]) {
        *why = "tls";
        return 0;
    }
    memcpy(&time, (unsigned char *)slots[0] + 0x300, 8);
    if (((pilot_flag_fn)(X4P(0xb09880)))()) {
        r->mode |= PILOT_MODE_ASSIST;
    }
    if (((pilot_boost_fn)(X4P(0xea7600)))(controller, time)) {
        r->mode |= PILOT_MODE_BOOST;
    }
    if (((pilot_travel_fn)(X4P(0xea7650)))(controller)) {
        r->mode |= PILOT_MODE_TRAVEL;
    }
    if (!read_local(X4P(0x38f0728), triggers, 4)) {
        *why = "triggers";
        return 0;
    }
    for (unsigned i = 0; i < 4; i++) {
        if (triggers[i]) {
            r->buttons |= (unsigned char)(1u << i);
        }
    }
    pilot_soft_target(r);
    r->capture16 = (uint16_t)tick;
    return 1;
}
/* Parked controls: the mod-owned device sampler fills the same channels. */
static int pilot_capture_device(uint64_t tick, pilot_record *r, const char **why) {
    if (!pilot_device_capture(tick, r)) {
        *why = "device";
        return 0;
    }
    pilot_soft_target(r);
    r->capture16 = (uint16_t)tick;
    return 1;
}
/* While a menu, the map or another view holds controls on this client, keys
 * belong to that UI: the record is neutral (no steering, strafe or roll; the
 * throttle setpoint is held; flight assist on) and no device is sampled. */
static void pilot_neutral_record(uint64_t tick, pilot_record *r) {
    memset(r, 0, sizeof(*r));
    r->mode = PILOT_MODE_ASSIST;
    r->capture16 = (uint16_t)tick;
    if (pilot_device_armed) {
        r->q[2] = pilot_quantize(pilot_device_mem.throttle);
        r->q[6] = r->q[2];
    }
    InterlockedIncrement64(&pilot_neutral);
}
/* Native controls (players/input/pilot_native.h): the stock channels. On the slot whose ship is the
 * PlayerController's ship, the stock scheme's own requests replace q0..q5 (mode bit 0x10). Under a UI hold,
 * steering, strafe and buttons are neutral and the throttle stays as the stock setpoint leaves it. */
static int pilot_capture_native_controls(uint64_t tick, pilot_record *r, const char **why) {
    if (!pilot_capture_native(tick, r, why)) {
        return 0;
    }
    if (pnat_ui_hold()) {
        r->q[0] = r->q[1] = r->q[3] = r->q[4] = r->q[5] = 0;
        r->buttons = 0;
        InterlockedIncrement64(&pilot_neutral);
        return 1;
    }
    r->buttons |= pnat_fire_buttons(); /* refused locally, carried for native_gate_pilot_fire */
    if (pnat_capture_requests && stats.slot >= 1 && stats.slot <= pilot_slot_count) {
        pilot_slot *s = &pilot_slots[stats.slot - 1];
        float limits[8];
        if (s->resolved && s->player && s->agent &&
            read_local(s->agent + PILOT_LIMITS, limits, sizeof(limits)) && pilot_limits_valid(limits)) {
            pnat_request_record(tick, limits, r);
        }
    }
    return 1;
}

/* ---- The capture ---- */

/* The local ring keeps this client's proposed, not yet applied records with their capture and apply ticks
 * (presentation prediction input, later). */
static int pilot_capture(uint64_t tick, unsigned char out[PILOT_RECORD_BYTES], const char **why) {
    pilot_local *l = &pilot_locals[tick % PILOT_LOCAL_RING];
    pilot_record r;
    if (!pilot_armed || !tick) {
        *why = "not_armed";
        return 0;
    }
    /* The relay's stand-in is this slot's row (hot join). */
    if (!pilot_slot_present(stats.slot, tick)) {
        *why = "absent";
        return 0;
    }
    if (l->used && l->capture == tick) {
        memcpy(out, l->bytes, PILOT_RECORD_BYTES);
        return 1;
    }
    if (pnat_armed && pnat_mode == PNAT_MODE_NATIVE) {
        if (!pilot_capture_native_controls(tick, &r, why)) {
            return 0;
        }
    } else if (pnat_armed && stats.slot >= 1 && (pilot_stock_slots >> (stats.slot - 1) & 1u)) {
        /* Its record is the stock section. */
        *why = "stock_slot";
        return 0;
    } else if (pnat_armed ? pnat_ui_hold() : pilot_controls_ui_hold()) {
        pilot_neutral_record(tick, &r);
    } else if (!(pilot_device_armed ? pilot_capture_device(tick, &r, why)
                                    : pilot_capture_native(tick, &r, why))) {
        return 0;
    }
    pilot_encode(&r, out);
    InterlockedIncrement64(&pilot_captures);
    if (pilot_source == PILOT_SOURCE_WIRE) {
        if (l->used && l->apply > pilot_frame_tick) {
            *why = "local_ring_full";
            return 0;
        }
        l->capture = tick;
        l->apply = tick + pilot_delay;
        l->used = 1;
        memcpy(l->bytes, out, PILOT_RECORD_BYTES);
    }
    return 1;
}
