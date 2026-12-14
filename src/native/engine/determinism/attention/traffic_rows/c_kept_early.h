/* Traffic rows, part: the early queue branch for the region camera. */

/* rdx = rbx (the entry found), r8 = r14 (the tree's header), al = tq_tracked(rcx), then the native branch. */
static unsigned tq_early_stub_bytes(unsigned char *p) {
    static const unsigned char head[] = {0x48, 0x89, 0xda, 0x4d, 0x89, 0xf0, 0x48, 0xb8};
    static const unsigned char mid[] = {0xff, 0xd0, 0x84, 0xc0, 0x74, 0x0e, 0xff, 0x25, 0, 0, 0, 0};
    static const unsigned char jump[] = {0xff, 0x25, 0, 0, 0, 0};
    void *fn = (void *)tq_tracked, *yes = X4P(TQ_EARLY_TRACKED), *no = X4P(TQ_EARLY_UNTRACKED);
    unsigned n = 0;
    memcpy(p + n, head, sizeof(head));
    n += sizeof(head);
    memcpy(p + n, &fn, 8);
    n += 8;
    memcpy(p + n, mid, sizeof(mid));
    n += sizeof(mid);
    memcpy(p + n, &yes, 8);
    n += 8;
    memcpy(p + n, jump, sizeof(jump));
    n += sizeof(jump);
    memcpy(p + n, &no, 8);
    n += 8;
    return n;
}
