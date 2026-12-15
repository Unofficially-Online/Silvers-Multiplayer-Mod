/* The object-code counter (native_gate_ui_codes). A stand-in counter driven as X4's generator
 * drives its own (1..2^24, wraps to 1), the UI move and the probe's frame called as the UI
 * replay's wrapper and gate.runtime_ids_probe call them. Native image: X4's own generator
 * run in place on the mapped image (a leaf: no calls, its counter inside the
 * image). No game runs here. */
#include "x4/tests/test_object_codes.h"

static void test_uicode_x4_draw(volatile uint32_t *counter) {
    uint32_t c = *counter;
    if (c >= (UICODE_WRAP + 1u)) {
        c = 0;
    }
    *counter = c + 1u;
}
static void test_uicode_draws(volatile uint32_t *counter, unsigned n) {
    for (unsigned i = 0; i < n; i++) {
        test_uicode_x4_draw(counter);
    }
}
/* One client's steps: every step the simulation builds `sim` objects, then its UI move:
 * `before` previews of its own, the probe's frame with `apply` objects every client builds at
 * that tick, `after` previews more. The codes the simulation's objects drew, in order, go to
 * codes[]. */
static uint32_t test_uicode_client(volatile uint32_t *counter, uint32_t start, unsigned steps, unsigned sim,
                                   unsigned before, unsigned apply, unsigned after, uint32_t *codes,
                                   unsigned *ncodes) {
    *counter = start;
    *ncodes = 0;
    for (unsigned s = 0; s < steps; s++) {
        for (unsigned i = 0; i < sim; i++) {
            test_uicode_x4_draw(counter);
            codes[(*ncodes)++] = *counter;
        }
        uicode_ui(1);
        test_uicode_draws(counter, before);
        uicode_probe(1);
        for (unsigned i = 0; i < apply; i++) {
            test_uicode_x4_draw(counter);
            codes[(*ncodes)++] = *counter;
        }
        uicode_probe(0);
        test_uicode_draws(counter, after);
        uicode_ui(0);
    }
    return *counter;
}
static void test_uicode_clients(volatile uint32_t *word) {
    /* Clients of slots 1, 2, 3 and 8: the same simulation and the same applies, each its own
     * number of previews (slot 1 none). Without the module every client's codes part from the
     * first preview on; with it they are equal. */
    static const unsigned slots[4] = {1, 2, 3, 8};
    uint32_t codes[4][64], end[4];
    unsigned n[4];
    for (unsigned k = 0; k < 4; k++) {
        const unsigned own = slots[k] - 1u;
        end[k] = test_uicode_client(word, 40000u, 5, 3, own, 2, 2u * own, codes[k], &n[k]);
    }
    for (unsigned k = 0; k < 4; k++) {
        assert(n[k] == 25 && end[k] == 40000u + 25u && !memcmp(codes[k], codes[0], sizeof(codes[0][0]) * 25));
        for (unsigned i = 0; i < 25; i++) {
            assert(codes[k][i] == 40001u + i);
        }
    }
    assert(uicode.moves == 20 && uicode.rewinds == 30 &&
           uicode.rewound == 5u * (3u * 1u + 3u * 2u + 3u * 7u) && uicode.kept == 40 && !uicode.large);
    /* With the switch off (off): client 2's preview moves every later code. */
    uicode.on = 0;
    uint32_t shipped[64];
    unsigned ns = 0;
    (void)test_uicode_client(word, 40000u, 5, 3, 1, 2, 2, shipped, &ns);
    assert(ns == 25 && shipped[0] == 40001u && shipped[3] != codes[0][3] && *word == 40000u + 25u + 15u);
    uicode.on = 1;
}
static void test_uicode_windows(volatile uint32_t *word) {
    /* The wrap at 2^24: a preview that draws past it goes back to the value before it. */
    *word = (UICODE_WRAP - 1u);
    uicode_ui(1);
    test_uicode_draws(word, 3);
    assert(*word == 1u);
    uicode_ui(0);
    assert(*word == (UICODE_WRAP - 1u));
    test_uicode_x4_draw(word);
    test_uicode_x4_draw(word);
    test_uicode_x4_draw(word);
    assert(*word == 1u);
    /* More than UICODE_LOCAL_MAX codes in one window is no preview: kept, counted, canonical from
     * there. */
    const uint64_t large = uicode.large;
    *word = 5000u;
    uicode_ui(1);
    *word = 5000u + UICODE_LOCAL_MAX + 1u;
    uicode_ui(0);
    assert(*word == 5000u + UICODE_LOCAL_MAX + 1u && uicode.large == large + 1u);
    /* The hot join's writes inside a window are canonical (CODE admission, the resume's hold). */
    *word = 7000u;
    uicode_ui(1);
    test_uicode_draws(word, 2);
    *word = 9123u;
    uicode_canon_set();
    test_uicode_draws(word, 3);
    uicode_ui(0);
    assert(*word == 9123u);
}
static void test_uicode_guards(volatile uint32_t *word) {
    /* Nothing is touched: outside a UI move, off the frame thread, while the save loads, after
     * the UI replay's window, off. */
    *word = 100u;
    uicode_probe(1);
    test_uicode_draws(word, 2);
    uicode_probe(0);
    assert(*word == 102u);
    ui_thread = GetCurrentThreadId() + 1u;
    uicode_ui(1);
    test_uicode_draws(word, 2);
    uicode_ui(0);
    assert(*word == 104u);
    ui_thread = GetCurrentThreadId();
    boot_mode = 1;
    boot_phase = 2;
    uicode_ui(1);
    test_uicode_draws(word, 2);
    uicode_ui(0);
    assert(*word == 106u);
    boot_phase = 3;
    uicode_ui(1);
    test_uicode_draws(word, 2);
    uicode_ui(0);
    assert(*word == 106u);
    boot_mode = 0;
    boot_phase = 0;
    uirep_stopped = 1;
    uicode_ui(1);
    test_uicode_draws(word, 2);
    uicode_ui(0);
    assert(*word == 108u);
    uirep_stopped = 0;
    uicode.on = 0;
    uicode_ui(1);
    test_uicode_draws(word, 2);
    uicode_ui(0);
    assert(*word == 110u);
    uicode.on = 1;
}
static void test_uicode_error(volatile uint32_t *word) {
    /* A UI move that ends inside the probe's frame (an error in the probe's frame) leaves the
     * applies' draws. */
    *word = 200u;
    uicode_ui(1);
    test_uicode_draws(word, 1);
    uicode_probe(1);
    assert(*word == 200u);
    test_uicode_draws(word, 2);
    uicode_ui(0);
    assert(*word == 202u && !uicode.window);
    /* The status row. */
    char status[256];
    assert(uicode_status(status, sizeof(status)) > 0 && strstr(status, "on=1 why=- moves=") &&
           strstr(status, " counter=202 "));
}
static void test_uicode_arming(void) {
    /* Arming refuses without an image, and answers 1 once armed (before the UI replay's wrappers:
     * the native test). */
    unsigned char *const saved_image = image;
    uicode.on = 0;
    image = NULL;
    assert(!uicode_arm() && !strcmp(uicode.why, "no_image"));
    image = saved_image;
    uicode.on = 1;
    assert(uicode_arm());
    uicode.on = 0;
    uicode_reset();
    uicode.why = "-";
}
static void test_ui_codes(void) {
    const DWORD saved_ui = ui_thread;
    const int saved_boot = boot_mode, saved_phase = boot_phase, saved_installed = uirep_installed,
              saved_stopped = uirep_stopped;
    volatile uint32_t counter = 0;
    uicode.counter_test = &counter;
    ui_thread = GetCurrentThreadId();
    boot_mode = 0;
    boot_phase = 0;
    uirep_installed = 1;
    uirep_stopped = 0;
    uicode_reset();
    uicode.on = 1;
    uicode.why = "-";
    test_uicode_clients(&counter);
    test_uicode_windows(&counter);
    test_uicode_guards(&counter);
    test_uicode_error(&counter);
    test_uicode_replay_wrapper();
    test_uicode_arming();
    uicode.counter_test = NULL;
    ui_thread = saved_ui;
    boot_mode = saved_boot;
    boot_phase = saved_phase;
    uirep_installed = saved_installed;
    uirep_stopped = saved_stopped;
    puts("ui codes: clients with different previews agree, including shared draws and hot join PASS");
}
/* X4's own generator on the mapped image (9.00 or the hotfix, as x4_select_file chose the
 * build): the sites' check, then a preview object's code inside a UI move and the next
 * simulation object's code, against a client that made no preview. */
