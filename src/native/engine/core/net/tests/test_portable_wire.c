/* Pure codec/refusal tests. Native gameplay and native scheduling are separate. */
/* This standalone target has no Winsock or BCrypt linkage. The transport test runs these same
 * checks with the gate when the portable wire codec is selected in Rust. */
#undef X4MP_RUST_PORTABLE_WIRE
#include "core/net/portable_wire.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>

#include "core/net/tests/test_portable_wire_cases.h"

int main(void) {
    test_portable_wire_cases();
    puts("portable NGP bounded codec, exact zero permits, stale/future/authentication and terminal checks pass");
    return 0;
}
