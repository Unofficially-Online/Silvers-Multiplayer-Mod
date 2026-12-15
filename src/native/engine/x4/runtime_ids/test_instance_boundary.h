/* 18:09 load: six display instances on both clients, then a seventh before the seal on b and in the first
 * frame on a. Neither the boundary nor the following 64 shared IDs may depend on when the UI first shows
 * it. */
{
    static const uint32_t display[] = {0x3d2431, 0x7429dc, 0x80d42e, 0x8e26ca,
                                       0x86936c, 0xaf0fc0, 0xaf116a, 0xaefeaf};
    uint64_t next[2], digest[2], sim[2][64];
    const uint64_t digest0 = rid_digest;
    for (unsigned client = 0; client < 2; client++) {
        test_rid_process *p = client ? &b : &a;
        if (!client) {
            test_rid_use(&a, lists_b, lists_a);
        } else {
            test_rid_use(&b, lists_a, lists_b);
        }
        rid_digest = digest0;
        rid_sealed = 0;
        rid_before = rid_counts(p->map);
        for (unsigned i = 0; i < 7; ++i) {
            if (i == 6 && !client) {
                rid_sealed = 1;
            }
            const unsigned route = rid_route_of(display, 8);
            const uint64_t id = route == RID_ROUTE_UI ? rid_assign_ui(object) : test_rid_insert(p);
            assert(rid_local_of((uint32_t)id) == &rid_local[RID_ROUTE_UI]);
        }
        rid_sealed = 1;
        assert(rid_frame(1));
        next[client] = rid_next_id;
        digest[client] = rid_digest;
        for (unsigned i = 0; i < 64; ++i) {
            sim[client][i] = test_rid_insert(p);
        }
    }
    assert(next[0] == next[1] && digest[0] == digest[1] && !memcmp(sim[0], sim[1], sizeof(sim[0])));
}
