/* Gravidar posts, part: the module's types and constants; it defines no variable and no function.
 * Included first by gravidar_posts.h. The Rust port's shell (rust.h) includes it too, so C and Rust read one
 * layout. */

/* ---- Constants and the row ---- */

#define GPOST_RING 4096u
#define GPOST_LIST 8u
#define GPOST_SET_MAX 4096u
#define GPOST_TICK_ROWS 2048u
#define GPOST_ENTRIES_MAX 65536u /* entries walked per row */
#define GPOST_CHUNK 64u
#define GPOST_EDGE 0.97f
#define GPOST_FIND X4_RVA_UNIVERSE_ID_MAP_FIND
#define GPOST_MAP X4_RVA_UNIVERSE_ID_MAP
#define GPOST_WORKER GWIDE_WORKER
enum {
    GPOST_FOUND = 1
};
typedef void *(*gpost_find_fn)(void *, uint64_t, uint32_t);
/* klass WORLD_KEY_*; type: vtable RVA of an unmapped contact; floats as bits; group in the sector, wide: the
 * list. */
typedef struct {
    uint64_t key, runtime;
    uint32_t klass, type, pos[3], d, bound, vis, size, group;
    uint8_t flags, state, wide;
} gpost_item_t;
typedef struct {
    uint64_t tick, unit, time;
    uint32_t now, old, added, removed, edges, pos[3], range, factor, size, vis, group, groups;
    uint8_t unit_klass, flags, state, wide;
    gpost_item_t plus[GPOST_LIST], minus[GPOST_LIST], edge[GPOST_LIST];
} gpost_row_t;
/* The scanning unit's inputs as floats (the pair bound). */
typedef struct {
    float pos[3], range, factor, size;
    uint64_t runtime;
} gpost_scanner_t;
