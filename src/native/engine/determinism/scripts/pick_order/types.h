#include "diagnostics/mem_count/session.h"
/* Pick order, part: the limits, modes, the four pick targets with their pins and original bytes, the
 * generators and the row type (included first by pick_order.h, and by rust.h when the module is Rust). */

/* ---- Constants and X4 facts ---- */

#define PO_TARGETS 4u /* the four copies of X4's pick function */
#define PO_STOP_REASON 174u /* 173 order canon */
#define PO_RING 8192u /* rows kept */
#define PO_MAX 1024u /* entries a table may hold to be walked by us */
#define PO_CHUNKS 48u /* node chunks followed */
#define PO_NODE X4_NODE_SELECTION_TABLE_NODE_SIZE /* bytes per node in a chunk */
#define PO_STUB 0x80u /* bytes per stub on our page */
// clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
enum {PO_OFF=0,PO_OBSERVE=1,PO_CANONICAL=2};
static const struct {uint32_t rva,end;const char *sha;unsigned char orig[5];int state;} po_targets[PO_TARGETS]={
    {0x4759e0u,0x475b51u,"60e9ea4fb91f49f573bf8672a0801083d4dea5f048d40ede296c4c87234761f8",{0x40,0x53,0x48,0x83,0xec},0},
    {0x475b60u,0x475cd1u,"21df2d6562e15ad1ddb8f218e6048f77444b29c9d77608b95710bbc2a1d5e2a7",{0x40,0x53,0x48,0x83,0xec},0},
    {0x476cf0u,0x476e8bu,"50d165c4e94358916c9018f27ea30d36d70a6df5cd93a6db129a92cdc50bb22c",{0x48,0x89,0x5c,0x24,0x08},1},
    {0xe5a450u,0xe5a5ebu,"77b5261d33b8d0806ea0ea3350af70538f23abc82906fed5a5dc17c1203d4730",{0x48,0x89,0x5c,0x24,0x08},1},
};
// clang-format on
#define PO_RNG_PLAIN 0x14ddf70u
#define PO_RNG_STATE X4_RVA_RANDOM_I32_STATE
typedef uint32_t (*po_rng_plain_fn)(uint32_t);
typedef uint32_t (*po_rng_state_fn)(void *, uint32_t);

/* One row of the window: written by the picking thread, published by `ready` = its index. */
typedef struct {
    volatile LONG64 ready;
    uint64_t tick;
    uint32_t caller, size, total, draw, target, native, canon;
    int32_t mode;
    uint8_t moved;
} po_row_t;
