/* Run the mapped X4 setup and shutdown code in an isolated offline image. No graphics
 * device or real Streamline DLL. The query stub stays callable after a simulated release
 * so the unmodified function's late query is counted safely. */
#include "x4/tests/graphics/streamline.h"
static void test_sl_handoff(unsigned char *site) {
    /* The stop keeps the guard in X4's code; the next DLL copy (a fresh installed flag) takes it
     * over without writing, and the guard still turns the failure into the other exit. */
    const LONG kept = sl_setup_kept, adopted = sl_setup_adopted;
    sl_setup_keep_test = 1;
    assert(sl_setup_stop() && !sl_setup_installed && sl_setup_kept == kept + 1 &&
           !memcmp(site, sl_setup_failure, 8));
    assert(sl_setup_owned() && sl_setup_pins() && sl_setup_stop());
    /* Simulate a menu restore, then a version mismatch. */
    {
        const LONG rearmed = sl_setup_rearmed;
        assert(sl_setup_after_unhook() && sl_setup_rearmed == rearmed && !memcmp(site, sl_setup_failure, 8));
        memcpy(site, sl_setup_original, 8);
        assert(sl_setup_after_unhook() && sl_setup_rearmed == rearmed + 1 &&
               !memcmp(site, sl_setup_failure, 8));
        memcpy(site, sl_setup_original, 8);
        site[3] ^= 1;
        assert(!sl_setup_after_unhook() && sl_setup_rearmed == rearmed + 1 &&
               site[3] == (sl_setup_original[3] ^ 1));
        site[3] ^= 1;
        assert(sl_setup_after_unhook() && sl_setup_rearmed == rearmed + 2 &&
               !memcmp(site, sl_setup_failure, 8));
    }
    assert(sl_setup_arm() && sl_setup_installed && sl_setup_adopted == adopted + 1 && sl_setup_owned());
    test_sl_run(0, 1);
    test_sl_run(1, 1);
    sl_setup_installed = 0; /* The next copy must validate the rest of the function again. */
    test_sl_check_sites(site, 3);
    assert(sl_setup_arm() && sl_setup_installed && sl_setup_adopted == adopted + 2); /* taken over again */
    /* A changed guard is not kept (restored=0), the control restores the original bytes. */
    site[2] ^= 1;
    assert(!sl_setup_stop() && sl_setup_installed);
    site[2] ^= 1;
    sl_setup_keep_test = 0;
    assert(sl_setup_stop() && !sl_setup_installed && !memcmp(site, sl_setup_original, 8));
    assert(sl_setup_arm() && sl_setup_installed &&
           sl_setup_adopted == adopted + 2); /* written, not taken over */
    sl_setup_keep_test = -1;
}
static void test_sl_setup_native_image(const char *path) {
    unsigned char *prior = image;
    image = test_pmath_map(path);
    assert(!sl_setup_installed && sl_setup_owned() && sl_setup_pins());
    unsigned char *site = test_sl_silence_logger();
    test_sl_run(0, 0);
    test_sl_run(1, 0);
    test_sl_check_sites(site, 0);
    assert(sl_setup_arm() && sl_setup_arm() && sl_setup_owned());
    assert(!memcmp(site, sl_setup_failure, sizeof(sl_setup_failure)));
    test_sl_run(0, 1);
    test_sl_run(1, 1);
    test_sl_handoff(site);
    test_sl_rebuild_site();
    site[1] ^= 1;
    assert(!sl_setup_owned() && !sl_setup_restore() && sl_setup_installed);
    assert(site[1] == (sl_setup_failure[1] ^ 1));
    site[1] ^= 1;
    assert(sl_setup_restore() && sl_setup_restore() && sl_setup_pins());
    test_sl_run(1, 0);
    VirtualFree(image, 0, MEM_RELEASE);
    image = prior;
    puts("Streamline setup on mapped X4 with mock graphics: late query before/after/restore 1/0/1, "
         "success unchanged, guard (flags off, no Shutdown) kept "
         "at the stop and adopted by the next copy PASS");
}
