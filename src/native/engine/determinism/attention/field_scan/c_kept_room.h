/* Field scan, part kept in C in both builds: a thread context's capsule list grown on the process heap
 * (the core has no heap calls yet: RESHAPE/CORE-REQUESTS.md "field_scan"). The Rust module calls it by
 * its C name. */

/* Room for a fill's capsules (kept by the thread's context; what it held is not needed again). */
static int fsc_room(fsc_ctx_t *c, size_t shapes) {
    if (shapes <= c->room) {
        return 1;
    }
    size_t room = c->room ? c->room : 256u;
    while (room < shapes) {
        room *= 2u;
    }
    fsc_shape_t *const fresh = (fsc_shape_t *)HeapAlloc(GetProcessHeap(), 0, room * sizeof(*fresh));
    if (!fresh) {
        return 0;
    }
    if (c->shape) {
        HeapFree(GetProcessHeap(), 0, c->shape);
    }
    c->shape = fresh;
    c->room = (unsigned)room;
    return 1;
}
