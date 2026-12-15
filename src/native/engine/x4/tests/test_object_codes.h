/* Mapped-image access and a nested UI move used by the C and Rust replay tests. */
typedef uint32_t (*test_uicode_fn)(int seed);
static test_uicode_fn test_uicode_generator(void) {
    return (test_uicode_fn)(void *)X4P(UICODE_GENERATOR);
}
static void test_uicode_flip_increment(void) {
    X4P(UICODE_LOAD + 8u)[0] ^= 1;
}

static void test_uicode_move(void *unused) {
    (void)unused;
    assert(uicode.window);
    ++*uicode_counter();
    if (uirep_ui_depth == 1) {
        uirep_ui_move(NULL);
        assert(uicode.window && *uicode_counter() == 102u);
    }
}
static void test_uicode_replay_wrapper(void) {
    const LONG depth = uirep_ui_depth;
    void (*move)(void *) = uirep_fn.ui_move;
    uirep_ui_depth = 0;
    uirep_fn.ui_move = test_uicode_move;
    *uicode_counter() = 100;
    uirep_ui_move(NULL);
    assert(!uicode.window && *uicode_counter() == 100u && !uirep_ui_depth);
    uirep_fn.ui_move = move;
    uirep_ui_depth = depth;
}
