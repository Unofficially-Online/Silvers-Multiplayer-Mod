/* Price owner's site table (x4/price_owner/sites.h, synthetic): every load is X4's 7-byte rdx load of its
 * player faction global, read by one of the three stubs; each keep puts the player in the register its stub
 * reads (r13, r14, rsi = player + the lists); the lookup's entry stub keeps the caller's registers; each
 * menu price site starts with the buyer load (mov r8, [rsi]) and moves a whole next instruction. */
static void test_pown_sites(void) {
    unsigned per_stub[3] = {0, 0, 0};
    for (unsigned i = 0; i < POWN_SITES; i++) {
        const pown_site *s = &pown_sites[i];
        const int32_t disp = (int32_t)((uint32_t)s->bytes[3] | (uint32_t)s->bytes[4] << 8 |
                                       (uint32_t)s->bytes[5] << 16 | (uint32_t)s->bytes[6] << 24);
        assert(s->bytes[0] == 0x48 && s->bytes[1] == 0x8b && s->bytes[2] == 0x15);
        assert((uint32_t)((int64_t)s->rva + POWN_SITE_SIZE + disp) == POWN_X4_FACTION);
        assert(s->stub == POWN_STUB_R13 || s->stub == POWN_STUB_R14 || s->stub == POWN_STUB_RSI);
        per_stub[s->stub / POWN_STUB_R14]++;
    }
    assert(per_stub[0] == 5 && per_stub[1] == 2 && per_stub[2] == 2);
    /* mov r13, rcx; mov r14, rcx; lea rsi, [rcx + POWN_LISTS] */
    assert(pown_keeps[0].bytes[0] == 0x4c && pown_keeps[0].bytes[2] == 0xe9);
    assert(pown_keeps[1].bytes[0] == 0x4c && pown_keeps[1].bytes[2] == 0xf1);
    assert(pown_keeps[2].bytes[2] == 0xb1 &&
           ((uint32_t)pown_keeps[2].bytes[3] | (uint32_t)pown_keeps[2].bytes[4] << 8 |
            (uint32_t)pown_keeps[2].bytes[5] << 16) == POWN_LISTS);
    /* a stub's frame keeps rsp 16-aligned at its call: X4's call (8) and six pushes (48) and the frame */
    assert((8u + 48u + POWN_FRAME_SITE) % 16u == 0 && POWN_FRAME_SITE >= 0x20u + 6u * 16u);
    /* the lookup's entry stub: seven pushes (rdx too), rcx saved fifth from the frame's end; X4's moved first
     * instruction is a whole one (mov [rsp+8], rbx) */
    assert((8u + 56u + POWN_FRAME_ENTRY) % 16u == 0 && POWN_FRAME_ENTRY >= 0x20u + 6u * 16u);
    assert(POWN_ENTRY_RCX == POWN_FRAME_ENTRY + 5u * 8u && POWN_LOOKUP_MOVED == 5u);
    assert(pown_lookup_bytes[0] == 0x48 && pown_lookup_bytes[1] == 0x89 && pown_lookup_bytes[2] == 0x5c &&
           pown_lookup_bytes[3] == 0x24 && pown_lookup_bytes[4] == 0x08);
    assert(POWN_STUB_R14 - POWN_STUB_R13 >= 0x75u && POWN_STUB_LOOKUP - POWN_STUB_RSI >= 0x75u);
    /* the price stubs: the entry stub's frame (seven pushes), r8 saved fourth from the frame's end; each
     * after the lookup's, in the page */
    assert(POWN_PRICE_R8 == POWN_FRAME_ENTRY + 3u * 8u && POWN_STUB_PRICE - POWN_STUB_LOOKUP >= 0x80u);
    assert(POWN_STUB_PRICE + POWN_PRICES * POWN_STUB_STEP <= POWN_PAGE && POWN_STUB_STEP >= 0x80u);
    for (unsigned i = 0; i < POWN_PRICES; i++) {
        const pown_price *c = &pown_prices[i];
        assert(c->bytes[0] == 0x4c && c->bytes[1] == 0x8b && c->bytes[2] == 0x06); /* mov r8, [rsi] */
        assert(c->moved >= 5u && c->moved <= POWN_PRICE_SIZE);
    }
    assert(pown_prices[0].moved == 8u && pown_prices[0].bytes[3] == 0xba && pown_prices[0].bytes[4] == 0x01);
    assert(pown_prices[1].moved == 6u && pown_prices[1].bytes[3] == 0x49 && pown_prices[1].bytes[5] == 0xcf &&
           pown_prices[1].bytes[6] == 0xe8); /* mov rcx, r15, then the unit price's call */
}
