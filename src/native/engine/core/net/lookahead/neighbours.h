/* Lookahead, part: the neighbour modules lookahead.h holds inside it (peer links, the hot-join hook, the
 * sync view), after lookahead_decimal, which peer.h reads. Included by the C module at that spot, and by
 * lookahead/types.h when the module is Rust. */

/* ---- Hooks: peer links, hot join, sync view ---- */

#include "core/net/peer.h"
/* A hot joiner's unsealed reports and early stand-in blob (session/join/join.h); other gates: never. */
#ifndef JOIN_UNSEALED_OK
#define JOIN_UNSEALED_OK(source) 0
#endif
#include "core/net/sync_view.h" /* NGSYNC: the relay's sync view, presentation only */
