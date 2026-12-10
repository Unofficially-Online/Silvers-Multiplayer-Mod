/* UI construct, part kept in C in both builds: X4's construction ID counter and its lock as C pointers,
 * for ui_build's receipt and the tests (the Rust reaches the same words through image::address_in).
 * Included by arming.h at this spot. */

/* X4's counter and its lock. */
static volatile uint64_t *uicons_cid_counter(void) {
    return (volatile uint64_t *)(X4B(pnat_base, UICONS_CID_COUNTER));
}
/* The lock: the tests take it (ui_build uses only the counter). */
__attribute__((unused)) static CRITICAL_SECTION *uicons_cid_lock(void) {
    return (CRITICAL_SECTION *)(void *)(X4B(pnat_base, UICONS_CID_LOCK));
}
