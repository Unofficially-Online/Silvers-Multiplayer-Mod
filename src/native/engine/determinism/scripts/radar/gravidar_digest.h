/* Gravidar digest (diagnostic, read only): per tick, a hash of every radar input the world hash misses.
 * Per keyed radar unit: its radar factor, class and scan times; the Gravidar's active-source lists; and each
 * field sector's factor-pass deadline and attention. Digests that part between clients name the first tick
 * and the kind of input. Turn on: native_gate_gravidar_digest (diagnostic, off);
 * native_gate_gravidar_digest_rows = N adds a row per change (every change for N ticks, then factors only).
 * Limits: units without a portable key are counted only. History: docs/native/history/gravidar_digest.md */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/radar/lua/gravidar_digest_lua.h.
 *   gdig_arm(rows)               lua_gravidar_digest, UI thread before the first step
 *   gdig_frame()                 lua_gravidar_digest_frame: every admitted tick, the radar pass joined
 *   gdig_status(out, capacity)   the status row, with the frame
 *   gdig_row(index, out, cap)    the GRAVIDAR_DIGEST_ROW rows, drained by the probe
 *   gdig_tree(head, visit)       also product code: gravidar_deadlines.h walks the unit trees with it */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_gravidar_digest        diagnostic, off
 *   native_gate_gravidar_digest_rows   diagnostic: N = rows of every change for N ticks, then of factors */

/* ---- Constants ---- */

#define GDIG_WORKER X4_RVA_GRAVIDAR_INSTANCE
#define GDIG_VTABLE X4_RVA_GRAVIDAR_VTABLE
#define GDIG_ACTIVE X4_RVA_ACTIVE_GRAVIDAR_UNIT_VTABLE /* AI::ActiveGravidarUnit::vftable */
#define GDIG_SECTOR X4_RVA_SECTOR_VTABLE /* U::Sector::vftable */
#define GDIG_BUCKETS X4_GRAVIDAR_UNIT_BUCKETS
#define GDIG_NODE_CAP 200000u
#define GDIG_SECTOR_CAP 4096u
#define GDIG_TABLE 131072u
#define GDIG_RING 32768u
#define GDIG_ROW_TICKS_MAX 1000000u
enum {
    GDIG_ROW_ACTIVE = 0,
    GDIG_ROW_PASSIVE = 1,
    GDIG_ROW_SECTOR = 2
};
typedef struct {
    uint64_t key, times;
    uint32_t factor, extra;
    uint8_t kind;
} gdig_last_t;
typedef struct {
    uint64_t tick, key, v[3];
    uint32_t factor, extra;
    uint8_t kind, klass, first;
} gdig_row_t;

/* ---- State ---- */

/* Arming (UI thread). */
static int gdig_armed;
static unsigned gdig_row_ticks;
/* This tick's sums: UI thread, gdig_frame. */
static uint64_t gdig_tick = UINT64_MAX, gdig_units, gdig_unmapped, gdig_factors, gdig_times, gdig_classes,
                gdig_active[2], gdig_active_digest[2], gdig_active_unmapped[2];
static uint64_t gdig_passive, gdig_sectors, gdig_sector_unmapped, gdig_deadlines, gdig_attention;
/* Change rows: the last-state table and the ring (rows is Interlocked). */
static uint64_t gdig_table_count, gdig_table_full, gdig_row_drop;
static gdig_last_t *gdig_table; /* allocated by the first arming with rows, kept */
static gdig_row_t *gdig_ring;
static volatile LONG64 gdig_rows;
static const char *gdig_stage = "idle";
static const double gdig_unset = -1.0;

/* ---- Keys and last state ---- */

