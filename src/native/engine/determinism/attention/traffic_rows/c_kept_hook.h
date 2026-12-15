/* The hook is shared by C and Rust builds. */
static unsigned tp_hook_stub_bytes(unsigned char *p) {
    return x4_traffic_hook_bytes(p, &tp_render_state.skip, &tp_render_state.only, X4P(TP_HOOK_CALL),
                                 X4P(TP_HOOK_AFTER));
}
