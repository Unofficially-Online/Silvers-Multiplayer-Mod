/* Stand-in for the capacity query, called through the same trampoline as X4. */
static struct {
    unsigned calls;
    const void *filter;
    uint64_t flag;
} test_ul_units;

static uint64_t test_ul_units_native(void *container, void *filter, uint64_t flag) {
    (void)container;
    ++test_ul_units.calls;
    test_ul_units.filter = filter;
    test_ul_units.flag = flag;
    return 40;
}
