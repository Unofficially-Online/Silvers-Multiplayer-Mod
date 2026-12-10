/* Player navigation upkeep, kept C part (included by nav_player.h in the C build and by rust.h in the Rust
 * build): the pins of the frame update's head, branch, tests and call (X4EXPECT byte compares). */

static int nav_player_pins(void) {
    unsigned char branch[sizeof(nav_player_branch)], tests[sizeof(nav_player_tests)],
            call[sizeof(nav_player_call)];
    return hash_ok(X4P(NAV_PLAYER_MOVE), NAV_PLAYER_HEAD, NAV_PLAYER_HEAD_SHA) &&
           read_local(X4P(NAV_PLAYER_BRANCH), branch, sizeof(branch)) &&
           !memcmp(branch, X4EXPECT(NAV_PLAYER_BRANCH, nav_player_branch, sizeof(branch)), sizeof(branch)) &&
           read_local(X4P(NAV_PLAYER_TESTS), tests, sizeof(tests)) &&
           !memcmp(tests, X4EXPECT(NAV_PLAYER_TESTS, nav_player_tests, sizeof(tests)), sizeof(tests)) &&
           read_local(X4P(NAV_PLAYER_CALL), call, sizeof(call)) &&
           !memcmp(call, X4EXPECT(NAV_PLAYER_CALL, nav_player_call, sizeof(call)), sizeof(call));
}
