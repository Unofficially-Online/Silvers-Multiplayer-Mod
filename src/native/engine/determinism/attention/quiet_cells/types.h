/* Quiet cells, part: its modes, X4's data offsets and our limits, and the records the tests read (both builds). */
#pragma once
#include <emmintrin.h>

/* ---- X4's data and our limits ---- */

enum {
    QC_OFF,
    QC_CHECK,
    QC_SKIP
};
#define QC_REGIONS 512u /* regions of one cluster's list */
#define QC_FIELDS 8192u /* fields of all those regions */
#define QC_KEYS 64u /* keys of an entry's map compared in check mode */
/* an entry's map of fields: head here, root +8; a node: left +8, right +0x10, key +0x20 */
#define QC_E_MAP 0x10u
#define QC_E_COUNT 0x38u /* its size */
#define QC_E_MAP2 0x8a0u /* the second map (0xee66a0 erases from both), its size +0x28 */
#define QC_E_ZONE 0x8e0u
#define QC_E_LOCK 0x8f0u
#define QC_LEVELS 8u

typedef struct {
    const unsigned char *field;
    int32_t level;
    float radius;
    int makes;
} qc_field_t;
typedef struct {
    unsigned char *region;
    __m128 pos, col0, col1, col2, lo, hi; /* its transform (0x3dde10) as the box test uses it; its bounds */
    unsigned first, count;
    int listed; /* its fields in qc_fields, read at the first cell inside it */
} qc_region_t;
typedef struct {
    LONG64 epoch, gave_way;
    unsigned char *const *begin, *const *end;
    int usable;
    unsigned regions, fields;
    unsigned levels;
} qc_cache_t;
/* A level of the pass's store: the regions with a field of that level, and those of them in reach of its
 * window of cells. */
typedef struct {
    int32_t s;
    unsigned all, close;
    __m128 camera, reach;
    uint16_t any[QC_REGIONS], near_by[QC_REGIONS];
} qc_level_t;
typedef void *(*qc_bounds_fn)(void *);
typedef void *(*qc_transform_fn)(void *, void *, void *, uint32_t);
typedef unsigned char (*qc_makes_fn)(void *);
typedef float (*qc_size_fn)(void *);

/* What a quiet entry must still be after X4's call. */
typedef struct {
    uintptr_t zone;
    uint64_t count, count2;
    unsigned keys;
    uintptr_t key[QC_KEYS];
} qc_state_t;
typedef uint64_t (*qc_generate_fn)(void *, void *, void *, void *, void *, uint32_t, unsigned char);
