/* UI lazy, C in both builds: the rows' ring (VirtualAlloc'd at the arming) and the rows written. */
static ul_row_t *ul_ring;
static volatile LONG64 ul_rows;
/* The rows' ring, allocated once: the Rust build's arming calls it (the C build's install.h allocates it
 * itself; unused there, so inline). */
static inline void ul_ring_alloc(void) {
    if (!ul_ring) {
        ul_ring = VirtualAlloc(NULL, sizeof(ul_row_t) * UL_RING, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        SESSION_BUFFER(ul_ring);
    }
}
