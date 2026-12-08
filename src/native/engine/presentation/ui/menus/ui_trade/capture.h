/* UI trade, part: a hooked export's call on this client's UI becomes one event; the 17
 * wrappers X4 calls at the entries. */

/* ---- Capture ---- */

/* A hooked call now is this client's UI, in a local phase, not the probe's own frame. */
static int uitrade_capture_now(void) {
    return uirep_capture_now() && !InterlockedCompareExchange(&rid_probe_frame, 0, 0);
}
static int uitrade_has_float(unsigned hook) {
    return strchr(uitrade_defs[hook].spec, 'f') != NULL;
}
/* X4's own function through the trampoline. */
static uint64_t uitrade_forward(unsigned hook, const uint64_t v[UITRADE_ARGS], float f) {
    if (uitrade_has_float(hook)) {
        ((void (*)(uint64_t, float))uitrade_tramp[hook])(v[0], f);
        return 0;
    }
    return ((uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))uitrade_tramp[hook])(
            v[0], v[1], v[2], v[3], v[4]);
}
/* Little-endian 32-bit values on the wire. */
static void uitrade_put32(unsigned char *out, uint32_t v) {
    for (unsigned b = 0; b < 4; b++) {
        out[b] = (unsigned char)(v >> (8 * b));
    }
}
static uint32_t uitrade_get32(const unsigned char *in) {
    uint32_t v = 0;
    for (unsigned b = 0; b < 4; b++) {
        v |= (uint32_t)in[b] << (8 * b);
    }
    return v;
}
/* A hooked export was called. Not this client's UI: X4's own (simulation, the probe, an apply). Else one
 * event, and the function does not run here: its effect arrives with the apply, on every client. Every one of
 * them is void. */
static uint64_t uitrade_hooked(unsigned hook, const uint64_t v[UITRADE_ARGS], float f) {
    if (!uitrade_capture_now()) {
        InterlockedIncrement64(&uitrade_passed);
        return uitrade_forward(hook, v, f);
    }
    unsigned char data[UIREP_EVENT_MAX];
    unsigned n = 0;
    const char *why = NULL;
    data[n++] = (unsigned char)hook;
    for (unsigned i = 0; uitrade_defs[hook].spec[i] && !why; i++) {
        uint64_t a = i < UITRADE_ARGS ? v[i] : 0;
        switch (uitrade_defs[hook].spec[i]) {
            case 'I':
                if (!a || !uirep_component(a) || !uirep_check_of(a)) {
                    why = "unmapped";
                } else {
                    uirep_put_ref(data + n, a);
                    n += UIREP_REF;
                }
                break;
            case 'u':
            case 'i':
                uitrade_put32(data + n, (uint32_t)a);
                n += 4;
                break;
            case 'b':
                data[n++] = (unsigned char)(a & 0xff) != 0;
                break;
            case 'f': {
                uint32_t bits = 0;
                memcpy(&bits, &f, 4);
                uitrade_put32(data + n, bits);
                n += 4;
                break;
            }
            case 's':
            case 'z': {
                const char *s = (const char *)(uintptr_t)a;
                size_t len = s ? strnlen(s, UIREP_STRING_MAX + 1) : 0;
                if (!s && uitrade_defs[hook].spec[i] == 'z') {
                    data[n++] = 0xff;
                    break;
                }
                if (!s || len > UIREP_STRING_MAX) {
                    why = "string";
                } else {
                    data[n++] = (unsigned char)len;
                    memcpy(data + n, s, len);
                    n += (unsigned)len;
                }
                break;
            }
            default:
                why = "spec";
                break;
        }
    }
    if (why) {
        InterlockedIncrement64(&uitrade_refused);
        uirep_note_refusal(uitrade_defs[hook].name, why);
        return 0;
    }
    if (uirep_push(UITRADE_OP_FFI, data, n)) {
        InterlockedIncrement64(&uitrade_captured);
    }
    return 0;
}
/* One wrapper per export: the entry's jump brings the export's index; UITRADE_WF for a float argument. */
#define UITRADE_W(n, h)                                                                         \
    static uint64_t uitrade_w_##n(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e) { \
        uint64_t v[UITRADE_ARGS] = {a, b, c, d, e};                                             \
        return uitrade_hooked(h, v, 0.0f);                                                      \
    }
#define UITRADE_WF(n, h)                             \
    static void uitrade_w_##n(uint64_t a, float f) { \
        uint64_t v[UITRADE_ARGS] = {a, 0, 0, 0, 0};  \
        uitrade_hooked(h, v, f);                     \
    }
UITRADE_W(trade_rule, UITRADE_H_TRADE_RULE)
UITRADE_W(buyable, UITRADE_H_BUYABLE)
UITRADE_W(sellable, UITRADE_H_SELLABLE)
UITRADE_W(buy_limit, UITRADE_H_BUY_LIMIT)
UITRADE_W(sell_limit, UITRADE_H_SELL_LIMIT)
UITRADE_W(clear_buy_limit, UITRADE_H_CLEAR_BUY_LIMIT)
UITRADE_W(clear_sell_limit, UITRADE_H_CLEAR_SELL_LIMIT)
UITRADE_W(add_ware, UITRADE_H_ADD_WARE)
UITRADE_W(remove_ware, UITRADE_H_REMOVE_WARE)
UITRADE_WF(price_factor, UITRADE_H_PRICE_FACTOR)
UITRADE_WF(build_price_factor, UITRADE_H_BUILD_PRICE_FACTOR)
UITRADE_W(build_method, UITRADE_H_BUILD_METHOD)
UITRADE_W(workforce, UITRADE_H_WORKFORCE)
UITRADE_W(supply_manual, UITRADE_H_SUPPLY_MANUAL)
UITRADE_W(loop_reserve, UITRADE_H_LOOP_RESERVE)
UITRADE_W(loop_reserve_clear, UITRADE_H_LOOP_RESERVE_CLEAR)
UITRADE_W(production_offers, UITRADE_H_PRODUCTION_OFFERS)
static void *const uitrade_wrappers[UITRADE_HOOKS] = {
        (void *)uitrade_w_trade_rule,         (void *)uitrade_w_buyable,
        (void *)uitrade_w_sellable,           (void *)uitrade_w_buy_limit,
        (void *)uitrade_w_sell_limit,         (void *)uitrade_w_clear_buy_limit,
        (void *)uitrade_w_clear_sell_limit,   (void *)uitrade_w_add_ware,
        (void *)uitrade_w_remove_ware,        (void *)uitrade_w_price_factor,
        (void *)uitrade_w_build_price_factor, (void *)uitrade_w_build_method,
        (void *)uitrade_w_workforce,          (void *)uitrade_w_supply_manual,
        (void *)uitrade_w_loop_reserve,       (void *)uitrade_w_loop_reserve_clear,
        (void *)uitrade_w_production_offers};
