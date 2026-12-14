/* Pilot early, part: the adaptive session's names it reads (core/net/adaptive.h and the wire own them; C in
 * both builds, at the same place in the unit: the Rust part reads them through its imports). */

static int wire_adaptive;
static uint64_t adapt_source;
extern int adapt_source_set; /* core/net/adaptive.h: protocol 5; the proposal tick of the taken inputs */
