#include "x4/radar/warm_lookup.h"
#include "x4/radar/warm_site.h"
static int rwarm_status(char *out, size_t capacity) {
    const int n =
            snprintf(out, capacity,
                     "installed=%d mode=%s intact=%d stage=%s calls=%lld found=%lld batches=%lld warmed=%lld "
                     "levels=%lld busy=%lld failures=%llu restored=%d",
                     rwarm_installed, rwarm_mode ? "on" : "off", rwarm_intact, rwarm_stage,
                     (long long)rwarm_calls, (long long)rwarm_found, (long long)rwarm_batches,
                     (long long)rwarm_warmed, (long long)rwarm_levels, (long long)rwarm_busy,
                     (unsigned long long)rwarm_failures, rwarm_restored);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