static unsigned char *test_pmath_map(const char *path);

static void test_uicode_pending(void) {
    /* The probe's order: gate.ui_codes(1) right after gate.ui_replay armed, before the replay's
     * first pass installs its wrappers (9 Dec: pre3 refused every session here). The arm answers
     * 1 and waits (why=pending, nothing touched); the install completes it. */
    {
        uirep_installed = 0;
        uicode.on = 0;
        uicode.pending = 0;
        char status[256];
        assert(uicode_arm() == 1 && !uicode.on && uicode.pending && !strcmp(uicode.why, "pending"));
        assert(uicode_status(status, sizeof(status)) > 0 && strstr(status, "on=0 why=pending "));
        assert(uicode_arm() == 1 && uicode.pending);
        volatile uint32_t *const c = uicode_counter();
        const uint32_t was = *c;
        *c = 500u;
        uicode_ui(1);
        *c = 503u;
        uicode_ui(0);
        assert(*c == 503u && !uicode.moves);
        uirep_installed = 1;
        uicode_installed();
        assert(uicode.on && !uicode.pending && !strcmp(uicode.why, "-"));
        assert(uicode_status(status, sizeof(status)) > 0 && strstr(status, "on=1 why=- "));
        uicode_installed();
        assert(uicode.on);
        *c = was;
        uicode.on = 0;
        uicode_reset();
    }
}
static void test_uicode_generator_draws(void) {
    const test_uicode_fn code = test_uicode_generator();
    volatile uint32_t *const counter = uicode_counter();
    /* Client 1: two simulation objects, an empty UI move, a third simulation object. */
    *counter = 1000u;
    (void)code(1193046);
    (void)code(1193046);
    uicode_ui(1);
    uicode_ui(0);
    const uint32_t first = code(1193046);
    assert(*counter == 1003u);
    /* Client 2: the same, with a preview ship and its pilot in the UI move: the third object's
     * code is client 1's. */
    *counter = 1000u;
    (void)code(1193046);
    (void)code(1193046);
    uicode_ui(1);
    (void)code(1193046);
    (void)code(1193046);
    assert(*counter == 1004u);
    uicode_ui(0);
    assert(*counter == 1002u);
    assert(code(1193046) == first && *counter == 1003u);
    /* With the switch off: the preview moves the third object's code. */
    uicode.on = 0;
    *counter = 1000u;
    (void)code(1193046);
    (void)code(1193046);
    uicode_ui(1);
    (void)code(1193046);
    uicode_ui(0);
    assert(code(1193046) != first);
    /* A changed byte between the load and the store: refused. */
}
static void test_ui_codes_native_image(const char *path) {
    unsigned char *const m = test_pmath_map(path), *const prior = image;
    image = m;
    const DWORD saved_ui = ui_thread;
    const int saved_boot = boot_mode, saved_phase = boot_phase, saved_installed = uirep_installed,
              saved_stopped = uirep_stopped;
    ui_thread = GetCurrentThreadId();
    boot_mode = 0;
    boot_phase = 0;
    uirep_installed = 1;
    uirep_stopped = 0;
    uicode.counter_test = NULL;
    test_uicode_pending();
    uicode.on = 0;
    assert(uicode_sites_ok() && uicode_arm() && uicode.on);
    test_uicode_generator_draws();
    test_uicode_flip_increment();
    assert(!uicode_sites_ok() && !uicode_arm() && !strcmp(uicode.why, "sites"));
    uirep_installed = 0;
    assert(!uicode_arm() && !uicode.pending && !strcmp(uicode.why, "sites"));
    uirep_installed = 1;
    test_uicode_flip_increment();
    assert(uicode_sites_ok());
    uicode.on = 0;
    uicode_reset();
    uicode.why = "-";
    ui_thread = saved_ui;
    boot_mode = saved_boot;
    boot_phase = saved_phase;
    uirep_installed = saved_installed;
    uirep_stopped = saved_stopped;
    image = prior;
    VirtualFree(m, 0, MEM_RELEASE);
    puts("ui codes native image: generator verified, local previews rewound, changed byte refused PASS");
}
