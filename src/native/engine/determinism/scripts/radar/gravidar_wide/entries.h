/* Gravidar wide, part: the worker's sector entries and their zone groups. */

static int gwide_vector(const void *at, size_t stride, size_t max, uintptr_t bounds[2]) {
    return read_local(at, bounds, 16) && bounds[1] >= bounds[0] && !((bounds[1] - bounds[0]) % stride) &&
           (bounds[1] - bounds[0]) / stride <= max;
}
#ifndef GWIDE_OWN_PLATFORM
static int gwide_record_holds(uintptr_t r, const unsigned char *group, uintptr_t groups[2], unsigned *index) {
    uintptr_t g[2];
    if (!gwide_vector((const void *)(r + X4_OFF_GRAVIDAR_SECTOR_ENTRY_GROUPS), GWIDE_GROUP, GWIDE_GROUPS_MAX,
                      g) ||
        (uintptr_t)group < g[0] || (uintptr_t)group >= g[1] || ((uintptr_t)group - g[0]) % GWIDE_GROUP) {
        return 0;
    }
    groups[0] = g[0];
    groups[1] = g[1];
    if (index) {
        *index = (unsigned)(((uintptr_t)group - g[0]) / GWIDE_GROUP);
    }
    return 1;
}
static uintptr_t gwide_hint; /* the last sector entry found: one scan asks for the same entry per group */
/* The worker's sector entry whose group vector holds group; groups gets that vector, *index the group's. */
static const unsigned char *gwide_record_of(const unsigned char *worker, const unsigned char *group,
                                            uintptr_t groups[2], unsigned *index) {
    uintptr_t records[2];
    if (!worker || !gwide_vector(worker + GWIDE_SECTORS, GWIDE_RECORD, GWIDE_RECORDS_MAX, records)) {
        return NULL;
    }
    if (gwide_hint >= records[0] && gwide_hint < records[1] && !((gwide_hint - records[0]) % GWIDE_RECORD) &&
        gwide_record_holds(gwide_hint, group, groups, index)) {
        return (const unsigned char *)gwide_hint;
    }
    for (uintptr_t r = records[0]; r < records[1]; r += GWIDE_RECORD) {
        if (gwide_record_holds(r, group, groups, index)) {
            gwide_hint = r;
            return (const unsigned char *)r;
        }
    }
    return NULL;
}
/* The sector entry, group index and list (0 near, 1 wide) of a scan entry, found by its sector's runtime ID
 * (+0x08). */
static const unsigned char *gwide_entry_home(const unsigned char *worker, const unsigned char *entry,
                                             uintptr_t groups[2], unsigned *group, unsigned *wide) {
    uintptr_t records[2];
    uint64_t sector = 0;
    if (!worker || !entry || !read_local(entry + 8, &sector, 8) || !sector ||
        !gwide_vector(worker + GWIDE_SECTORS, GWIDE_RECORD, GWIDE_RECORDS_MAX, records)) {
        return NULL;
    }
    for (uintptr_t r = records[0]; r < records[1]; r += GWIDE_RECORD) {
        const unsigned char *object = NULL;
        uint64_t id = 0;
        uintptr_t g[2];
        if (!read_local((const void *)r, &object, 8) || !object || !read_local(object + 8, &id, 8) ||
            id != sector || !gwide_vector((const void *)(r + 8), GWIDE_GROUP, GWIDE_GROUPS_MAX, g)) {
            continue;
        }
        for (uintptr_t at = g[0]; at < g[1]; at += GWIDE_GROUP) {
            for (unsigned k = 0; k < 2; k++) {
                uintptr_t list[2];
                if (!gwide_vector((const void *)(at + (k ? GWIDE_WIDE : GWIDE_NEAR)), GWIDE_ENTRY,
                                  GWIDE_GROUPS_MAX * 16u, list) ||
                    (uintptr_t)entry < list[0] || (uintptr_t)entry >= list[1] ||
                    ((uintptr_t)entry - list[0]) % GWIDE_ENTRY) {
                    continue;
                }
                groups[0] = g[0];
                groups[1] = g[1];
                *group = (unsigned)((at - g[0]) / GWIDE_GROUP);
                *wide = k;
                return (const unsigned char *)r;
            }
        }
    }
    return NULL;
}
static gwide_apply_fn gwide_native(void) {
    return gwide_apply_override ? gwide_apply_override : (gwide_apply_fn)(void *)(X4P(GWIDE_APPLY));
}
#endif
static void gwide_fail(const char *stage) {
    gwide_stage = stage;
    InterlockedIncrement64(&gwide_failures);
}
