/* Virtual players, part: a region's bytes; gather, exchange and hash the block. */

static int vpl_block_bytes(unsigned cls_mask) {
    unsigned n = 0;
    for (unsigned i = 0; i < VPL_REGION_COUNT; i++) {
        if (cls_mask >> vpl_regions[i].cls & 1u) {
            n += vpl_regions[i].size;
        }
    }
    return (int)n;
}
static unsigned char *vpl_region_at(const vpl_region *r, unsigned char *base, unsigned char *player) {
    return r->base == VPL_BASE_IMAGE ? X4B(base, r->offset) : player ? player + r->offset : NULL;
}
/* Byte j of a region: an image region's bytes each where the running build keeps their variable (the hotfix
 * reordered these globals one by one; x4/build_table.h maps every byte of the regions). */
static unsigned char *vpl_region_byte(const vpl_region *r, unsigned char *base, unsigned char *player,
                                      unsigned j) {
    return r->base == VPL_BASE_IMAGE ? X4B(base, r->offset + j) : player ? player + r->offset + j : NULL;
}
/* Copy the regions of the selected classes, in table order, live -> out. */
static int vpl_gather(unsigned char *base, unsigned char *player, unsigned cls_mask, unsigned char *out,
                      size_t capacity) {
    size_t n = 0;
    for (unsigned i = 0; i < VPL_REGION_COUNT; i++) {
        const vpl_region *r = &vpl_regions[i];
        if (!(cls_mask >> r->cls & 1u)) {
            continue;
        }
        if (!vpl_region_at(r, base, player) || n + r->size > capacity) {
            return -1;
        }
        for (unsigned j = 0; j < r->size; j++) {
            if (!sample_read(vpl_region_byte(r, base, player, j), out + n + j, 1)) {
                return -1;
            }
        }
        n += r->size;
    }
    return (int)n;
}
/* live <-> store in place, byte by byte (no allocation, no temporary block). */
static int vpl_exchange(unsigned char *base, unsigned char *player, unsigned cls_mask, unsigned char *store,
                        size_t length) {
    size_t n = 0;
    for (unsigned i = 0; i < VPL_REGION_COUNT; i++) {
        const vpl_region *r = &vpl_regions[i];
        if (!(cls_mask >> r->cls & 1u)) {
            continue;
        }
        if (!vpl_region_at(r, base, player) || n + r->size > length) {
            return -1;
        }
        for (unsigned j = 0; j < r->size; j++) {
            unsigned char *at = vpl_region_byte(r, base, player, j), t = *at;
            *at = store[n + j];
            store[n + j] = t;
        }
        n += r->size;
    }
    return n == length ? (int)n : -1;
}
static uint64_t vpl_fnv(const unsigned char *data, size_t n, uint64_t h) {
    for (size_t i = 0; i < n; i++) {
        h ^= data[i];
        h *= 0x100000001b3ULL;
    }
    return h;
}
