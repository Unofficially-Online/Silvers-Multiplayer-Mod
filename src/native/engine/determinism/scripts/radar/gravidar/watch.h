/* Gravidar, part: the contact watch (diagnostic, native_gate_gravidar_watch). */

/* For up to GRAVIDAR_WATCH_MAX watched saved IDs, each keyed apply records the unit's sets before and after
 * the call. A contact is its portable key or, without one, its runtime ID marked unmapped. Sets are sorted.
 */
#define GRAVIDAR_WATCH_MAX 8u
#define GRAVIDAR_WATCH_RING 128u
enum {
    GRAVIDAR_WATCH_SAVED = 0,
    GRAVIDAR_WATCH_CREATED = 1,
    GRAVIDAR_WATCH_UNMAPPED = 2
};
typedef struct {
    unsigned present, count;
    uint64_t ids[GRAVIDAR_CONTACT_LIMIT];
    uint8_t klass[GRAVIDAR_CONTACT_LIMIT];
} gravidar_watch_set_t;
typedef struct {
    uint64_t tick, unit, ordinal;
    unsigned ok;
    gravidar_watch_set_t sets[8];
} gravidar_watch_row_t;
static uint64_t gravidar_watch_ids[GRAVIDAR_WATCH_MAX];
static volatile LONG gravidar_watch_count;
static gravidar_watch_row_t gravidar_watch_ring[GRAVIDAR_WATCH_RING];
static gravidar_sample gravidar_watch_scratch;
static volatile LONG gravidar_watch_busy;
static volatile LONG64 gravidar_watch_cursor, gravidar_watch_failures, gravidar_watch_unmapped;
static uint64_t gravidar_watch_last_tick, gravidar_watch_last_unit, gravidar_watch_last_ordinal;
/* slot: the 1-based position in the probe's list. A slot already armed accepts only its own ID (the loading
 * UI repeats the configuration), the next free slot appends, anything else refuses. */
