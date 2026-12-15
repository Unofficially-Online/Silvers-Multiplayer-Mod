{
    const uint64_t lua0 = ul_lua[UL_UNITS], blocked0 = ul_blocked;
    const int mode0 = ul_mode;
    unsigned char *saved_page = ul_page;
    ul_page = VirtualAlloc(NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    assert(ul_page);
    {
        void *to = (void *)test_ul_units_native;
        unsigned char *t = ul_trampoline(UL_UNITS);
        t[0] = 0xff;
        t[1] = 0x25;
        memset(t + 2, 0, 4);
        memcpy(t + 6, &to, 8);
    }
    ul_mode = UL_BLOCK;
    test_ul_lua = 1;
    test_ul_units.calls = 0;
    *(uint32_t *)(station + X4_OFF_DEFENSIBLE_UNIT_TOTAL) = 0;
    *(uint8_t *)(station + X4_OFF_DEFENSIBLE_UNITS_PENDING) = 0;
    assert(ul_units(station, NULL, 0) == 0 && test_ul_units.calls == 0);
    /* clean 0: really 0 */
    *(uint32_t *)(station + X4_OFF_DEFENSIBLE_UNIT_TOTAL) = 17;
    assert(ul_units(station, NULL, 0) == 17 && test_ul_units.calls == 0);
    /* clean: the cache */
    *(uint32_t *)(station + X4_OFF_DEFENSIBLE_UNIT_TOTAL) = 0;
    *(uint8_t *)(station + X4_OFF_DEFENSIBLE_UNITS_PENDING) = 1;
    assert(ul_units(station, NULL, 0) == 40 && test_ul_units.calls == 1);
    /* dirty: computed */
    assert(test_ul_units.filter == ul_units_none() && test_ul_units.flag == 0);
    assert(*(uint32_t *)(station + X4_OFF_DEFENSIBLE_UNIT_TOTAL) == 0 &&
           *(uint8_t *)(station + X4_OFF_DEFENSIBLE_UNITS_PENDING) == 1);
    /* nothing written */
    static unsigned char module[0x40];
    *(uint8_t *)(station + X4_OFF_DEFENSIBLE_UNITS_PENDING) = 0;
    assert(ul_units(station, module, 0) == 40 && test_ul_units.calls == 2 && test_ul_units.filter == module &&
           test_ul_units.flag == 0);
    assert(ul_units(station, NULL, 1) == 40 && test_ul_units.calls == 3 && test_ul_units.filter == NULL &&
           (test_ul_units.flag & 0xff) == 1);
    assert(ul_lua[UL_UNITS] == lua0 + 5 && ul_blocked == blocked0 + 5);
    test_ul_lua = 0;
    *(uint8_t *)(station + X4_OFF_DEFENSIBLE_UNITS_PENDING) = 1;
    /* the simulation's call */
    assert(ul_units(station, NULL, 0) == 40 && test_ul_units.calls == 4 && test_ul_units.filter == NULL &&
           ul_lua[UL_UNITS] == lua0 + 5);
    VirtualFree(ul_page, 0, MEM_RELEASE);
    ul_page = saved_page;
    *(uint32_t *)(station + X4_OFF_DEFENSIBLE_UNIT_TOTAL) = 17;
    *(uint8_t *)(station + X4_OFF_DEFENSIBLE_UNITS_PENDING) = 0;
    ul_mode = mode0;
    test_ul_lua = 1;
    ul_lua[UL_UNITS] = lua0;
    ul_blocked = blocked0;
    --ul_sim[UL_UNITS];
    memset(ul_callers, 0, sizeof(ul_callers));
}
