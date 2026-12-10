/* Pilot predict, part: the present mode's pins and slot 10's open substitution and counts (kept C with
 * present.h: both builds). */

/* The present mode's pins, checked once at arm: the render walk's cached transform, the camera-table reader
 * and the MoveWorker's publish of the view index. The slot-10 entry is the render RNG split's pin. */
static const struct {
    unsigned rva, size;
    const char *sha;
} predict_pin_list[3] = {
        {0x3de630u, 0x7e5u, "c76f237791494750478ffd518026d62295ce3177c1d958b85782b8cd9b08220f"},
        {0x979ef0u, 0x264u, "81de8348fb8fc02d3c34c7a8a35b225a0c29b0a1b2ac668597f57da80ecd88ca"},
        {0xef41e0u, 0x117u, "7447a23fa34bdce6a2c01762d8ad55f4642fcd8445e8cb4c1976899dd4beb70b"}};
static int predict_pins_checked; /* 0 unchecked, 1 verified, -1 refused */
static int predict_pins(void) {
    if (!predict_pins_checked) {
        predict_pins_checked = 1;
        for (unsigned i = 0; i < sizeof(predict_pin_list) / sizeof(*predict_pin_list); i++) {
            if (!hash_ok(X4P(predict_pin_list[i].rva), predict_pin_list[i].size, predict_pin_list[i].sha)) {
                predict_pins_checked = -1;
            }
        }
    }
    return predict_pins_checked == 1;
}
/* Open slot-10 substitution (MoveWorker only). */
static unsigned char *predict_present_block;
static float predict_present_saved[16], predict_present_written[16];
static int predict_present_open;
static uint64_t predict_present_calls, predict_present_applied, predict_present_restored,
        predict_present_foreign, predict_present_stale, predict_present_refused;
static volatile LONG64 predict_present_failures;