static int gravidar_watch_add(const char *text, size_t length, unsigned slot) {
    LONG count = gravidar_watch_count;
    if (!text || length != 16 || stats.issued || GetCurrentThreadId() != ui_thread || !slot ||
        slot > GRAVIDAR_WATCH_MAX || slot > (unsigned)count + 1) {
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
    if (slot <= (unsigned)count) {
        return gravidar_watch_ids[slot - 1] == saved;
    }
    for (LONG i = 0; i < count; i++) {
        if (gravidar_watch_ids[i] == saved) {
            return 0;
        }
    }
    gravidar_watch_ids[count] = saved;
    InterlockedIncrement(&gravidar_watch_count);
    return 1;
}
static int gravidar_watched(uint64_t saved) {
    LONG n = gravidar_watch_count;
    for (LONG i = 0; i < n; i++) {
        if (gravidar_watch_ids[i] == saved) {
            return 1;
        }
    }
    return 0;
}
static int gravidar_watch_compare(const void *a, const void *b) {
    const uint64_t *x = a, *y = b;
    if (x[0] != y[0]) {
        return x[0] < y[0] ? -1 : 1;
    }
    return x[1] < y[1] ? -1 : x[1] > y[1];
}
static void gravidar_watch_map(const gravidar_contacts *in, gravidar_watch_set_t *out) {
    uint64_t pairs[GRAVIDAR_CONTACT_LIMIT][2];
    out->present = in->present;
    out->count = in->count <= GRAVIDAR_CONTACT_LIMIT ? in->count : GRAVIDAR_CONTACT_LIMIT;
    for (unsigned i = 0; i < out->count; i++) {
        unsigned klass = WORLD_KEY_NONE;
        uint64_t key = world_identity_key(in->ids[i], &klass);
        if (key) {
            pairs[i][0] = klass == WORLD_KEY_CREATED ? GRAVIDAR_WATCH_CREATED : GRAVIDAR_WATCH_SAVED;
            pairs[i][1] = key;
        } else {
            pairs[i][0] = GRAVIDAR_WATCH_UNMAPPED;
            pairs[i][1] = in->ids[i];
            InterlockedIncrement64(&gravidar_watch_unmapped);
        }
    }
    qsort(pairs, out->count, sizeof(pairs[0]), gravidar_watch_compare);
    for (unsigned i = 0; i < out->count; i++) {
        out->klass[i] = (uint8_t)pairs[i][0];
        out->ids[i] = pairs[i][1];
    }
}
/* Called on the Gravidar thread around one keyed apply; ok=0 marks a failed read. */
static void gravidar_watch_record(uint64_t saved, int ok) {
    if (stats.issued != gravidar_watch_last_tick || saved != gravidar_watch_last_unit) {
        gravidar_watch_last_ordinal = 0;
    }
    gravidar_watch_last_tick = stats.issued;
    gravidar_watch_last_unit = saved;
    ++gravidar_watch_last_ordinal;
    LONG64 index = InterlockedCompareExchange64(&gravidar_watch_cursor, 0, 0);
    gravidar_watch_row_t *r = &gravidar_watch_ring[index % GRAVIDAR_WATCH_RING];
    r->tick = stats.issued;
    r->unit = saved;
    r->ordinal = gravidar_watch_last_ordinal;
    r->ok = (unsigned)ok;
    for (unsigned k = 0; k < 8; k++) {
        if (ok) {
            gravidar_watch_map(&gravidar_watch_scratch.contacts[k], &r->sets[k]);
        } else {
            r->sets[k].present = 0;
            r->sets[k].count = 0;
        }
    }
    if (!ok) {
        InterlockedIncrement64(&gravidar_watch_failures);
    }
    InterlockedIncrement64(&gravidar_watch_cursor);
}
static int gravidar_watch_row_text(uint64_t index, char *out, size_t capacity) {
    LONG64 cursor = InterlockedCompareExchange64(&gravidar_watch_cursor, 0, 0);
    if ((LONG64)index >= cursor) {
        return 0;
    }
    if (cursor > (LONG64)GRAVIDAR_WATCH_RING && index < (uint64_t)(cursor - (LONG64)GRAVIDAR_WATCH_RING)) {
        status_row row = status_begin(out, capacity);
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const gravidar_watch_row_t *r = &gravidar_watch_ring[index % GRAVIDAR_WATCH_RING];
    status_row row = status_begin(out, capacity);
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_hex64(&row, "unit", r->unit);
    status_u64(&row, "ord", r->ordinal);
    status_uint(&row, "ok", r->ok);
    status_key(&row, "counts");
    status_append_uint(&row, r->sets[0].count);
    status_append_text(&row, "/");
    status_append_uint(&row, r->sets[1].count);
    status_append_text(&row, "/");
    status_append_uint(&row, r->sets[2].count);
    status_append_text(&row, "/");
    status_append_uint(&row, r->sets[3].count);
    status_append_text(&row, "/");
    status_append_uint(&row, r->sets[4].count);
    status_append_text(&row, "/");
    status_append_uint(&row, r->sets[5].count);
    status_append_text(&row, "/");
    status_append_uint(&row, r->sets[6].count);
    status_append_text(&row, "/");
    status_append_uint(&row, r->sets[7].count);
    return status_end(&row);
}
/* One set as s:/c:/u: keys (u: runtime IDs are local to this client). */
static int gravidar_watch_set_text(uint64_t index, unsigned set, char *out, size_t capacity) {
    static const char kinds[3] = {'s', 'c', 'u'};
    LONG64 cursor = InterlockedCompareExchange64(&gravidar_watch_cursor, 0, 0);
    if (set > 7 || (LONG64)index >= cursor ||
        (cursor > (LONG64)GRAVIDAR_WATCH_RING && index < (uint64_t)(cursor - (LONG64)GRAVIDAR_WATCH_RING))) {
        return 0;
    }
    const gravidar_watch_set_t *s = &gravidar_watch_ring[index % GRAVIDAR_WATCH_RING].sets[set];
    status_row row = status_begin(out, capacity);
    status_u64(&row, "index", index);
    status_uint(&row, "set", set);
    status_uint(&row, "present", s->present);
    status_uint(&row, "count", s->count);
    status_key(&row, "keys");
    for (unsigned i = 0; i < s->count; i++) {
        status_append_text(&row, i ? "," : "");
        status_append_char(&row, kinds[s->klass[i] < 3 ? s->klass[i] : 2]);
        status_append_text(&row, ":");
        status_append_hex64(&row, s->ids[i]);
    }
    return status_end(&row);
}
static int gravidar_watch_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "watched", gravidar_watch_count);
    status_i64(&row, "rows", gravidar_watch_cursor);
    status_i64(&row, "evicted",
               gravidar_watch_cursor > (LONG64)GRAVIDAR_WATCH_RING
                       ? gravidar_watch_cursor - (LONG64)GRAVIDAR_WATCH_RING
                       : 0);
    status_i64(&row, "failures", gravidar_watch_failures);
    status_i64(&row, "unmapped", gravidar_watch_unmapped);
    return status_end(&row);
}