static uint64_t gdig_mix(uint64_t x) {
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 33;
    return x;
}
static uint64_t gdig_key(const void *component, unsigned *klass) {
    uint64_t runtime = 0;
    *klass = WORLD_KEY_NONE;
    return component && read_local((const unsigned char *)component + 8, &runtime, 8) && runtime
                   ? world_identity_key(runtime, klass)
                   : 0;
}
/* The key's slot in the last-state table, or NULL when the table is full. */
static gdig_last_t *gdig_slot(uint64_t key, int *fresh) {
    unsigned h = (unsigned)(gdig_mix(key) & (GDIG_TABLE - 1));
    *fresh = 0;
    for (unsigned n = 0; n < GDIG_TABLE; n++, h = (h + 1) & (GDIG_TABLE - 1)) {
        if (gdig_table[h].key == key) {
            return &gdig_table[h];
        }
        if (!gdig_table[h].key) {
            if (gdig_table_count >= GDIG_TABLE / 4 * 3) {
                ++gdig_table_full;
                return NULL;
            }
            gdig_table[h].key = key;
            ++gdig_table_count;
            *fresh = 1;
            return &gdig_table[h];
        }
    }
    ++gdig_table_full;
    return NULL;
}
static void gdig_push(unsigned kind, unsigned klass, uint64_t key, uint32_t factor, uint32_t extra,
                      const uint64_t v[3], int first) {
    LONG64 index = InterlockedIncrement64(&gdig_rows) - 1;
    gdig_row_t *r = &gdig_ring[(uint64_t)index % GDIG_RING];
    r->tick = gdig_tick;
    r->key = key;
    memcpy(r->v, v, 24);
    r->factor = factor;
    r->extra = extra;
    r->kind = (uint8_t)kind;
    r->klass = (uint8_t)klass;
    r->first = (uint8_t)first;
}
/* Rows of one keyed unit or field sector against its last state. */
static void gdig_track(unsigned kind, unsigned klass, uint64_t key, uint32_t factor, uint32_t extra,
                       const uint64_t v[3]) {
    if (!gdig_row_ticks || !gdig_table || !gdig_ring) {
        return;
    }
    int fresh;
    gdig_last_t *last = gdig_slot(key, &fresh);
    uint64_t times = gdig_mix(v[0] ^ gdig_mix(v[1] ^ gdig_mix(v[2])));
    if (!last) {
        ++gdig_row_drop;
        return;
    }
    if (fresh) {
        last->times = times;
        last->factor = factor;
        last->extra = extra;
        last->kind = (uint8_t)kind;
        uint64_t unset;
        memcpy(&unset, &gdig_unset, 8);
        float one = 1.0f;
        uint32_t one_bits;
        memcpy(&one_bits, &one, 4);
        int pristine = kind != GDIG_ROW_SECTOR && factor == one_bits &&
                       (kind == GDIG_ROW_PASSIVE || (v[0] == unset && v[1] == unset && v[2] == unset));
        if (!pristine) {
            gdig_push(kind, klass, key, factor, extra, v, 1);
        }
        return;
    }
    int factor_changed = last->factor != factor,
        other_changed = last->times != times || last->extra != extra || last->kind != kind;
    last->times = times;
    last->factor = factor;
    last->extra = extra;
    last->kind = (uint8_t)kind;
    if (!factor_changed && !other_changed) {
        return;
    }
    if (kind == GDIG_ROW_SECTOR || factor_changed || gdig_tick <= gdig_row_ticks) {
        gdig_push(kind, klass, key, factor, extra, v, 0);
    }
}

/* ---- One unit ---- */

static int gdig_unit(unsigned char *unit) {
    unsigned klass;
    uint64_t key = gdig_key(unit, &klass);
    uint32_t factor = 0;
    uint64_t times[3] = {0, 0, 0};
    void *vtable = NULL;
    if (!key) {
        ++gdig_unmapped;
        return 1;
    }
    x4_gravidar_unit_read_radar_factor_at(unit, &factor, 4);
    read_local(unit, &vtable, 8);
    int active = vtable == (void *)(X4P(GDIG_ACTIVE));
    uint32_t rva = (unsigned char *)vtable >= image && (unsigned char *)vtable < X4P(X4_RVA_IMAGE_END)
                           ? (uint32_t)(X4R((unsigned char *)vtable))
                           : 0xffffffffu;
    gdig_factors += gdig_mix(key ^ gdig_mix(factor));
    if (active) {
        x4_active_gravidar_unit_read_last_scan_time_at(unit, times, 24);
        gdig_times += gdig_mix(key ^ gdig_mix(times[0] ^ gdig_mix(times[1] ^ gdig_mix(times[2]))));
    } else {
        ++gdig_passive;
    }
    gdig_classes += gdig_mix(key ^ gdig_mix(rva));
    ++gdig_units;
    gdig_track(active ? GDIG_ROW_ACTIVE : GDIG_ROW_PASSIVE, klass, key, factor, rva, times);
    return 1;
}

