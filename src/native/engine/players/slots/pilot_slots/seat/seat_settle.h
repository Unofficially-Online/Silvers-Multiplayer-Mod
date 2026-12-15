/* Refresh parked ships on the starting seat's clock and use the live pose for the take.
 * The player's own view may have populated the cached pose and refresh time on just one PC. */
/* Refresh the controller at the thread's time. Report 0 if still stale, 1 if settled and 2 if
 * an already current controller needed its timestamp replaced. */
static int pslot_nav_settle_at(unsigned char *controller, double now, uint32_t bank,
                               pslot_nav_refresh_fn refresh) {
    if (!controller || !refresh || bank > 1u || !isfinite(now)) {
        return 0;
    }
    uint32_t cursor;
    memcpy(&cursor, controller + PSLOT_NAV_CURSOR, 4);
    refresh(controller);
    uint32_t after;
    memcpy(&after, controller + PSLOT_NAV_CURSOR, 4);
    if (after != bank) {
        return 0;
    }
    if (cursor != bank) {
        return 1;
    }
    double stamp;
    memcpy(&stamp, controller + PSLOT_NAV_STAMP, 8);
    if (!memcmp(&stamp, &now, 8)) {
        return 1;
    }
    memcpy(controller + PSLOT_NAV_STAMP, &now, 8);
    return 2;
}
#include "players/slots/pilot_slots/seat/c_kept_settle.h"

/* Only the initial seat settles navigation. Late enrollment and respawns use their own paths. */
static int pslot_seat_start(unsigned k) {
    if (!pslot_seat_settle) {
        return pslot_seat(k);
    }
    pslot_nav_settle(k);
    const int live = pslot_seat_live_pose;
    pslot_seat_live_pose = 1;
    const int ok = pslot_seat_live(k);
    pslot_seat_live_pose = live;
    return ok;
}
