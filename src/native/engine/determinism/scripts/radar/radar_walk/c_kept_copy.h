/* Radar walk, kept C part (both builds): the gate's copy helpers, X4's bytes of the call site. */

#include "determinism/scripts/radar/radar_walk/c_kept_warm.h"
#include "determinism/scripts/radar/radar_walk/c_kept_filter.h"

static int rwalk_site_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&rwalk_any || !image || !source || !bytes) {
        return 0;
    }
    const unsigned char *p = source, *at = X4P(RWALK_SITE);
    return p < at + 5 && p + bytes > at;
}
static int rwalk_overlaps(const void *source, size_t bytes) {
    return rwalk_site_overlaps(source, bytes) || rwarm_overlaps(source, bytes);
}
static void rwalk_unpatch_copy(const void *source, void *copy, size_t bytes) {
    rwarm_unpatch_copy(source, copy, bytes);
    if (!rwalk_site_overlaps(source, bytes)) {
        return;
    }
    const unsigned char *p = source, *at = X4P(RWALK_SITE);
    const size_t lo = at < p ? (size_t)(p - at) : 0, hi = at + 5 > p + bytes ? (size_t)(p + bytes - at) : 5;
    unsigned char *c = (unsigned char *)copy + (at + lo - p);
    if (!memcmp(c, rwalk_patched + lo, hi - lo)) {
        memcpy(c, rwalk_original + lo, hi - lo);
    }
}
