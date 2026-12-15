/* The test limit counts from the head at the seal. A save's load size is variable. */
static int rid_limit_set(uint32_t after) {
    if (rid_mode != RID_SET || rid_sealed || !after || after > RID_LIMIT_MAX) {
        return 0;
    }
    rid_limit_after = after;
    return 1;
}

static void rid_limit_seal(uint32_t head) {
    if (rid_limit_after) {
        rid_limit = head < RID_LIMIT_MAX && rid_limit_after < RID_LIMIT_MAX - head ? head + rid_limit_after
                                                                                   : RID_LIMIT_MAX;
    }
}

/* Fold each 600-step set of shared frees in any order under the map lock. */
#define RID_FREE_EPOCH 600u
static struct {
    uint64_t total, sum, digest, epoch;
    uint32_t count, last;
} rid_frees;
#define rid_free_total rid_frees.total
#define rid_free_sum rid_frees.sum
#define rid_free_digest rid_frees.digest
#define rid_free_epoch rid_frees.epoch
#define rid_free_count rid_frees.count
#define rid_free_last rid_frees.last

static void rid_free_note(unsigned char *map, uint32_t slot) {
    if (slot < rid_base) {
        return;
    }
    rid_free_sum += lockstep_mix(((uint64_t)rid_slot_generation(map, slot) << 25) | slot);
    ++rid_free_count;
    ++rid_free_total;
}

static void rid_free_close(uint64_t tick) {
    if (tick % RID_FREE_EPOCH) {
        return;
    }
    rid_free_digest = lockstep_mix(lockstep_mix(rid_free_digest ^ tick) ^ rid_free_sum ^
                                   ((uint64_t)rid_free_count << 40));
    rid_free_epoch = tick / RID_FREE_EPOCH;
    rid_free_last = rid_free_count;
    rid_free_sum = 0;
    rid_free_count = 0;
}
