/* Interrupt, kept C in both builds: the thread's RNG word (34 C users across the engine; the Rust module
 * reads it as x4::tls::random_word_address()). Included between interrupt_faults.h and interrupt_origin.h,
 * where determinism/scripts/interrupt.h always defined it. */

/* The thread's RNG word in X4's thread data; NULL on a thread without it. */
static uint64_t *interrupt_rng(void) {
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    return tls && tls[0] ? (uint64_t *)((unsigned char *)tls[0] + X4_OFF_THREAD_STATE_RNG_STATE) : NULL;
}
