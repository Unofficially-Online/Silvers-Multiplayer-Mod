/* Traffic rows, part: what a switch-on built (rows, diagnostic). */

/* ---- Switch-on rows (diagnostic, in 'view') ---- */

/* What a switch-on built, as policy rows written by rc_activate for an object that went from off to on:
 * site 113 the thread's random word when X4's switch-on returns (a, b = its low and high halves); site 117
 * the numbers of lanes and member entries; site 116 one row per lane (start, ordinal, a fold of its end). */
static uint64_t tp_thread_word(void) {
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    uint64_t word = 0;
    if (tls && tls[0]) {
        memcpy(&word, (unsigned char *)tls[0] + X4_OFF_THREAD_STATE_RNG_STATE, 8);
    }
    return word;
}
static void tp_build_dump(unsigned char *traffic) {
    if (tp_mode != TP_VIEW) {
        return;
    }
    const uint64_t word = tp_thread_word();
    const uint32_t at[3] = {(uint32_t)word, (uint32_t)(word >> 32), 0};
    rc_pick_note_full(0x113u, traffic, RC_OBJ_R12_TRAFFIC, 1, NULL, at);
    unsigned char **lanes = NULL, **end = NULL, *m0 = NULL, *m1 = NULL;
    uint64_t tree = 0;
    if (!read_local(traffic + 0x230, &lanes, 8) || !read_local(traffic + 0x238, &end, 8) || !lanes ||
        end < lanes || (size_t)(end - lanes) > 4096u) {
        return;
    }
    (void)read_local(traffic + 0x268, &m0, 8);
    (void)read_local(traffic + 0x270, &m1, 8);
    (void)read_local(traffic + 0x160, &tree, 8);
    const uint32_t n = (uint32_t)(end - lanes),
                   head[3] = {n, m1 >= m0 ? (uint32_t)((m1 - m0) / 0x28) : 0xffffffffu, (uint32_t)tree};
    rc_pick_note_full(0x117u, traffic, RC_OBJ_R12_TRAFFIC, 1, NULL, head);
    for (uint32_t i = 0; i < n && i < 1200u; i++) {
        unsigned char *lane = NULL;
        float a[4], b[4];
        uint32_t d = 0, w[3];
        if (!read_local(lanes + i, &lane, 8) || !lane || !read_local(lane + 0x10, a, 16) ||
            !read_local(lane + 0x20, b, 16)) {
            continue;
        }
        (void)read_local(lane + 0x110, &d, 4);
        memcpy(w, b, 12);
        const uint32_t ab[3] = {i, w[0] ^ (w[1] * 0x9e3779b1u) ^ (w[2] * 0x85ebca6bu), d};
        rc_pick_note_full(0x116u, traffic, RC_OBJ_R12_TRAFFIC, 1, a, ab);
    }
}
