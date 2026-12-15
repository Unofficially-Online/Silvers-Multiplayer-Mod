/* Forward the entire mapped point, and record only calls for the watched ship. */
static void test_motion_queue_copy(unsigned char *odst, const unsigned char *osrc, size_t size) {
    unsigned char *stub = VirtualAlloc(NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    assert(stub);
    motion_order_emit(stub, (void *)motion_order_copy);
    FlushInstructionCache(GetCurrentProcess(), stub, 17);
    motion_order_row_t *old_ring = motion_order_ring, rows[2] = {0};
    const LONG64 old_rows = motion_order_rows;
    const unsigned old_count = motion_watch_count;
    const uint64_t old_id = motion_watch_saved[0];
    motion_watch_lookup_fn old_lookup = motion_watch_lookup;
    motion_watch_lookup = test_mw_lookup;
    motion_order_ring = rows;
    motion_order_rows = 0;
    motion_watch_count = 1;
    motion_watch_saved[0] = 0x7dd7c;
    memset(odst, 0, size);
    assert(test_oc_q_call(stub, odst, osrc, 9101, 9102) == odst && !memcmp(odst, osrc, 0x90));
    assert(!motion_order_rows);
    memset(odst, 0, size);
    assert(test_oc_q_call(stub, odst, osrc, 9102, 9101) == odst && !memcmp(odst, osrc, 0x90));
    assert(motion_order_rows == 1 && rows[0].ready == 1 && rows[0].saved == 0x7dd7c &&
           !memcmp(rows[0].point + 0x10, osrc + 0x20, 0x40));
    motion_watch_lookup = old_lookup;
    motion_order_ring = old_ring;
    motion_order_rows = old_rows;
    motion_watch_saved[0] = old_id;
    motion_watch_count = old_count;
    assert(VirtualFree(stub, 0, MEM_RELEASE));
}
