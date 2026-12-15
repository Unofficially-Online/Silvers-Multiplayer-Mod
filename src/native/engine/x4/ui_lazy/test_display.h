/* Reference-build display and simulation chains from the release regression. */
static const uint32_t ul_cargo_chain[UL_CHAIN] = {0x3fa91au,  0x4260f6u,  0xdd0de0u,
                                                  UINT32_MAX, UINT32_MAX, UINT32_MAX};
static const uint32_t ul_units_chain[UL_CHAIN] = {0x7fd4d4u, 0x429b3fu, 0x42ae8cu,
                                                  0x42572cu, 0xdd0e06u, UINT32_MAX};
static const uint32_t ul_trade_sim[UL_CHAIN] = {0x40a40au, 0xce0b78u, 0x1000u, 0x1001u, 0x1002u, 0x1003u};
static const uint32_t ul_cargo_sim[UL_CHAIN] = {0x3fa89fu, 0x41ac7cu, 0x1000u, 0x1001u, 0x1002u, 0x1003u};

/* On both supported builds, check each budget and filter call and the full runtime function extents. */
static void test_ul_display_image(const IMAGE_NT_HEADERS64 *nt) {
    static const uint32_t calls[][2] = {
            {0xdd0ddbu, 0x425b10u}, {0xdd0e01u, 0x4256f0u}, {0x4260f1u, 0x3fa8d0u}, {0x3fa915u, 0x41a910u},
            {0x425727u, 0x42ae40u}, {0x42ae87u, 0x429ad0u}, {0x7fd4cfu, 0x4d8110u}, {0xdc781bu, 0x40a4d0u},
            {0xe1bf86u, 0x8cd9c0u}, {0x8cf325u, 0x41a910u}, {0xde2c8cu, 0x40d600u}, {0xde234du, 0x40ac00u},
            {0xde278eu, 0x40adb0u}, {0xdcc3b8u, 0x40adb0u}, {0xdd34ecu, 0xdcc0d0u}, {0xdbd105u, 0xdd3410u},
    };
    for (unsigned i = 0; i < sizeof(calls) / sizeof(*calls); i++) {
        const uint32_t call = calls[i][0];
        int32_t displacement;
        memcpy(&displacement, X4P(call + 1), sizeof(displacement));
        assert(X4P(call)[0] == 0xe8 && X4REL(call + 5, displacement) == calls[i][1]);
    }
    assert(ul_display_rva(0xdd0de0u) && ul_display_rva(0xdd0e06u));
    const IMAGE_DATA_DIRECTORY *dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    const RUNTIME_FUNCTION *rf = (const RUNTIME_FUNCTION *)(image + dir->VirtualAddress);
    const size_t count = dir->Size / sizeof(*rf);
    assert(count > 80000);
    for (unsigned i = 0; i < UL_DISPLAY_RANGES; i++) {
        const uint32_t start = ul_display_ranges[i].start;
        const uint32_t last = start + ul_display_ranges[i].size - 1;
        const uint32_t begin = (uint32_t)x4_rva(start), end = (uint32_t)x4_rva(last) + 1u;
        size_t lo = 0, hi = count;
        while (lo < hi) {
            const size_t mid = (lo + hi) / 2;
            if (rf[mid].BeginAddress < begin) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        assert(lo < count && rf[lo].BeginAddress == begin && rf[lo].EndAddress == end);
        assert(end - begin == ul_display_ranges[i].size);
        assert(X4R(image + begin) == start && X4R(image + end - 1) == last);
    }
}
