/* Traffic rows, part: the conditional hook call for the region camera. */

/* 0x8abd6f: the two replaced moves, then past the slot-16 hook when this thread is in an 'observe' pass (r11
 * is dead here). */
static unsigned tp_hook_stub_bytes(unsigned char *p) {
    static const unsigned char head[] = {0x41, 0x0f, 0x28, 0xd4, 0x48, 0x8b, 0xd6, 0x49, 0xbb};
    static const unsigned char mid[] = {0x45, 0x8b, 0x1b, 0x65, 0x44, 0x3b, 0x1c, 0x25, 0x48, 0,
                                        0,    0,    0x74, 0x0e, 0xff, 0x25, 0,    0,    0,    0};
    static const unsigned char jump[] = {0xff, 0x25, 0, 0, 0, 0};
    void *flag = (void *)&tp_hook_thread, *call = X4P(TP_HOOK_CALL), *after = X4P(TP_HOOK_AFTER);
    unsigned n = 0;
    memcpy(p + n, head, sizeof(head));
    n += sizeof(head);
    memcpy(p + n, &flag, 8);
    n += 8;
    memcpy(p + n, mid, sizeof(mid));
    n += sizeof(mid);
    memcpy(p + n, &call, 8);
    n += 8;
    memcpy(p + n, jump, sizeof(jump));
    n += sizeof(jump);
    memcpy(p + n, &after, 8);
    n += 8;
    return n;
}
