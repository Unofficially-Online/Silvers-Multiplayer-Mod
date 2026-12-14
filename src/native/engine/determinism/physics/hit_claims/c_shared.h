/* The frame thread stages and resolves claims. Join saves and restores these same rows and keys.
 * The UI reads the counters without a lock. */
static const char *const hit_result_names[HIT_RESULTS] = {
        "applied", "late",  "far",      "projectile", "consumed", "target",  "owner",
        "self",    "point", "distance", "pvp_policy", "apply",    "deferred"};
static uint64_t hit_consumed[HIT_CONSUMED_CAP];
static unsigned hit_consumed_count;
static hit_staged hit_stage_ring[HIT_RING][HIT_STAGED_MAX];
static uint64_t hit_stage_tick[HIT_RING];
static unsigned hit_stage_count[HIT_RING];
static uint64_t hit_counts[HIT_RESULTS], hit_receipt_total, hit_stage_overflow;
