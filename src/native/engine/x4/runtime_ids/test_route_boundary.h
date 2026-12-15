/* The two loads create three shared highway junctions, then display 14 route junctions on
 * opposite sides of the seal. The next 20 shared IDs and the first boundary digest must agree. */
{
    static const uint32_t highway[] = {0x5c0017, 0x5f5260, 0x5f5ab0, 0x5f3290},
                          shown[] = {0x5c0017, 0x5c7a99, 0x5c7d57, 0x5c8435, 0x5ca2d6,
                                     0xde47fe, 0xde6569, 0xdbbb35, 0x121c225},
                          course[] = {0x5c0017, 0x5c7a99, 0x5c805b, 0x5c8435, 0x5ca2d6,
                                      0xa32fe3, 0xde4874, 0xde6569, 0x121c225};
    uint64_t next[2], digest[2], old_next[2], sim[2][20];
    const uint64_t digest0 = rid_digest;
    for (unsigned client = 0; client < 2; client++) {
        test_rid_process *p = client ? &b : &a;
        if (!client) {
            test_rid_use(&a, lists_b, lists_a);
        } else {
            test_rid_use(&b, lists_a, lists_b);
        }
        rid_digest = digest0;
        const rid_counts_t before = rid_counts(p->map);
        unsigned old_rule = 0;
        rid_sealed = 0;
        for (unsigned i = 0; i < 3; i++) {
            assert(rid_route_of(highway, 4) == RID_ROUTE_SHARED);
            assert(test_rid_insert(p));
        }
        for (unsigned pass = 0; pass < 2; pass++) {
            if (pass) {
                rid_sealed = 1;
            }
            /* the seal: the load's boot frames are over */
            if (pass != (client ? 0u : 1u)) {
                continue;
            }
            for (unsigned i = 0; i < 14; i++) {
                const uint32_t *f = i % 2 ? shown : course;
                assert(rid_route_of(f, 9) == RID_ROUTE_UI);
                const uint64_t id = rid_assign_ui(object);
                assert(rid_local_of((uint32_t)id) == &rid_local[RID_ROUTE_UI]);
                assert(rid_remove(p->map, id) & 1u);
                /* the route search frees its Junctions before it returns */
                old_rule += !rid_sealed;
            }
        }
        for (unsigned i = 0; i < 20; i++) {
            sim[client][i] = test_rid_insert(p);
        }
        rid_before = before;
        assert(rid_frame(5));
        next[client] = rid_next_id;
        digest[client] = rid_digest;
        old_next[client] = rid_next_id + old_rule;
        /* the shared list one slot further per load Junction */
    }
    assert(next[0] == next[1] && digest[0] == digest[1] && !memcmp(sim[0], sim[1], sizeof(sim[0])));
    assert(old_next[1] == old_next[0] + 14u);
}
