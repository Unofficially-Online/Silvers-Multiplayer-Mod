static gwide_sorted_t gwide_sorted[GWIDE_SORT_SECTORS];
static uint32_t gwide_perm[GWIDE_SORT_GROUPS], gwide_rank[GWIDE_SORT_SCRATCH];
static uint64_t gwide_keys[GWIDE_SORT_SCRATCH];
static uint8_t gwide_classes[GWIDE_SORT_SCRATCH];
static unsigned char gwide_scratch[GWIDE_SORT_SCRATCH * GWIDE_GROUP];
static unsigned gwide_sorted_count, gwide_perm_used;
static int gwide_permuted;
static uint64_t gwide_sorts, gwide_settles, gwide_moved, gwide_sectors, gwide_unmapped, gwide_order_hash;
/* The last sort's unnamed zones; QPC ticks of sort and settle. */
static uint64_t gwide_unnamed_now, gwide_sort_qpc, gwide_step_qpc, gwide_step_qpc_max;
static gwide_publish_fn gwide_inner; /* the publish gwide_publish wraps (native or the AI schedule's) */
