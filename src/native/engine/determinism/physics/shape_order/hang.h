/* Shape order, part: the step watch's look at the asset loader during a hang (diagnostic, read only).
 * It runs on the watch thread with plain reads of what other threads write. sorder_hang_base takes a look;
 * the text reports the change since then: the loader's queue depths, this module's synchronous loads, the
 * key being waited for, and the asset manager's count per type. */

#define SORDER_QUEUES 4u
/* the manager's queue i: its record (sorder_hang_text computes where it is) */
#define SORDER_QUEUE_FIRST 0x1b38u
#define SORDER_QUEUE_STRIDE 0x199bu
/* in the record: the queue's count (the load queue raises it, the loader lowers it) */
#define SORDER_QUEUE_DEPTH 0x10u
#define SORDER_TYPE_COUNTS 0x6b60ef0u
#define SORDER_TYPES 16u
static volatile LONG64 sorder_waiting;
static uint32_t sorder_hang_types[SORDER_TYPES];
static uint64_t sorder_hang_loads, sorder_hang_us;
static void sorder_hang_base(void) {
    if (!image || !read_local(X4P(SORDER_TYPE_COUNTS), sorder_hang_types, sizeof(sorder_hang_types))) {
        memset(sorder_hang_types, 0, sizeof(sorder_hang_types));
    }
    sorder_hang_loads = sorder_loads;
    sorder_hang_us = sorder_load_us;
}
static int sorder_hang_text(char *out, size_t capacity) {
    uint64_t depth[SORDER_QUEUES] = {0};
    unsigned char *manager = NULL;
    int queues = sorder_installed && sorder_mode == SORDER_SYNC && image &&
                 read_local(X4P(SORDER_ASSET_MANAGER), &manager, 8) && manager;
    for (unsigned i = 0; queues && i < SORDER_QUEUES; i++) {
        queues = read_local(manager + ((size_t)i * SORDER_QUEUE_STRIDE + SORDER_QUEUE_FIRST) * 0x28u +
                                    SORDER_QUEUE_DEPTH,
                            &depth[i], 8);
    }
    char text[48];
    if (queues) {
        snprintf(text, sizeof(text), "%llu/%llu/%llu/%llu", (unsigned long long)depth[0],
                 (unsigned long long)depth[1], (unsigned long long)depth[2], (unsigned long long)depth[3]);
    } else {
        snprintf(text, sizeof(text), "-");
    }
    const uint64_t loads = sorder_loads, us = sorder_load_us,
                   key = (uint64_t)InterlockedCompareExchange64(&sorder_waiting, 0, 0);
    char waiting[32];
    if (key) {
        snprintf(waiting, sizeof(waiting), "%u:%06x", (unsigned)((key >> 32) & 0xffu),
                 (unsigned)(key & 0xffffffu));
    } else {
        snprintf(waiting, sizeof(waiting), "-");
    }
    status_row row = status_begin(out, capacity);
    status_text(&row, "queues", text);
    status_key(&row, "sync_loads");
    status_append_text(&row, "+");
    status_append_u64(&row, loads >= sorder_hang_loads ? loads - sorder_hang_loads : 0);
    status_key(&row, "sync_load_ms");
    status_append_text(&row, "+");
    status_append_u64(&row, us >= sorder_hang_us ? (us - sorder_hang_us) / 1000 : 0);
    status_text(&row, "waiting", waiting);
    status_key(&row, "assets");
    if (!status_fits(&row)) {
        return 0;
    }
    uint32_t now[SORDER_TYPES];
    int changed = 0;
    if (image && read_local(X4P(SORDER_TYPE_COUNTS), now, sizeof(now))) {
        for (unsigned t = 0; t < SORDER_TYPES; t++) {
            if (now[t] == sorder_hang_types[t]) {
                continue;
            }
            const long long delta = (long long)now[t] - (long long)sorder_hang_types[t];
            if (changed) {
                status_append_text(&row, ",");
            }
            status_append_uint(&row, t);
            status_append_text(&row, ":");
            status_append_format(&row, "%+lld", delta); /* the sign always: no typed appender writes it */
            if (!status_fits(&row)) {
                return 0;
            }
            changed = 1;
        }
        memcpy(sorder_hang_types, now, sizeof(now));
    }
    if (!changed) {
        if (!status_has_room(&row, 1)) {
            return 0;
        }
        status_append_text(&row, "-");
    }
    sorder_hang_loads = loads;
    sorder_hang_us = us;
    return status_length(&row);
}
