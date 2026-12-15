#ifndef X4_UI_NAV_VIEW_H
#define X4_UI_NAV_VIEW_H
/* The processing module draws a route to a docked player's station. Its lookup can read
 * an existing octree. Only a simulation request may start a missing one in deadline or agreed
 * mode. Match the whole argument and call block before changing the one-byte ask flag. */
#define NOCT_VIEW_ASK 0x5797abu
static const unsigned char noct_view_ask_block[19] = {0x41, 0xb0, 0x01, 0x48, 0x8d, 0x95, 0x60,
                                                      0x03, 0x00, 0x00, 0x48, 0x8b, 0xcb, 0xff,
                                                      0x90, 0xd8, 0x1b, 0x00, 0x00};
#ifndef X4MP_RUST_NAV_OCTREE /* Rust: nav_octree's sites_update.rs (the facts nav_view.view_ask_call) */
/* 0 native (asks), 1 ours (does not ask), -1 anything else. */
static int noct_view_ask_state(void) {
    unsigned char now[sizeof(noct_view_ask_block)];
    if (!image || !read_local(X4P(NOCT_VIEW_ASK), now, sizeof(now)) ||
        memcmp(now + 3, noct_view_ask_block + 3, sizeof(now) - 3) || now[0] != 0x41 || now[1] != 0xb0) {
        return -1;
    }
    return now[2] == 0x01 ? 0 : now[2] == 0x00 ? 1 : -1;
}
static int noct_view_ask_patch(int on) {
    static const unsigned char ask[1] = {0x01}, none[1] = {0x00};
    return view_cas_bytes(NOCT_VIEW_ASK + 2, on ? ask : none, on ? none : ask, 1);
}
#endif
#endif