/* ---- Unit table walk ---- */

/* In-order walk of one bucket's tree; visit returning 0 stops it. gravidar_deadlines.h uses it too. */
static int gdig_tree(const unsigned char *head, int (*visit)(unsigned char *)) {
    const unsigned char *stack[64], *node = NULL;
    unsigned depth = 0, count = 0;
    if (!read_local(head + 8, &node, 8)) {
        return 0;
    }
    while (node || depth) {
        while (node) {
            if (depth == 64 || ++count > GDIG_NODE_CAP) {
                return 0;
            }
            stack[depth++] = node;
            if (!read_local(node + 8, &node, 8)) {
                return 0;
            }
        }
        node = stack[--depth];
        const unsigned char *unit = NULL;
        if (!read_local(node + X4_OFF_GRAVIDAR_UNIT_TREE_NODE_UNIT, &unit, 8)) {
            return 0;
        }
        if (unit && !visit((unsigned char *)unit)) {
            return 0;
        }
        if (!read_local(node + X4_OFF_GRAVIDAR_UNIT_TREE_NODE_RIGHT, &node, 8)) {
            return 0;
        }
    }
    return 1;
}

/* ---- Active sources and field sectors ---- */

static int gdig_vector(const unsigned char *at, unsigned which) {
    uintptr_t bounds[2];
    if (!read_local(at, bounds, sizeof(bounds)) || bounds[1] < bounds[0] || ((bounds[1] - bounds[0]) & 7) ||
        (bounds[1] - bounds[0]) / 8 > GDIG_NODE_CAP) {
        return 0;
    }
    for (uintptr_t p = bounds[0]; p < bounds[1]; p += 8) {
        const void *component = NULL;
        if (!read_local((const void *)p, &component, 8)) {
            return 0;
        }
        unsigned klass;
        uint64_t key = gdig_key(component, &klass);
        if (!key) {
            ++gdig_active_unmapped[which];
            continue;
        }
        gdig_active_digest[which] += gdig_mix(key);
        ++gdig_active[which];
    }
    return 1;
}
/* Field sectors of the Gravidar's sector list: deadline and attention. The
 * list is read without its lock; the pass that uses it is joined. */
static int gdig_sector_list(const unsigned char *worker) {
    uintptr_t bounds[2];
    if (!x4_gravidar_read_sector_list_at(worker, bounds, sizeof(bounds)) || bounds[1] < bounds[0] ||
        ((bounds[1] - bounds[0]) & 31) || (!bounds[0] && bounds[1]) ||
        (bounds[1] - bounds[0]) / 32 > GDIG_SECTOR_CAP) {
        return 0;
    }
    for (uintptr_t p = bounds[0]; p < bounds[1]; p += 32) {
        const unsigned char *sector = NULL;
        void *vtable = NULL;
        unsigned char field = 0;
        int32_t attention = 0;
        uint64_t v[3] = {0, 0, 0};
        if (!read_local((const void *)p, &sector, 8)) {
            return 0;
        }
        if (!sector || !read_local(sector, &vtable, 8) || vtable != (void *)(X4P(GDIG_SECTOR))) {
            continue;
        }
        if (!x4_sector_read_has_gravidar_field_at(sector, &field, 1) ||
            !x4_sector_read_radar_factor_due_at(sector, &v[0], 8) ||
            !x4_component_read_attention_at(sector, &attention, 4)) {
            return 0;
        }
        if (!field) {
            continue;
        }
        unsigned klass;
        uint64_t key = gdig_key(sector, &klass);
        if (!key) {
            ++gdig_sector_unmapped;
            continue;
        }
        gdig_deadlines += gdig_mix(key ^ gdig_mix(v[0]));
        gdig_attention += gdig_mix(key ^ gdig_mix((uint32_t)attention));
        ++gdig_sectors;
        gdig_track(GDIG_ROW_SECTOR, klass, key, (uint32_t)attention, 1, v);
    }
    return 1;
}

