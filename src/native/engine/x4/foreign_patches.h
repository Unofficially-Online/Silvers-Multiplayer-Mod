/* Only exact, known X4_VR patches on a pinned build qualify for the original-byte view.
 * Partial or different bytes stay visible to the pin and fail its check. GetOffset also
 * needs the local pose held by the walk camera while its controller chain is empty.
 * FrameTick's tracker selection leaves the fixed timestep intact. */
#pragma once
typedef struct {
    uint32_t rva;
    unsigned char length;
    unsigned char original[4], patched[4];
    const char *mod, *name;
} foreign_patch;
static const foreign_patch foreign_patches[] = {
        {0x97a41au, 4, {0x76, 0x02, 0x00, 0x00}, {0x8a, 0x01, 0x00, 0x00}, "X4_VR", "GetOffset"},
        {0xfa3507u, 2, {0x74, 0x33}, {0xeb, 0x33}, "X4_VR", "FrameTick_trackir"},
        {0xfa354eu, 2, {0x74, 0x14}, {0xeb, 0x14}, "X4_VR", "FrameTick_tobii"},
        {0x9fda13u, 2, {0x74, 0x79}, {0xeb, 0x79}, "X4_VR", "bridge_onfoot"},
        {0x9fdb4du, 2, {0x73, 0x04}, {0xeb, 0x04}, "X4_VR", "bridge_lean"}};
#define FOREIGN_PATCH_COUNT (sizeof(foreign_patches) / sizeof(*foreign_patches))
#define FOREIGN_GETOFFSET 0x97a41au
static volatile LONG foreign_seen; /* bit i: foreign_patches[i] was found in place (and read as X4's bytes) */
/* 1: patch i's bytes are in place in the running image. */
static int foreign_live(unsigned i) {
    return image &&
           !memcmp(X4P(foreign_patches[i].rva), foreign_patches[i].patched, foreign_patches[i].length);
}
static int foreign_patch_active(uint32_t rva) {
    for (unsigned i = 0; i < FOREIGN_PATCH_COUNT; i++) {
        if (foreign_patches[i].rva == rva) {
            return foreign_live(i);
        }
    }
    return 0;
}
static int foreign_overlaps(const void *source, size_t bytes) {
    if (!image) {
        return 0;
    }
    const unsigned char *s = (const unsigned char *)source;
    for (unsigned i = 0; i < FOREIGN_PATCH_COUNT; i++) {
        const unsigned char *p = X4P(foreign_patches[i].rva);
        if (p < s + bytes && p + foreign_patches[i].length > s && foreign_live(i)) {
            return 1;
        }
    }
    return 0;
}
/* copy holds bytes read from source: X4's bytes put back at every known site in place inside it. */
static void foreign_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!image) {
        return;
    }
    const unsigned char *s = (const unsigned char *)source;
    for (unsigned i = 0; i < FOREIGN_PATCH_COUNT; i++) {
        const unsigned char *p = X4P(foreign_patches[i].rva);
        if (!(p < s + bytes && p + foreign_patches[i].length > s) || !foreign_live(i)) {
            continue;
        }
        for (unsigned j = 0; j < foreign_patches[i].length; j++) {
            if (p + j >= s && p + j < s + bytes) {
                ((unsigned char *)copy)[p + j - s] = foreign_patches[i].original[j];
            }
        }
        if (!(foreign_seen & (1L << i))) {
            InterlockedOr(&foreign_seen, 1L << i);
        }
    }
}
/* FrameTick is pinned from a copy after accounting for the fixed timestep. */
static inline void foreign_unpatch_tick(void *copy, size_t bytes) {
    foreign_unpatch_copy(X4P(TICK_RVA), copy, bytes);
}

/* Report the observed sites and return their count. */
static int foreign_status(char *out, size_t capacity) {
    int n = 0, count = 0;
    if (capacity) {
        out[0] = 0;
    }
    for (unsigned i = 0; i < FOREIGN_PATCH_COUNT; i++) {
        if (foreign_seen & (1L << i)) {
            int w = snprintf(out + n, capacity - (size_t)n, "%s%s:%s@%x", count ? "," : "",
                             foreign_patches[i].mod, foreign_patches[i].name, foreign_patches[i].rva);
            if (w < 0 || (size_t)(n + w) >= capacity) {
                break;
            }
            n += w;
            count++;
        }
    }
    return count;
}
