/* x4/builds.h's map and its memo (x4_rva_memo, x4_rva900_memo): every segment of every later build answers the same
 * the first time (the search) and every time after it (the memo), both ways; the build is part of the key, so 9.00's own
 * answers stay 9.00's; an RVA no segment holds maps to itself, is counted and is not kept. */
static void test_build_map(void) {
    const unsigned saved = x4_build;
    const LONG unmapped = x4_unmapped, unmapped_back = x4_unmapped_back;
    const uint32_t first = x4_unmapped_first, first_back = x4_unmapped_back_first;
    unsigned asked = 0, gaps = 0;
    for (unsigned build = 1; build < X4_BUILDS; build++) {
        const x4_build_info *b = &x4_builds[build];
        for (unsigned round = 0; round < 2; round++) {
            for (unsigned i = 0; i < b->rows; i++) {
                const x4_segment *s = &b->forward[i];
                const uint32_t points[3] = {s->start, s->end - 1u, s->start + (s->end - s->start) / 2u};
                for (unsigned j = 0; j < 3; j++) {
                    if (points[j] < 0x1000u || points[j] >= b->image_size) {
                        continue;
                    }
                    const size_t want = (size_t)((int64_t)points[j] + s->delta);
                    x4_build = build;
                    assert(x4_rva(points[j]) == want &&
                           x4_rva(points[j]) == want); /* the search, then the memo */
                    assert(x4_rva900(want) == points[j] && x4_rva900(want) == points[j]);
                    assert(image + x4_rva(points[j]) == X4P(points[j]));
                    x4_build = 0;
                    assert(x4_rva(points[j]) == points[j] &&
                           x4_rva900(points[j]) == points[j]); /* 9.00: its own RVA */
                    ++asked;
                }
                if (round == 0 && i + 1u < b->rows && s->end < b->forward[i + 1u].start &&
                    s->end >= 0x1000u && s->end < b->image_size) {
                    x4_build = build;
                    const LONG before = x4_unmapped;
                    assert(x4_rva(s->end) == s->end && x4_rva(s->end) == s->end &&
                           x4_unmapped == before + 2); /* not kept */
                    ++gaps;
                }
            }
        }
        /* a key of another build in the same word is not an answer */
        x4_build = build;
        const size_t rva = b->forward[0].start, mapped = x4_rva(rva);
        const uint32_t key = x4_memo_key(rva);
        x4_rva_memo[X4_MEMO_SLOT(key)] = ((uint64_t)(key ^ 0x10000000u) << 32) | 0x1234u;
        assert(x4_rva(rva) == mapped);
        x4_rva_memo[X4_MEMO_SLOT(key)] = 0;
        assert(x4_rva(rva) == mapped);
    }
    x4_build = saved;
    x4_unmapped = unmapped;
    x4_unmapped_back = unmapped_back;
    x4_unmapped_first = first;
    x4_unmapped_back_first = first_back;
    printf("build map and its memo PASS (%u points, %u gaps)\n", asked, gaps);
    assert(asked);
}
