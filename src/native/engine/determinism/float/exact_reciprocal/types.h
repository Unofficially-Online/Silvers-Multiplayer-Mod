/* Exact reciprocal, types: the stop reason, the layout numbers, the generated window table and the shared
 * emitter, which the C and Rust sides and the tests share (determinism/float/exact_reciprocal.h).
 * Included first by the module, in C and in Rust. */

#include "../portable_math/exact_reciprocal_emit.h"
#include "determinism/float/exact_reciprocal_sites.h"

/* ---- Stop reason and layout ---- */

#define XRCP_STOP_REASON 157u
#define XRCP_DROP 16u              /* no red zone on Windows */
#define XRCP_PAGE_ANCHOR 0xd00000u /* the region is allocated near the middle of X4's code */
_Static_assert(sizeof(xrcp_constants) == 32, "the Rust side copies 32 bytes of constants");
