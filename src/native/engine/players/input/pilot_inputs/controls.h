/* Pilot inputs, part: parking X4's local controls with one share of its control deactivation count. */

/* ---- Parking ---- */

/* One share of X4's control deactivation count, held as X4's own UI views hold theirs. While any share is
 * held, X4 keeps the PlayerController's input contexts unrequested: flight control stays 0 and only the
 * Steering model moves the ship. Menus and the map add their own shares on top, a UI hold. Every pass checks
 * flight control and the authority predicate; a lost share is taken again at once. */
/* The requests byte is set first, so the refresh withdraws whatever requests stand: another slot's seat may
 * have asked for them in this process. */
#ifndef X4MP_RUST_PILOT_INPUTS /* Rust: controls_apply.rs */
static void pilot_controls_withdraw(pilot_refresh_fn refresh, const unsigned char *contexts, int present) {
    *(volatile unsigned char *)contexts = 1;
    refresh((char)(present != 0));
}
static int pilot_controls_take(pilot_refresh_fn refresh, uint32_t *counter, const unsigned char *contexts,
                               int present) {
    uint32_t count = 0;
    unsigned char requested = 1;
    if (pilot_controls_owned || !refresh || !read_local(counter, &count, 4) || count == UINT32_MAX) {
        return 0;
    }
    *(volatile uint32_t *)counter = count + 1;
    pilot_controls_withdraw(refresh, contexts, present); /* the native view pattern, once */
    if (!read_local(counter, &pilot_controls_seen, 4) || pilot_controls_seen != count + 1 ||
        !read_local(contexts, &requested, 1) || requested) {
        *(volatile uint32_t *)counter = count;
        refresh((char)(present != 0));
        return 0;
    }
    pilot_controls_owned = 1;
    pilot_controls_base = count;
    pilot_controls_counter_ptr = counter;
    pilot_controls_present = present;
    return 1;
}
/* One pass inside the window: 1 = parked (possibly under a UI hold), 0 = the
 * PlayerController would move the ship in this frame. */
static int pilot_controls_check(pilot_refresh_fn refresh, uint32_t *counter, const unsigned char *contexts,
                                const unsigned char *flight, pilot_authority_fn authority, void *controller,
                                int present) {
    uint32_t count = 0;
    unsigned char requested = 0, control = 1;
    if (!pilot_controls_owned || !read_local(counter, &count, 4) || !read_local(contexts, &requested, 1) ||
        !read_local(flight, &control, 1)) {
        return 0;
    }
    pilot_controls_seen = count;
    pilot_controls_contexts = requested;
    pilot_controls_flight = control;
    pilot_controls_present = present;
    if (control) {
        return 0; /* flight control is back: the controller owns motion */
    }
    if (!count) { /* a foreign path removed our share: take it again */
        *(volatile uint32_t *)counter = 1;
        pilot_controls_withdraw(refresh, contexts, present);
        InterlockedIncrement64(&pilot_controls_retakes);
        if (!read_local(counter, &count, 4) || !count || !read_local(contexts, &requested, 1)) {
            return 0;
        }
        pilot_controls_seen = count;
        pilot_controls_contexts = requested;
        pilot_controls_base = 0;
    }
    if (requested) { /* requests back while held: remove them again */
        refresh((char)(present != 0));
        InterlockedIncrement64(&pilot_controls_refreshes);
        if (!read_local(contexts, &requested, 1) || requested) {
            return 0;
        }
        pilot_controls_contexts = 0;
    }
    if (count > pilot_controls_base + 1) {
        InterlockedIncrement64(&pilot_controls_ui_passes);
    }
    if (authority && controller) {
        pilot_controls_authority = authority(controller) != 0;
        if (!pilot_controls_authority) {
            return 0;
        }
    }
    return 1;
}
/* Our share only; a UI still holding its own share keeps controls parked. */
static void pilot_controls_release(pilot_refresh_fn refresh, uint32_t *counter, int present) {
    uint32_t count = 0;
    if (!pilot_controls_owned || !refresh || !read_local(counter, &count, 4)) {
        return;
    }
    if (count) {
        *(volatile uint32_t *)counter = count - 1;
        refresh((char)(present != 0));
    }
    pilot_controls_owned = 0;
    pilot_controls_counter_ptr = NULL;
}
/* Capture side: a menu, the map or another view holds controls on this client. */
static int pilot_controls_ui_hold(void) {
    uint32_t count = 0;
    return pilot_controls_owned && pilot_controls_counter_ptr &&
           read_local(pilot_controls_counter_ptr, &count, 4) && count > pilot_controls_base + 1;
}
#endif
/* X4's PlayerController (pass.h); pilot_native and pilot_stock call it. */
#ifndef X4MP_RUST_PILOT_INPUTS /* Rust: state.rs */
static unsigned char *pilot_player_controller(void);
#endif
