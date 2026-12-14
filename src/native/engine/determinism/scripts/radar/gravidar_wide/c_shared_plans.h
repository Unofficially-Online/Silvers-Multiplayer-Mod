static gwide_plan_t gwide_plans[GWIDE_PLANS];
static uint64_t gwide_plan_runtime[GWIDE_PLAN_POOL], gwide_plan_key[GWIDE_PLAN_POOL],
        gwide_now_runtime[GWIDE_SORT_SCRATCH];
static uint32_t gwide_plan_perm[GWIDE_PLAN_POOL], gwide_plan_used;
static uint8_t gwide_plan_class[GWIDE_PLAN_POOL];
static int64_t gwide_plan_epoch, gwide_plan_count;
static const void *gwide_plan_table;
static uint64_t gwide_plan_hits, gwide_plan_misses, gwide_plan_flushes, gwide_plan_asks,
        gwide_plan_generation;
static int gwide_plan_on = 1;
static uint64_t (*gwide_key_test)(uint64_t runtime, unsigned *klass); /* tests: world_identity_key */
