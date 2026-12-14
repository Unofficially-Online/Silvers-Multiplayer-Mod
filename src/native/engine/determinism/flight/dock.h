/* Dock controller state: a docking or undocking ship's flight state as one text field, exact to the bit.
 * While a ship docks or undocks, X4 flies it with a dock or undock movement controller, not navigation.
 * The world census and the hot join compare this field, so every PC must agree on it.
 * Always on: the world census and the join read it; it only reads.
 * Limits: vector padding and pointers that differ per process are left out.
 * History: docs/native/history/dock.md */

#ifndef X4MP_RUST_DOCK /* the C module; Rust: src/native/rust/engine */
/* Entry points (any thread that holds the census; both only read).
 *   dock_state_pins()                       session/world_hash.h at census setup, core/gate.c lua_dock_actor:
 *                                           X4's three evaluator functions unchanged
 *   dock_controller_state(c, object, out)   every census capture (session/world_hash.h),
 *                                           diagnostics/watches/motion_watch.h, core/gate.c lua_dock_actor */

/* Switches: none.
 * Status: none. The text is a census field: DOCKCTL_1 (377 characters) or UNDOCKCTL_1 (233).
 * session/join/join_world.h reads the same layout itself (join_dock_read). */

#include "determinism/flight/dock/types.h"

/* ---- Pins ---- */

/* Set once by the first caller of dock_state_pins (census or UI thread). */
static int dock_state_verified;

/* The layout read below is only valid for the evaluator code it was taken from. */
static int dock_state_pins(void) {
    if (!dock_state_verified) {
        if (!hash_ok(X4P(0xd6e810), 3856,
                     "8912c157e4d54e76b1a72b830f2c08bd43c7e155c32577c8e30bd9d122c1cf75") ||
            !hash_ok(X4P(0xd6e150), 660,
                     "e64ee51008d97447e33dc24ee6769f6e3a18af68d1f3c6ce597885f5ac54ee55") ||
            !hash_ok(X4P(0xd6fdf0), 2275,
                     "22d737103007e0e041ec43fd33ba5714a01b80aecc676e52778cc1cff2678cea")) {
            return 0;
        }
        dock_state_verified = 1;
    }
    return 1;
}

/* ---- Reading a controller ---- */

/* The controller's evaluator inputs as text into out; 0 when it is no dock controller of object or a value is
 * not finite. */
static int dock_controller_state(unsigned char *controller, void *object, char out[512]) {
    void *vtable, *owner;
    uint32_t vectors[14][4], animation;
    uint64_t time_bits;
    double time;
    unsigned char flags[2] = {0};
    if (!object || !read_local(controller, &vtable, 8) ||
        (vtable != X4P(DOCK_CONTROLLER_VTABLE) && vtable != X4P(UNDOCK_CONTROLLER_VTABLE))) {
        return 0;
    }
    int undock = vtable == X4P(UNDOCK_CONTROLLER_VTABLE);
    if (!x4_movement_controller_read_owner_at(controller, &owner, 8) || owner != object ||
        !x4_movement_controller_read_pose_at(controller, vectors[0], 64) ||
        !read_local(controller + 0x80, vectors[4], undock ? 64 : 128) ||
        (!undock && !x4_dock_movement_controller_read_initial_velocity_at(controller, vectors[12], 32)) ||
        !x4_movement_controller_read_start_time_at(controller, &time_bits, 8) ||
        !read_local(controller + (undock ? 0xc0 : 0x120), &animation, 4) ||
        !read_local(controller + (undock ? 0xc4 : 0x124), flags, undock ? 1 : 2) || flags[0] > 1 ||
        flags[1] > 1) {
        return 0;
    }
    memcpy(&time, &time_bits, 8);
    if (!isfinite(time)) {
        return 0;
    }
    unsigned count = undock ? 8 : 14;
    for (unsigned i = 0; i < count; i++) {
        for (unsigned j = 0; j < 3; j++) {
            float value;
            memcpy(&value, &vectors[i][j], 4);
            if (!isfinite(value)) {
                return 0;
            }
        }
    }
    int n = undock ? snprintf(out, 512, "UNDOCKCTL_1:%016llx:%08x:%02x:", (unsigned long long)time_bits,
                              animation, flags[0])
                   : snprintf(out, 512, "DOCKCTL_1:%016llx:%08x:%02x%02x:", (unsigned long long)time_bits,
                              animation, flags[0], flags[1]);
    for (unsigned i = 0; i < count; i++) {
        for (unsigned j = 0; j < 3; j++) {
            n += snprintf(out + n, 512 - (size_t)n, "%08x", vectors[i][j]);
        }
    }
    return n == (undock ? 233 : 377);
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/flight/dock/rust_check.h"
#endif
#else
#include "determinism/flight/dock/rust.h"
#endif
