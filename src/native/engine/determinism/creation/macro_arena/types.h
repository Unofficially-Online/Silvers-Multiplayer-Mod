/* Macro arena, part: the module's types and constants and the table of the three rewritten calls; it
 * defines no other variable and no function. Included first by macro_arena.h. */

/* ---- X4's code (9.00 addresses; the build table maps later builds) and the arena's layout ---- */

#define MA_SITES 3u
#define MA_STOP_REASON 175u /* 174 pick order */
#define MA_SLOT 0x200u
#define MA_REGION (((SIZE_T)1 << 32) * MA_SLOT)
#define MA_BASE 0x200000000000ull
#define MA_TABLE_BITS 18u
#define MA_TABLE (1u << MA_TABLE_BITS)
#define MA_PROBES 65536u
#define MA_RING 1024u
#define MA_STUB 0x20u
#define MA_ALLOC 0x14b7140u
#define MA_FREE 0x14dbee0u
#define MA_ATTR 0xccff0u
#define MA_NAME_ATTR 0x1acu
#define MA_ID 0x20u
#define MA_AUDIT_EVERY 600u
enum {
    MA_SITE_MACRO = 0,
    MA_SITE_UI = 1,
    MA_SITE_FREE = 2
};
/* Kinds of row. */
enum {
    MA_ROW_COLLISION = 0,
    MA_ROW_DUPLICATE = 1,
    MA_ROW_UI = 2,
    MA_ROW_FALLBACK = 3,
    MA_ROW_OUTSIDE = 4,
    MA_ROW_MISPLACED = 5
};
/* The three calls rewritten; each pinned by the 32 bytes around it. */
static const struct {
    uint32_t site, target;
    const char *sha, *name;
} ma_sites[MA_SITES] = {
        {0xa2e7e0u, MA_ALLOC, "8d9a945ed5fa3f5293701742e76099a911aa13796f632a1fba62b50c8305991c", "macro"},
        {0x8d21d2u, MA_ALLOC, "0f258b7d37830e8191913a403a5ee47cabb4d1d7de5cf2cbf237c79c123bb41b", "ui"},
        {0xa27148u, MA_FREE, "190fa620073cee897396b2429b30811c02702f7c0847ecc92e768a861ba48fa0", "free"},
};

typedef void *(*ma_alloc_fn)(size_t, void *, void *, void *, uint32_t);
typedef void (*ma_free_fn)(void *);
typedef const unsigned char *(*ma_attr_fn)(const unsigned char *, uint32_t, const unsigned char *);
typedef struct {
    uint64_t id;
    uint32_t slot;
    uint8_t used, live;
} ma_entry_t;
/* One row of the ring; ready is its index once written. */
typedef struct {
    volatile LONG64 ready;
    uint64_t tick, id, other;
    uint32_t slot;
    uint8_t kind;
} ma_row_t;
