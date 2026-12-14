/* Give the DLL its public names and the tests their static entry points. The generated shell
 * declares the prefixed Rust functions, then aliases the names below to them. */
#undef x4gate_start
#undef x4gate_wire
#undef x4gate_lookahead
#undef x4gate_report
#undef x4gate_poll
#undef x4gate_stop

GATE_EXPORT int x4gate_start(unsigned slot, unsigned port, const char *token, unsigned timeout,
                             const char *initial_digest) {
    return x4gateapi_x4gate_start(slot, port, token, timeout, initial_digest);
}
GATE_EXPORT int x4gate_wire(unsigned version, unsigned clients) {
    return x4gateapi_x4gate_wire(version, clients);
}
GATE_EXPORT int x4gate_lookahead(unsigned k) {
    return x4gateapi_x4gate_lookahead(k);
}
GATE_EXPORT int x4gate_report(uint64_t tick, const char *hash) {
    return x4gateapi_x4gate_report(tick, hash);
}
GATE_EXPORT int x4gate_poll(gate_stats *out) {
    return x4gateapi_x4gate_poll(out);
}
GATE_EXPORT int x4gate_stop(void) {
    return x4gateapi_x4gate_stop();
}