/* ---- Per tick ---- */

/* Slot 6 of an admitted frame: the Gravidar pass of this frame is joined. */
static int gdig_frame(void) {
    gdig_units = gdig_unmapped = gdig_factors = gdig_times = gdig_classes = gdig_passive = 0;
    gdig_sectors = gdig_sector_unmapped = gdig_deadlines = gdig_attention = 0;
    memset(gdig_active, 0, sizeof(gdig_active));
    memset(gdig_active_digest, 0, sizeof(gdig_active_digest));
    memset(gdig_active_unmapped, 0, sizeof(gdig_active_unmapped));
    gdig_tick = stats.issued;
    unsigned char *worker = *(unsigned char *volatile *)(X4P(GDIG_WORKER));
    void *vtable = NULL;
    if (!worker || !read_local(worker, &vtable, 8) || vtable != X4P(GDIG_VTABLE)) {
        gdig_stage = "worker";
        return 0;
    }
    for (unsigned b = 0; b < GDIG_BUCKETS; b++) {
        CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(worker + X4_OFF_GRAVIDAR_BUCKET_LOCKS + b * 0x28);
        int ok;
        EnterCriticalSection(lock);
        ok = gdig_tree(worker + X4_OFF_GRAVIDAR_BUCKET_TREES + b * X4_GRAVIDAR_BUCKET_TREE_STRIDE, gdig_unit);
        LeaveCriticalSection(lock);
        if (!ok) {
            gdig_stage = "tree";
            return 0;
        }
    }
    if (!gdig_vector(worker + X4_OFF_GRAVIDAR_PENDING_ACTIVE_SOURCES, 0) ||
        !gdig_vector(worker + X4_OFF_GRAVIDAR_PENDING_REMOVED_SOURCES, 1)) {
        gdig_stage = "active";
        return 0;
    }
    if (!gdig_sector_list(worker)) {
        gdig_stage = "sectors";
        return 0;
    }
    gdig_stage = "ok";
    return 1;
}

/* ---- Arming ---- */

/* rows: 0 none, else the number of ticks with every unit change. Repeating the
 * same arming (the loading-UI reload) is accepted, another value refused. */
