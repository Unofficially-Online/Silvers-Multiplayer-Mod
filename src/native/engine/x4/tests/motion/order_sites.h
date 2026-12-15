/* Verify callers, a synthetic call and the queue pins on both mapped images. */
static void test_motion_order_origin(void) {
    uint32_t frames[3] = {MOTION_ORDER_SITE + 5, 0x6e0c77, 0x109fe83}, chain[2];
    assert(motion_order_origin(chain, frames) == 0x6e0c72 && chain[0] == 0x6e0c77 && chain[1] == 0x109fe83);
    frames[1] = 0x6e05b4;
    assert(motion_order_origin(chain, frames) == 0x6e05af && chain[0] == 0x6e05b4);
    frames[1] = 0xffffffffu;
    assert(!motion_order_origin(chain, frames) && chain[0] == 0xffffffffu);
    frames[0] = 0x6e05b4;
    frames[1] = 0x109e8b5;
    assert(!motion_order_origin(chain, frames) && chain[1] == 0xffffffffu);
}
static void test_motion_order_synthetic_call(void) {
    assert(motion_order_state() < 0);
    X4P(MOTION_ORDER_SITE)[0] = 0xe8;
    int32_t disp = motion_order_rel(MOTION_ORDER_SITE, X4P(MOTION_ORDER_COPY));
    memcpy(X4P(MOTION_ORDER_SITE) + 1, &disp, 4);
    assert(motion_order_state() == 0);
    assert(!motion_order_pins() && !motion_target_pins() && !motion_order_arm() && !motion_order_installed);
    memset(X4P(MOTION_ORDER_SITE), 0, 5);
}
static void test_motion_order_image_sites(void) {
    /* The common AI point queue, copy call and target must all be original. */
    assert(motion_order_state() == 0 && motion_order_pins());
    X4P(0xeadf50)[0] ^= 1;
    assert(!motion_order_pins());
    X4P(0xeadf50)[0] ^= 1;
    X4P(MOTION_ORDER_COPY + 6)[0] ^= 1;
    assert(!motion_order_pins());
    X4P(MOTION_ORDER_COPY + 6)[0] ^= 1;
    X4P(MOTION_ORDER_SITE + 1)[0] ^= 1;
    assert(motion_order_state() < 0 && !motion_order_pins());
    X4P(MOTION_ORDER_SITE + 1)[0] ^= 1;
    assert(motion_order_pins());
}
