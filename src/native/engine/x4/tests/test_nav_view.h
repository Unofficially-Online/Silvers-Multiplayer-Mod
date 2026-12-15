#include "x4/ui/nav_view.h" /* the block; the C module includes it too, the Rust one exports the same calls */
/* Check both states and reject a foreign block, even if the flag itself is valid. */
static void test_noct_view_ask(void) {
    unsigned char *const call = X4P(NOCT_VIEW_ASK);
    assert(noct_view_ask_state() == 0 && !memcmp(call, noct_view_ask_block, sizeof(noct_view_ask_block)));
    assert(noct_view_ask_patch(1) && noct_view_ask_state() == 1 && !call[2] && !noct_view_ask_patch(1));
    assert(noct_view_ask_patch(0) && noct_view_ask_state() == 0 && call[2] == 1);
    call[14] ^= 1;
    assert(noct_view_ask_state() < 0);
    call[14] ^= 1;
    call[2] = 2;
    assert(noct_view_ask_state() < 0);
    call[2] = 1;
    assert(noct_view_ask_state() == 0);
}
