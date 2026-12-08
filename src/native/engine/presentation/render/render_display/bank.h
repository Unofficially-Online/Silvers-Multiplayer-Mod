/* Render display, part: reading the engine (a zone, a view cache, the player camera's view
 * bank and its entries) and the mark that tells whether a written bank is still ours. */

/* ---- Reading the engine ---- */

static int rdisp_is_zone(unsigned char *object) {
    if (rdisp_is_a_override) {
        return rdisp_is_a_override(object, RDISP_ZONE_CLASS);
    }
    void **vtable = NULL;
    unsigned char (*is_a)(void *, int) = NULL;
    if (!sample_read(object, &vtable, 8) || !vtable ||
        !sample_read((unsigned char *)vtable + RDISP_CLASS_SLOT, &is_a, 8) || !is_a) {
        return 0;
    }
    return is_a(object, RDISP_ZONE_CLASS) != 0;
}
static unsigned char *rdisp_vc(unsigned char *object, unsigned bank) {
    return object + RDISP_VC + bank * RDISP_VC_STRIDE;
}
/* The player camera's view bank for the bank: table, entries, count, anchor. */
static int rdisp_table(unsigned bank, unsigned char **camera, unsigned char **table, unsigned char **entries,
                       uint64_t *count, unsigned char **anchor) {
    unsigned char *universe = NULL;
    uint64_t capacity = 0;
    if (!sample_read(X4P(RDISP_UNIVERSE), &universe, 8) || !universe ||
        !sample_read(universe + RDISP_CAMERA, camera, 8) || !*camera) {
        return 0;
    }
    *table = *camera + RDISP_TABLE + bank * RDISP_TABLE_STRIDE;
    if (!sample_read(*table + RDISP_TABLE_CAPACITY, &capacity, 8) ||
        !sample_read(*table + RDISP_TABLE_COUNT, count, 8) || !sample_read(*table, anchor, 8)) {
        return 0;
    }
    if (capacity == RDISP_TABLE_INLINE) {
        *entries = *table + RDISP_TABLE_ENTRIES;
    } else if (!sample_read(*table + RDISP_TABLE_ENTRIES, entries, 8)) {
        return 0;
    }
    return *entries && *anchor && *count >= 2 && *count <= RDISP_CHAIN_MAX && *count <= capacity;
}
static unsigned char *rdisp_entry_key(const unsigned char *bytes, unsigned i) {
    unsigned char *key;
    memcpy(&key, bytes + i * RDISP_ENTRY, 8);
    return key;
}
static void rdisp_entry_pose(const unsigned char *bytes, unsigned i, float out[16]) {
    memcpy(out, bytes + i * RDISP_ENTRY + RDISP_ENTRY_POSE, 64);
}

/* ---- A camera's view bank written for one slot 10 call: is it still ours at the end? ---- */

/* A bank X4 replaced during the call (a view change) is X4's as a whole: nothing of ours goes back into it,
 * and it is counted, not a failure. The mark holds the bank as written: the camera, the entries' place, the
 * anchor and every entry's bytes. Kept: the camera still lives, and all of that reads the same. */
static int rdisp_table_of(unsigned char *camera, unsigned bank, unsigned char **entries, uint64_t *count,
                          unsigned char **anchor);
static void rdisp_mark_set(rdisp_mark *m, unsigned char *camera, unsigned char *entries,
                           unsigned char *anchor, unsigned bank, unsigned count, const unsigned char *bytes) {
    m->camera = camera;
    m->entries = entries;
    m->anchor = anchor;
    m->bank = bank;
    m->count = count;
    memcpy(m->bytes, bytes, (size_t)count * RDISP_ENTRY);
}
static void rdisp_mark_pose(rdisp_mark *m, unsigned i, const unsigned char pose[64]) {
    memcpy(m->bytes + i * RDISP_ENTRY + RDISP_ENTRY_POSE, pose, 64);
}
static int rdisp_mark_kept(const rdisp_mark *m) {
    unsigned char *universe = NULL, *camera = NULL, *entries = NULL, *anchor = NULL,
                  now[RDISP_CHAIN_MAX * RDISP_ENTRY];
    uint64_t count = 0, cameras = 0;
    if (!image || !sample_read(X4P(RDISP_UNIVERSE), &universe, 8) || !universe) {
        return 0;
    }
    int lives = sample_read(universe + RDISP_CAMERA, &camera, 8) && camera == m->camera;
    if (!lives && sample_read(universe + RDISP_CAMERA_LIST_COUNT, &cameras, 8) &&
        cameras <= RDISP_CAMERA_LIST_MAX) {
        for (uint64_t c = 0; c < cameras && !lives; c++) {
            lives = sample_read(universe + RDISP_CAMERA_LIST + 8 * c, &camera, 8) && camera == m->camera;
        }
    }
    return lives && rdisp_table_of(m->camera, m->bank, &entries, &count, &anchor) && entries == m->entries &&
           anchor == m->anchor && count == m->count &&
           sample_read(entries, now, (size_t)count * RDISP_ENTRY) &&
           !memcmp(now, m->bytes, (size_t)count * RDISP_ENTRY);
}
