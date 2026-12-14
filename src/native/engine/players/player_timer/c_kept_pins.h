/* Player timer, kept C part (included by player_timer.h in the C build and by rust.h in the Rust build):
 * the pins of the Move's head, the fleet rebuild block and the constructor's first deadline (hash_ok; the
 * head pin is not a fact yet). Windows only (the Linux twin has its own). */

static int pt_pins(void) {
    return hash_ok(X4P(PT_MOVE), PT_HEAD, PT_HEAD_SHA) &&
           hash_ok(X4P(PT_CHECK), PT_CHECK_SIZE, PT_CHECK_SHA) &&
           hash_ok(X4P(PT_INIT), PT_INIT_SIZE, PT_INIT_SHA);
}
