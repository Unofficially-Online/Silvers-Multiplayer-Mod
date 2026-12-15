/* finish (core/gate/finish.h): a module still held after its restore marks the stop unrestored; the
 * pathing release's word back (and kept when another owner changed it); the reason kept or replaced; with the
 * portable wire a second stop returns at once, the first owns the restore (started, a new epoch, complete at
 * the end) and the relay link stays open while the wire drains. On the stand-in image, modules disarmed. */
enum {
    TEST_GATE_FINISH_PATH = 15681040
}; /* the pathing release's 16-byte word (9.00 RVA) */
static uint64_t test_gate_finish_u64(unsigned rva) {
    uint64_t got;
    memcpy(&got, image + rva, 8);
    return got;
}
static int test_gate_finish_path_is(unsigned __int128 want) {
    return !memcmp(image + TEST_GATE_FINISH_PATH, &want, 16);
}
static void test_gate_finish_word(uint64_t value, uint64_t changed) {
    original_word = value;
    patched_word = changed;
    memcpy(image + WORD_RVA, &changed, 8);
    installed = 1;
    stats.active = 1;
}
static void test_gate_finish_held(void) {
    uint64_t value = 1234567890123456789ull, changed = value + 1000003;
    test_gate_finish_word(value, changed);
    assert(!spawn_rng_armed && !spawn_rng_installed);
    const uint64_t saved = spawn_rng_patched_word;
    const int restored = spawn_rng_restored;
    spawn_rng_patched_word = test_gate_finish_u64(SPAWN_RNG_ENTRY) ^ 1;
    spawn_rng_armed = spawn_rng_installed = 1;
    finish(1);
    assert(!stats.restored && !installed && !stats.active && stats.reason == 1);
    assert(test_gate_finish_u64(WORD_RVA) == value);
    assert(spawn_rng_installed && !spawn_rng_restored);
    spawn_rng_armed = spawn_rng_installed = 0;
    spawn_rng_restored = restored;
    spawn_rng_patched_word = saved;
    test_gate_finish_word(value, changed);
    finish(5);
    assert(stats.restored && !installed && stats.reason == 5); /* without the portable wire: the new reason */
}
static void test_gate_finish_path(void) {
    if (!IsProcessorFeaturePresent(PF_COMPARE_EXCHANGE128)) {
        return;
    }
    unsigned __int128 a = ((unsigned __int128)1111111111111ull << 64) | 2222222222222ull;
    unsigned __int128 b = ((unsigned __int128)3333333333333ull << 64) | 4444444444444ull;
    path_original = a;
    path_patched = b;
    memcpy(image + TEST_GATE_FINISH_PATH, &b, 16);
    path_installed = 1;
    path_restored = 0;
    finish(1);
    assert(path_restored && !path_installed && test_gate_finish_path_is(a));
    memcpy(image + TEST_GATE_FINISH_PATH, &a, 16); /* another owner's bytes: kept */
    path_installed = 1;
    finish(1);
    assert(!path_restored && path_installed && test_gate_finish_path_is(a));
    path_installed = 0;
}
static void test_gate_finish_portable(void) {
    uint64_t value = 987654321987654321ull, changed = value + 255;
    portable_wire_enabled = 1;
    portable_wire_finish_started = 1; /* a stop owns the restore already */
    test_gate_finish_word(value, changed);
    stats.reason = 7;
    finish(9);
    assert(installed && stats.active && stats.reason == 7);
    assert(test_gate_finish_u64(WORD_RVA) == changed); /* nothing restored by the second stop */
    portable_wire_finish_started = 0;
    stats.active = 0; /* the wire's stop gave its reason: kept */
    uint64_t epoch = portable_wire_epoch;
    portable_wire_draining = 1;
    connection = (SOCKET)12345;
    finish(9);
    assert(stats.reason == 7 && !installed);
    assert(portable_wire_finish_started && portable_wire_epoch == epoch + 1);
    assert(portable_wire_restore_complete == 1);
    assert(connection == (SOCKET)12345); /* draining: the relay link stays */
    portable_wire_enabled = 0;
    portable_wire_finish_started = 0;
    portable_wire_draining = 0;
    finish(9);
    assert(connection == INVALID_SOCKET && stats.reason == 9);
}
static void test_gate_finish(void) {
    test_gate_finish_held();
    test_gate_finish_path();
    test_gate_finish_portable();
}
