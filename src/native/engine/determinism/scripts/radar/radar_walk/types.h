/* Radar walk, part: X4's walk and its site, the modes and the records; it defines no variable and no
 * function. Included first by radar_walk.h. */

/* the walk's call in the Gravidar's sector scan */
#define RWALK_SITE X4_RVA_GRAVIDAR_SCAN_SECTOR_WALK_CALL_SITE
#define RWALK_WALK X4_RVA_COMPONENT_COLLECT_DESCENDANTS
#define RWALK_WALK_SIZE 0x11eu
/* The SHA-256 of the walk with its three addresses (rwalk_masks) as zeros: the same in both X4 builds.
 * In two halves: the build table's tool takes a whole one for a pin of the image. */
#define RWALK_WALK_SHA                 \
    "4a0737f79264c5c94ce1b73ac75c37bb" \
    "08dd38a54b6e4b1b5cb1629c0f9fecae"
#define RWALK_GROW X4_RVA_VECTOR_GROW_INSERT /* a vector of pointers, full: (vector, place, &value) */
#define RWALK_BANK X4_RVA_COMPONENT_VIEW_CACHE_INDEX /* g_ComponentViewCacheIndex, and the MoveWorker's own */
#define RWALK_BANK_MOVER 0x38f4ee0u
#define RWALK_CHILDREN X4_OFF_COMPONENT_VIEW_CHILDREN
#define RWALK_PAGE 0x1000u
#define RWALK_CHECK_MAX 65536u
enum {
    RWALK_OFF,
    RWALK_ON,
    RWALK_CHECK,
    RWALK_LEAN,
    RWALK_LEAN_CHECK
};
typedef struct {
    void **begin, **end, **room;
} rwalk_vector;
/* after: 0 asks before the accept filter (and drops the child), else after it (its children only). */
typedef struct {
    void *filter;
    unsigned char after;
} rwalk_descend;
typedef unsigned char (*rwalk_filter_fn)(void *, void *);
typedef void (*rwalk_grow_fn)(rwalk_vector *, void **, void **);
typedef void (*rwalk_fn)(void *, rwalk_vector *, void *, rwalk_descend *, unsigned char);
