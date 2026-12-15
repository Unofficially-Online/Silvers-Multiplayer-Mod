/* Only renderer-owned time holds must be undone after the native call. */
static void test_tp_render(unsigned char *network, unsigned char *object) {
    const double before = 5.0;
    double after;
    const LONG64 render_stubs = rc_stub_calls[TP_RENDER_CALL];
    memcpy(object + X4_OFF_MASS_TRAFFIC_OBJECT_LAST_UPDATE_TIME, &before, 8);
    tp_render(network, test_rc_zone, NULL);
    memcpy(&after, object + X4_OFF_MASS_TRAFFIC_OBJECT_LAST_UPDATE_TIME, 8);
    assert(test_tp_calls == 8 && test_tp_hook.time == TP_E8_HELD && after == 5.0 &&
           tp_render_state.calls == 1 && tp_render_state.held == 1 && !tp_render_state.full);
    assert(test_tp_hook.only == 1 &&
           !test_tp_inside); /* a render thread: no pass thread, the hook stub skips it */
    const double held = TP_E8_HELD;
    memcpy(object + X4_OFF_MASS_TRAFFIC_OBJECT_LAST_UPDATE_TIME, &held,
           8); /* already held by another render call: left to it */
    tp_render(network, test_rc_zone, NULL);
    memcpy(&after, object + X4_OFF_MASS_TRAFFIC_OBJECT_LAST_UPDATE_TIME, 8);
    assert(test_tp_calls == 9 && after == 99.0 && tp_render_state.calls == 2 && tp_render_state.held == 1);
    memcpy(object + X4_OFF_MASS_TRAFFIC_OBJECT_LAST_UPDATE_TIME, &before, 8);
    tp_thread = GetCurrentThreadId(); /* the pass's own thread: as natively */
    tp_render(network, test_rc_zone, NULL);
    memcpy(&after, object + X4_OFF_MASS_TRAFFIC_OBJECT_LAST_UPDATE_TIME, 8);
    assert(test_tp_calls == 10 && test_tp_hook.time == 5.0 && after == 99.0 && tp_render_state.calls == 2);
    tp_thread = 0;
    tp_mode = TP_OBSERVE;
    memcpy(object + X4_OFF_MASS_TRAFFIC_OBJECT_LAST_UPDATE_TIME, &before,
           8); /* 'observe': the render pass is untouched */
    tp_render(network, test_rc_zone, NULL);
    memcpy(&after, object + X4_OFF_MASS_TRAFFIC_OBJECT_LAST_UPDATE_TIME, 8);
    assert(test_tp_calls == 11 && test_tp_hook.time == 5.0 && after == 99.0 && tp_render_state.calls == 2);
    tp_mode = TP_VIEW;
    assert(rc_stub_calls[TP_RENDER_CALL] == render_stubs + 4);
    test_tp_calls = 7;
    tp_render_state.only = 0;
}
static void test_tp_hook_code(void) {
    unsigned char code[128];
    void *word;
    assert(tp_hook_stub_bytes(code) == 88 && !memcmp(code, "\x41\x0f\x28\xd4\x48\x8b\xd6\x49\xbb", 9));
    memcpy(&word, code + 9, 8);
    assert(word == &tp_render_state.skip);
    assert(code[17] == 0x49 && code[18] == 0xba);
    memcpy(&word, code + 19, 8);
    assert(word == &tp_render_state.only);
    assert(!memcmp(code + 27, "\x45\x8b\x1b\x45\x8b\x12\x65\x44\x3b\x1c\x25\x48\0\0\0\x74\x1e",
                   17)); /* je skip (74) */
    assert(!memcmp(code + 44, "\x45\x85\xd2\x74\x0b\x65\x44\x3b\x14\x25\x48\0\0\0\x75\x0e",
                   16)); /* je call (60), jne skip */
    assert(!memcmp(code + 60, "\xff\x25\0\0\0\0", 6) && !memcmp(code + 74, "\xff\x25\0\0\0\0", 6));
    assert(44 + 0x1e == 74 && 49 + 0x0b == 60 && 60 + 0x0e == 74);
    memcpy(&word, code + 66, 8);
    assert(word == X4P(TP_HOOK_CALL));
    memcpy(&word, code + 80, 8);
    assert(word == X4P(TP_HOOK_AFTER));
}
