/* Absolute jump used by the navigation, path pass and spline stubs. */
static void spo_jump_to(unsigned char *at, const void *target) {
    static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
    memcpy(at, jump, 6);
    memcpy(at + 6, &target, 8);
}
