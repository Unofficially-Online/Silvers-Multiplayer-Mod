#ifndef WR_OWN_PLATFORM
/* The standalone warp tests supply a saved-ID filter. The Windows gate has no trace selector. */
static uint64_t st_ids[4];
static unsigned st_id_count;
static int st_key_watched(uint64_t key) {
    for (unsigned i = 0; key && i < st_id_count; i++) {
        if (st_ids[i] == key) {
            return 1;
        }
    }
    return 0;
}
static int st_watching(void) {
    return st_id_count != 0;
}
#endif
