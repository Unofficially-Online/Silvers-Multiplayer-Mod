/* The pins the reads stand on (the lookup, the dock controller's layout): checked once, at the first step. */
static int mdg_arm(void) {
    if (mdg.armed) {
        return 1;
    }
    if (mdg_find == mdg_find_native) {
        mdg_stage = "pins";
        if (!hash_ok(X4P(MDG_FIND), 184,
                     "3209f7be0616de6d0ecc20ce3cfd82fd16d0524c09635d86995210598b0a5f36") ||
            !dock_state_pins()) {
            return 0;
        }
    }
    char mode[2];
    mdg.index = 0;
    if (GetEnvironmentVariableA("X4MP_MOTION_INDEX", mode, sizeof(mode)) == 1 &&
        (mode[0] == '1' || mode[0] == '2')) {
        mdg.index = (unsigned)(mode[0] - '0');
    }
    mdg.armed = 1;
    return 1;
}
