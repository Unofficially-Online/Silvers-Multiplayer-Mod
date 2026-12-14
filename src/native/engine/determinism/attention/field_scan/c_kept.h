/* Field scan, part kept in C in both builds: the per-thread capsule lists live on the process heap, and
 * the core has no heap calls yet (RESHAPE/CORE-REQUESTS.md "field_scan"). The Rust module calls these by
 * their C names. */

/* Every thread context's capsule list back to the heap (before the contexts are zeroed). */
static void fsc_shapes_free(void) {
    for (unsigned i = 0; i < FSC_CTXS; i++) {
        if (fsc_ctxs[i].shape) {
            HeapFree(GetProcessHeap(), 0, fsc_ctxs[i].shape);
        }
    }
}
