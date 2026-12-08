/* Gravidar wide, part: 'sort', the portable order of a sector entry's zone groups. */

/* 'sort': the zone groups of every sector entry in portable order for the gated
 * pass, the address order back after it. Keys (determinism/creation/world_identity.h order):
 * saved ID < created ID < runtime ID of a zone with neither (counted unnamed;
 * runtime IDs keep the clients' creation order). */
typedef struct {
    uintptr_t record, begin, end;
    uint64_t zones;
    uint32_t first, count;
} gwide_sorted_t;
static gwide_sorted_t gwide_sorted[GWIDE_SORT_SECTORS];
static uint32_t gwide_perm[GWIDE_SORT_GROUPS], gwide_rank[GWIDE_SORT_SCRATCH];
static uint64_t gwide_keys[GWIDE_SORT_SCRATCH];
static uint8_t gwide_classes[GWIDE_SORT_SCRATCH];
static unsigned char gwide_scratch[GWIDE_SORT_SCRATCH * GWIDE_GROUP];
static unsigned gwide_sorted_count, gwide_perm_used;
static int gwide_permuted;
static uint64_t gwide_sorts, gwide_settles, gwide_moved, gwide_sectors, gwide_unmapped, gwide_order_hash;
/* The last sort's unnamed zones; QPC ticks of sort and settle. */
static uint64_t gwide_unnamed_now, gwide_sort_qpc, gwide_step_qpc, gwide_step_qpc_max;
static uint64_t gwide_qpc(void) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (uint64_t)now.QuadPart;
}
static uint64_t gwide_qpc_us(uint64_t ticks) {
    static LARGE_INTEGER f;
    if (!f.QuadPart) {
        QueryPerformanceFrequency(&f);
    }
    double us = f.QuadPart > 0 ? (double)ticks * 1000000.0 / (double)f.QuadPart : 0;
    return us >= 1.8e19 ? UINT64_MAX : (uint64_t)us;
}
static gwide_publish_fn gwide_inner; /* the publish gwide_publish wraps (native or the AI schedule's) */
static uint64_t gwide_zones_hash(const unsigned char *groups, unsigned n) {
    uint64_t hash = 0xcbf29ce484222325ULL;
    for (unsigned i = 0; i < n; i++) {
        uintptr_t zone;
        memcpy(&zone, groups + (size_t)i * GWIDE_GROUP, 8);
        hash = (hash ^ zone) * 0x100000001b3ULL;
    }
    return hash;
}
static int gwide_before(unsigned a, unsigned b) {
    return gwide_classes[a] != gwide_classes[b] ? gwide_classes[a] < gwide_classes[b]
                                                : gwide_keys[a] < gwide_keys[b];
}
/* Neighbour index lists (+0x38, u64 group indices): every index through map. 0 on a bad list. */
static int gwide_remap(unsigned char *groups, unsigned n, const uint32_t *map) {
    for (unsigned i = 0; i < n; i++) {
        uintptr_t list[2];
        if (!gwide_vector(groups + (size_t)i * GWIDE_GROUP + 0x38, 8, GWIDE_SORT_SCRATCH, list)) {
            return 0;
        }
        for (uint64_t *at = (uint64_t *)list[0]; at < (uint64_t *)list[1]; at++) {
            if (*at >= n) {
                return 0;
            }
            *at = map[*at];
        }
    }
    return 1;
}
