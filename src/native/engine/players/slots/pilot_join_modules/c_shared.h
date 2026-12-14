static unsigned pjoin_ship_adopt; /* bit i: slot i+1's ship on the session is not the one resolved here */

#ifdef X4_RUST_BRIDGE
/* The Rust saver's scratch record uses the same C type as the C saver's local static. */
static inline pjoin_m5 *pjoin_m5_buffer(void) {
    static pjoin_m5 m;
    return &m;
}
#endif