static int gdig_arm(double rows) {
    if (!stats.active || GetCurrentThreadId() != ui_thread || !isfinite(rows) || rows < 0 ||
        rows > GDIG_ROW_TICKS_MAX || floor(rows) != rows) {
        return 0;
    }
    if (gdig_armed) {
        return gdig_row_ticks == (unsigned)rows;
    }
    if (stats.issued) {
        return 0;
    }
    if (rows && !gdig_table) {
        gdig_table = VirtualAlloc(NULL, sizeof(*gdig_table) * GDIG_TABLE, MEM_COMMIT | MEM_RESERVE,
                                  PAGE_READWRITE);
    }
    if (rows && !gdig_ring) {
        gdig_ring =
                VirtualAlloc(NULL, sizeof(*gdig_ring) * GDIG_RING, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }
    if (rows && (!gdig_table || !gdig_ring)) {
        return 0;
    }
    if (gdig_table) {
        memset(gdig_table, 0, sizeof(*gdig_table) * GDIG_TABLE);
    }
    gdig_table_count = gdig_table_full = gdig_row_drop = 0;
    gdig_rows = 0;
    gdig_row_ticks = (unsigned)rows;
    gdig_armed = 1;
    return 1;
}

/* ---- Status and rows ---- */

static int gdig_status(char *out, size_t capacity) {
    LONG64 rows = InterlockedCompareExchange64(&gdig_rows, 0, 0);
    status_row row = status_begin(out, capacity);
    status_u64(&row, "tick", gdig_tick == UINT64_MAX ? 0 : gdig_tick);
    status_u64(&row, "units", gdig_units);
    status_u64(&row, "unmapped", gdig_unmapped);
    status_hex64(&row, "factors", gdig_factors);
    status_hex64(&row, "times", gdig_times);
    status_hex64(&row, "classes", gdig_classes);
    status_key(&row, "active");
    status_append_u64(&row, gdig_active[0]);
    status_append_text(&row, "/");
    status_append_u64(&row, gdig_active[1]);
    status_key(&row, "active_digest");
    status_append_hex64(&row, gdig_active_digest[0]);
    status_append_text(&row, "/");
    status_append_hex64(&row, gdig_active_digest[1]);
    status_key(&row, "active_unmapped");
    status_append_u64(&row, gdig_active_unmapped[0]);
    status_append_text(&row, "/");
    status_append_u64(&row, gdig_active_unmapped[1]);
    status_text(&row, "stage", gdig_stage);
    status_u64(&row, "passive", gdig_passive);
    status_u64(&row, "sectors", gdig_sectors);
    status_u64(&row, "sector_unmapped", gdig_sector_unmapped);
    status_hex64(&row, "deadlines", gdig_deadlines);
    status_hex64(&row, "attention", gdig_attention);
    status_i64(&row, "rows", rows);
    status_uint(&row, "row_ticks", gdig_row_ticks);
    status_u64(&row, "table", gdig_table_count);
    status_u64(&row, "table_full", gdig_table_full);
    status_u64(&row, "row_drop", gdig_row_drop);
    return status_end(&row);
}
/* One row: unit kind a (active: factor, class, the three scan times) or p
 * (passive: factor, class), or sector s (attention, deadline). Values are
 * exact bits; the key is s:saved or c:created; first=1 for a first sighting. */
static int gdig_row(uint64_t index, char *out, size_t capacity) {
    LONG64 cursor = InterlockedCompareExchange64(&gdig_rows, 0, 0);
    status_row row = status_begin(out, capacity);
    if (!gdig_ring || (LONG64)index >= cursor) {
        return 0;
    }
    if (cursor > (LONG64)GDIG_RING && index < (uint64_t)(cursor - (LONG64)GDIG_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const gdig_row_t *r = &gdig_ring[index % GDIG_RING];
    char klass = r->klass == WORLD_KEY_CREATED ? 'c' : 's';
    if (r->kind == GDIG_ROW_SECTOR) {
        status_u64(&row, "index", index);
        status_u64(&row, "tick", r->tick);
        status_text(&row, "kind", "s");
        status_key(&row, "key");
        status_append_char(&row, klass);
        status_append_text(&row, ":");
        status_append_hex64(&row, r->key);
        status_uint(&row, "first", r->first);
        status_int(&row, "attention", r->factor);
        status_hex64(&row, "due", r->v[0]);
    } else if (r->kind == GDIG_ROW_PASSIVE) {
        status_u64(&row, "index", index);
        status_u64(&row, "tick", r->tick);
        status_text(&row, "kind", "p");
        status_key(&row, "key");
        status_append_char(&row, klass);
        status_append_text(&row, ":");
        status_append_hex64(&row, r->key);
        status_uint(&row, "first", r->first);
        status_hex_digits(&row, "factor", r->factor, 8);
        status_hex_digits(&row, "class", r->extra, 8);
    } else {
        status_u64(&row, "index", index);
        status_u64(&row, "tick", r->tick);
        status_text(&row, "kind", "a");
        status_key(&row, "key");
        status_append_char(&row, klass);
        status_append_text(&row, ":");
        status_append_hex64(&row, r->key);
        status_uint(&row, "first", r->first);
        status_hex_digits(&row, "factor", r->factor, 8);
        status_hex_digits(&row, "class", r->extra, 8);
        status_hex64(&row, "scan", r->v[0]);
        status_hex64(&row, "due", r->v[1]);
        status_hex64(&row, "event", r->v[2]);
    }
    return status_end(&row);
}
