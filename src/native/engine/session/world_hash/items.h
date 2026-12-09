/* World census part: the item table, its state, the navigation pins, the watches, the hash helpers. Included
 * by session/world_hash.h only. */

static world_hash_watch world_hash_watches[WORLD_HASH_WATCH_MAX];
static unsigned world_hash_watch_count;
static unsigned world_hash_count, world_hash_created_count, world_hash_changes, world_hash_alive,
        world_hash_class_unknown;
static unsigned world_hash_motion_unknown, world_hash_parent_unknown;
static uint64_t world_hash_tick, world_hash_scans, world_hash_failures;
static uint64_t world_hash_failure_id;
static unsigned world_hash_schema = 1;
static const char *world_hash_stage = "not_started";
static world_class_cache world_classes[512];
static unsigned world_class_count;
/* Optional per-item observer of a capture (read-only; NULL by default): the motion watch's zone membership
 * (diagnostics/watches/motion_watch.h) sees every recorded item with its live object, in key order. */
static void (*world_hash_member_note)(uint64_t tick, const world_hash_item *item, unsigned char *object);
/* Optional per-item observer after the item's domain hashes are final (read-only; NULL by default): the
 * hybrid sectors' census split (determinism/attention/hybrid.h) sorts each item into the outside or inside
 * roots. */
static void (*world_hash_after_item)(uint64_t tick, const world_hash_item *item, unsigned char *object);

/* The native bank number can differ after a different number of load/menu
 * swaps. Record it without changing either selector or any controller cursor. */
static world_bank_phase world_banks_before, world_banks_after;
static int world_banks_read(world_bank_phase *phase) {
    return world_hash_reader(X4P(0x38f4ee4), &phase->read, 4) &&
           world_hash_reader(X4P(0x2f4b6f4), &phase->write, 4) && phase->read <= 1 && phase->write <= 1 &&
           phase->read + phase->write == 1;
}

static int world_hash_watch_add(const char *text, size_t length) {
    if (!text || length != 16 || world_hash_scans || world_hash_watch_count == WORLD_HASH_WATCH_MAX) {
        return 0;
    }
    uint64_t saved = 0;
    for (size_t i = 0; i < length; i++) {
        unsigned digit = (unsigned)(text[i] >= '0' && text[i] <= '9'   ? text[i] - '0'
                                    : text[i] >= 'a' && text[i] <= 'f' ? text[i] - 'a' + 10
                                                                       : 16);
        if (digit > 15) {
            return 0;
        }
        saved = (saved << 4) | digit;
    }
    if (!saved) {
        return 0;
    }
    unsigned pos = 0;
    while (pos < world_hash_watch_count && world_hash_watches[pos].saved < saved) {
        ++pos;
    }
    if (pos < world_hash_watch_count && world_hash_watches[pos].saved == saved) {
        return 0;
    }
    memmove(world_hash_watches + pos + 1, world_hash_watches + pos,
            (world_hash_watch_count - pos) * sizeof(*world_hash_watches));
    memset(world_hash_watches + pos, 0, sizeof(*world_hash_watches));
    world_hash_watches[pos].saved = saved;
    ++world_hash_watch_count;
    return 1;
}

static int world_hash_add(world_hash_data *b, const void *data, unsigned length) {
    if (length > sizeof(b->data) - b->length) {
        return 0;
    }
    memcpy(b->data + b->length, data, length);
    b->length += length;
    return 1;
}
static int world_hash_read(world_hash_data *b, const void *source, unsigned length) {
    if (length > sizeof(b->data) - b->length || !world_hash_reader(source, b->data + b->length, length)) {
        return 0;
    }
    b->length += length;
    return 1;
}
