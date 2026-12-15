/* Verify both call sites and refuse a changed target on a mapped image. */
static void test_shape_direct_image(void) {
    assert(!memcmp(X4P(0x14bad28), "\x40\xf6\xc7\x10\x74\x29", 6));
    assert(!memcmp(X4P(0x14bad2e),
                   "\x48\x8b\x44\x24\x68\x48\x89\x44\x24\x28\x89\x7c\x24\x30"
                   "\xc7\x44\x24\x34\x03\x00\x00\x00\x48\x8d\x54\x24\x28\x48\x8b\xcd",
                   30));
    assert(X4P(SORDER_DIRECT_CALL)[0] == 0xe8 &&
           X4REL(SORDER_DIRECT_CALL + 5u, *(int32_t *)(X4P(SORDER_DIRECT_CALL + 1))) == SORDER_DIRECT);
    assert(sorder_direct_target() == (sorder_direct_fn)(void *)(X4P(SORDER_DIRECT)) &&
           sorder_shape_loader().direct == sorder_direct_target());
    assert(!sorder_native_loader().direct);   /* character_play and anim_load: the queued load */
    sorder_direct_env = 2;
    assert(!sorder_shape_loader().direct);
    sorder_direct_env = 0;   /* X4LAN_SHAPE_DIRECT=0: queued */
    /* The loader thread calls the same target for queued work. */
    assert(X4P(0x14dc8c0)[0] == 0xe8 && X4REL(0x14dc8c5u, *(int32_t *)(X4P(0x14dc8c1))) == SORDER_DIRECT);
    X4P(SORDER_DIRECT_CALL + 1)[0] ^= 1;
    assert(!sorder_direct_target());
    X4P(SORDER_DIRECT_CALL + 1)[0] ^= 1;
}
