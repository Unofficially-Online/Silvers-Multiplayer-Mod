/* Gravidar posts (diagnostic, read only): a row for every radar contact change a unit posts.
 * A fight script's handler wakes on event_gravidar_has_scanned, and that event fired on one client only.
 * After each keyed unit apply that posted a change, one row names the added and removed contacts with each
 * one's scan inputs (position, distance, pair bound, visibility, size, flags, zone group).
 * Turn on: native_gate_gravidar_posts (diagnostic, off; needs gravidar_key_all);
 * native_gate_gravidar_posts_probe = {unit, contact} rows every apply of one unit.
 * History: docs/native/history/gravidar_posts.md */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/radar/lua/gravidar_posts_lua.h.
 *   gpost_arm(keyed)                         lua_gravidar_posts, UI thread before the first admitted frame
 *   gpost_probe_unit, gpost_probe_contact    written by lua_gravidar_posts_probe (saved IDs)
 *   gpost_note(unit, result, saved, klass)   gravidar.h's keyed unit apply, Gravidar thread, after X4's apply
 *   gpost_restore()                          at the stop
 *   gpost_status(out, cap)                   the GRAVIDAR_POSTS row, every tick
 *   gpost_row(index, out, cap)               the GRAVIDAR_POST_ROW rows, drained by the probe */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_gravidar_posts         diagnostic, off; needs native_gate_gravidar_key_all
 *   native_gate_gravidar_posts_probe   diagnostic: {unit, contact} saved IDs; the contact may be created */

/* ---- Constants and the row ---- */

#define GPOST_RING 4096u
#define GPOST_LIST 8u
#define GPOST_SET_MAX 4096u
#define GPOST_TICK_ROWS 2048u
#define GPOST_ENTRIES_MAX 65536u /* entries walked per row */
#define GPOST_CHUNK 64u
#define GPOST_EDGE 0.97f
#define GPOST_FIND X4_RVA_UNIVERSE_ID_MAP_FIND
#define GPOST_MAP X4_RVA_UNIVERSE_ID_MAP
#define GPOST_WORKER GWIDE_WORKER
enum {
    GPOST_FOUND = 1
};
typedef void *(*gpost_find_fn)(void *, uint64_t, uint32_t);
/* klass WORLD_KEY_*; type: vtable RVA of an unmapped contact; floats as bits; group in the sector, wide: the
 * list. */
typedef struct {
    uint64_t key, runtime;
    uint32_t klass, type, pos[3], d, bound, vis, size, group;
    uint8_t flags, state, wide;
} gpost_item_t;
typedef struct {
    uint64_t tick, unit, time;
    uint32_t now, old, added, removed, edges, pos[3], range, factor, size, vis, group, groups;
    uint8_t unit_klass, flags, state, wide;
    gpost_item_t plus[GPOST_LIST], minus[GPOST_LIST], edge[GPOST_LIST];
} gpost_row_t;
/* The scanning unit's inputs as floats (the pair bound). */
typedef struct {
    float pos[3], range, factor, size;
    uint64_t runtime;
} gpost_scanner_t;

/* ---- State ---- */

/* Rows: the Gravidar thread writes, the UI thread reads (rows is Interlocked). The sets and the chunk are the
 * Gravidar thread's, guarded by busy. */
static gpost_row_t gpost_ring[GPOST_RING];
static uint64_t gpost_new[GPOST_SET_MAX], gpost_old[GPOST_SET_MAX];
static unsigned char gpost_chunk[GPOST_CHUNK * GWIDE_ENTRY];
static volatile LONG gpost_active, gpost_busy;
static int gpost_armed;
static volatile LONG64 gpost_rows;
static uint64_t gpost_posts, gpost_changes, gpost_timers, gpost_dropped, gpost_unmapped, gpost_failures,
        gpost_oversize, gpost_digest, gpost_tick, gpost_tick_rows;
static uint64_t gpost_homeless, gpost_absent;
static gpost_find_fn gpost_find_override; /* tests only */

/* ---- Contact sets ---- */

static uint32_t gpost_bits(float f) {
    uint32_t b;
    memcpy(&b, &f, 4);
    return b;
}
static float gpost_float(uint32_t bits) {
    float f;
    memcpy(&f, &bits, 4);
    return f;
}
static int gpost_read_set(const unsigned char *vector, uint64_t *out, unsigned *count) {
    uintptr_t bounds[2];
    *count = 0;
    if (!read_local(vector, bounds, 16) || bounds[1] < bounds[0] || ((bounds[1] - bounds[0]) & 7)) {
        return 0;
    }
    uint64_t n = (bounds[1] - bounds[0]) / 8;
    if (n > GPOST_SET_MAX) {
        ++gpost_oversize;
        return 0;
    }
    if (n && !read_local((void *)bounds[0], out, (size_t)n * 8)) {
        return 0;
    }
    *count = (unsigned)n;
    return 1;
}
static int gpost_cmp(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}
static void gpost_sort(uint64_t *v, unsigned n) {
    for (unsigned i = 1; i < n; i++) {
        if (v[i - 1] > v[i]) {
            qsort(v, n, 8, gpost_cmp);
            return;
        }
    }
}
static int gpost_has(const uint64_t *v, unsigned n, uint64_t id) {
    return n && bsearch(&id, v, n, 8, gpost_cmp) != NULL;
}

/* ---- Keys and classes ---- */

static void *gpost_object(uint64_t runtime) {
    void *map = NULL;
    gpost_find_fn find = gpost_find_override ? gpost_find_override : (gpost_find_fn)(void *)(X4P(GPOST_FIND));
    return runtime && read_local(X4P(GPOST_MAP), &map, 8) && map ? find(map, runtime, 4) : NULL;
}
static uint32_t gpost_class(const void *object) {
    uintptr_t vtable = 0;
    return object && read_local(object, &vtable, 8) && vtable >= (uintptr_t)image &&
                           X4R(vtable) < X4_RVA_IMAGE_END
                   ? (uint32_t)(X4R(vtable))
                   : 0;
}
/* The item's key (portable, or the runtime ID and class), as the digest uses it. */
static void gpost_key(uint64_t runtime, gpost_item_t *item) {
    unsigned klass = WORLD_KEY_NONE;
    uint64_t key = world_identity_key(runtime, &klass);
    memset(item, 0, sizeof(*item));
    item->runtime = runtime;
    item->key = key ? key : runtime;
    item->klass = key ? klass : WORLD_KEY_NONE;
    if (!key) {
        ++gpost_unmapped;
        item->type = gpost_class(gpost_object(runtime));
    }
}

/* ---- Scan entries ---- */

/* A scan entry's flags +0xb8..+0xbe as bits 0..6: live view, player view, +0x68 zero, due, active, slot 4,
 * +0x60. */
static uint8_t gpost_entry_flags(const unsigned char *entry) {
    uint8_t flags = 0;
    for (unsigned i = 0; i < 7; i++) {
        if (entry[0xb8 + i]) {
            flags |= (uint8_t)(1u << i);
        }
    }
    return flags;
}
/* The contact's scan entry against the scanner's: position, distance, the pair bound, inputs, group. */
static void gpost_geometry(const unsigned char *entry, const gpost_scanner_t *a, unsigned group,
                           unsigned wide, gpost_item_t *item) {
    float p[3], vis, size;
    memcpy(p, entry + X4_OFF_GRAVIDAR_SCAN_ENTRY_POSITION, 12);
    memcpy(&size, entry + X4_OFF_GRAVIDAR_SCAN_ENTRY_SIZE, 4);
    memcpy(&vis, entry + 0xb4, 4);
    float dx = p[0] - a->pos[0], dy = p[1] - a->pos[1], dz = p[2] - a->pos[2];
    for (unsigned i = 0; i < 3; i++) {
        item->pos[i] = gpost_bits(p[i]);
    }
    item->d = gpost_bits(sqrtf(dx * dx + dy * dy + dz * dz));
    item->bound = gpost_bits(a->range * a->factor * (vis + 1.0f) + a->size + size);
    item->vis = gpost_bits(vis);
    item->size = gpost_bits(size);
    item->flags = gpost_entry_flags(entry);
    item->group = group;
    item->wide = (uint8_t)wide;
    item->state |= GPOST_FOUND;
}
/* Keeps the GPOST_LIST smallest runtime IDs of the edge candidates, sorted. */
static void gpost_edge_add(gpost_row_t *r, const gpost_item_t *item) {
    unsigned n = r->edges < GPOST_LIST ? r->edges : GPOST_LIST, at = n;
    while (at && r->edge[at - 1].runtime > item->runtime) {
        --at;
    }
    if (at == GPOST_LIST) {
        return;
    }
    memmove(&r->edge[at + 1], &r->edge[at],
            (size_t)((n < GPOST_LIST ? n : GPOST_LIST - 1) - at) * sizeof(*item));
    r->edge[at] = *item;
    if (r->edges < GPOST_LIST) {
        ++r->edges;
    }
}
/* One walk over the sector's scan entries: the listed contacts' inputs and the edge candidates. */
static void gpost_walk(gpost_row_t *r, const uintptr_t groups[2], const gpost_scanner_t *a, unsigned now,
                       unsigned old) {
    unsigned walked = 0;
    for (uintptr_t at = groups[0]; at < groups[1]; at += GWIDE_GROUP) {
        for (unsigned wide = 0; wide < 2; wide++) {
            uintptr_t list[2];
            if (!gwide_vector((const void *)(at + (wide ? GWIDE_WIDE : GWIDE_NEAR)), GWIDE_ENTRY,
                              GPOST_ENTRIES_MAX, list)) {
                ++gpost_failures;
                continue;
            }
            unsigned group = (unsigned)((at - groups[0]) / GWIDE_GROUP);
            for (uintptr_t e = list[0]; e < list[1];) {
                size_t n = (list[1] - e) / GWIDE_ENTRY;
                if (n > GPOST_CHUNK) {
                    n = GPOST_CHUNK;
                }
                if (walked + n > GPOST_ENTRIES_MAX) {
                    ++gpost_oversize;
                    return;
                }
                if (!read_local((const void *)e, gpost_chunk, n * GWIDE_ENTRY)) {
                    ++gpost_failures;
                    break;
                }
                for (size_t k = 0; k < n; k++) {
                    const unsigned char *entry = gpost_chunk + k * GWIDE_ENTRY;
                    uint64_t id;
                    memcpy(&id, entry, 8);
                    if (id == a->runtime) {
                        continue;
                    }
                    gpost_item_t *lists[2] = {r->plus, r->minus};
                    unsigned counts[2] = {r->added, r->removed}, hit = 0;
                    for (unsigned l = 0; l < 2 && !hit; l++) {
                        for (unsigned i = 0; i < counts[l] && i < GPOST_LIST; i++) {
                            if (lists[l][i].runtime == id && !(lists[l][i].state & GPOST_FOUND)) {
                                gpost_geometry(entry, a, group, wide, &lists[l][i]);
                                hit = 1;
                                break;
                            }
                        }
                    }
                    if (hit || !gpost_has(gpost_new, now, id) || !gpost_has(gpost_old, old, id)) {
                        continue;
                    }
                    gpost_item_t item;
                    memset(&item, 0, sizeof(item));
                    item.runtime = id;
                    gpost_geometry(entry, a, group, wide, &item);
                    if (gpost_float(item.d) >= GPOST_EDGE * gpost_float(item.bound)) {
                        gpost_edge_add(r, &item);
                    }
                }
                e += n * GWIDE_ENTRY;
                walked += (unsigned)n;
            }
        }
    }
}

/* ---- Notes from the apply ---- */

/* Probe: every apply of one unit, posted or not, gives a row with probe=1 (native_gate_gravidar_posts_probe).
 */
enum {
    GPOST_PROBE = 2
};
static uint64_t gpost_probe_unit, gpost_probe_contact, gpost_probe_runtime;
static uint64_t pilot_reverse(uint64_t saved);   /* players/input/pilot_inputs.h */
static uint64_t created_runtime_of(uint64_t id); /* determinism/creation/world_created.h */
static void gpost_push(const gpost_row_t *r) {
    if (gpost_tick != r->tick) {
        gpost_tick = r->tick;
        gpost_tick_rows = 0;
    }
    if (++gpost_tick_rows > GPOST_TICK_ROWS) {
        ++gpost_dropped;
    } else {
        LONG64 index = InterlockedCompareExchange64(&gpost_rows, 0, 0);
        gpost_ring[(uint64_t)index % GPOST_RING] = *r;
        InterlockedExchange64(&gpost_rows, index + 1);
    }
}
static void gpost_probe_note(void *unit, void *result, uint64_t saved, unsigned klass) {
    if (InterlockedExchange(&gpost_busy, 1)) {
        ++gpost_failures;
        return;
    }
    DWORD error = GetLastError();
    unsigned now = 0, old = 0;
    double scan = 0;
    /* The contact as a saved ID or, with the created bit, the created ID of an object made after the load. */
    if (!gpost_probe_runtime) {
        gpost_probe_runtime = (gpost_probe_contact >> 63) ? created_runtime_of(gpost_probe_contact)
                                                          : pilot_reverse(gpost_probe_contact);
    }
    if (!gpost_read_set((unsigned char *)unit + X4_OFF_ACTIVE_GRAVIDAR_UNIT_CONTACTS, gpost_new, &now) ||
        !gpost_read_set((unsigned char *)result + X4_OFF_GRAVIDAR_SCAN_ENTRY_CONTACTS, gpost_old, &old) ||
        !x4_active_gravidar_unit_read_last_scan_time_at(unit, &scan, 8)) {
        ++gpost_failures;
        InterlockedExchange(&gpost_busy, 0);
        SetLastError(error);
        return;
    }
    gpost_sort(gpost_new, now);
    gpost_sort(gpost_old, old);
    static gpost_row_t r;
    memset(&r, 0, sizeof(r));
    r.tick = stats.issued;
    r.unit = saved;
    r.unit_klass = (uint8_t)klass;
    r.now = now;
    r.old = old;
    memcpy(&r.time, &scan, 8);
    r.state |= GPOST_PROBE;
    static unsigned char self[GWIDE_ENTRY];
    gpost_scanner_t a;
    memset(&a, 0, sizeof(a));
    const int entry = read_local(result, self, GWIDE_ENTRY);
    if (entry) {
        memcpy(a.pos, self + X4_OFF_GRAVIDAR_SCAN_ENTRY_POSITION, 12);
        memcpy(&a.size, self + X4_OFF_GRAVIDAR_SCAN_ENTRY_SIZE, 4);
        memcpy(&a.range, self + X4_OFF_GRAVIDAR_SCAN_ENTRY_RANGE, 4);
        memcpy(&a.factor, self + X4_OFF_GRAVIDAR_SCAN_ENTRY_FACTOR, 4);
        memcpy(&a.runtime, self, 8);
        for (unsigned i = 0; i < 3; i++) {
            r.pos[i] = gpost_bits(a.pos[i]);
        }
        r.range = gpost_bits(a.range);
        r.factor = gpost_bits(a.factor);
        r.size = gpost_bits(a.size);
        memcpy(&r.vis, self + 0xb4, 4);
        r.flags = gpost_entry_flags(self);
    } else {
        ++gpost_failures;
    }
    if (gpost_probe_runtime) {
        gpost_item_t item;
        gpost_key(gpost_probe_runtime, &item);
        if (gpost_has(gpost_new, now, gpost_probe_runtime)) {
            r.plus[0] = item;
            r.added = 1;
        } else {
            r.minus[0] = item;
            r.removed = 1;
        }
    }
    void *worker = NULL;
    uintptr_t groups[2] = {0, 0};
    unsigned group = 0, wide = 0;
    const unsigned char *home =
            entry && read_local(X4P(GPOST_WORKER), &worker, 8)
                    ? gwide_entry_home((const unsigned char *)worker, (const unsigned char *)result, groups,
                                       &group, &wide)
                    : NULL;
    if (home) {
        r.state |= GPOST_FOUND;
        r.group = group;
        r.wide = (uint8_t)wide;
        r.groups = (uint32_t)((groups[1] - groups[0]) / GWIDE_GROUP);
        gpost_walk(&r, groups, &a, now, old);
        for (unsigned i = 0; i < r.edges; i++) {
            gpost_item_t keyed;
            gpost_key(r.edge[i].runtime, &keyed);
            r.edge[i].key = keyed.key;
            r.edge[i].klass = keyed.klass;
            r.edge[i].type = keyed.type;
        }
    }
    gpost_push(&r);
    InterlockedExchange(&gpost_busy, 0);
    SetLastError(error);
}
/* Gravidar thread, right after one keyed apply of the unit with portable key saved; result is its scan entry.
 */
static void gpost_note(void *unit, void *result, uint64_t saved, unsigned klass) {
    if (!InterlockedCompareExchange(&gpost_active, 0, 0) || !unit || !result) {
        return;
    }
    if (gpost_probe_unit && saved == gpost_probe_unit) {
        gpost_probe_note(unit, result, saved, klass);
    }
    double scan = 0, event = 0;
    if (!x4_active_gravidar_unit_read_last_scan_time_at((unsigned char *)unit, &scan, 8) ||
        !x4_active_gravidar_unit_read_last_scanned_event_time_at((unsigned char *)unit, &event, 8)) {
        ++gpost_failures;
        return;
    }
    if (scan != event || !(scan >= 0)) {
        return; /* no post in this apply */
    }
    if (InterlockedExchange(&gpost_busy, 1)) {
        ++gpost_failures;
        return;
    }
    DWORD error = GetLastError();
    ++gpost_posts;
    unsigned now = 0, old = 0;
    if (!gpost_read_set((unsigned char *)unit + X4_OFF_ACTIVE_GRAVIDAR_UNIT_CONTACTS, gpost_new, &now) ||
        !gpost_read_set((unsigned char *)result + X4_OFF_GRAVIDAR_SCAN_ENTRY_CONTACTS, gpost_old, &old)) {
        ++gpost_failures;
        InterlockedExchange(&gpost_busy, 0);
        SetLastError(error);
        return;
    }
    gpost_sort(gpost_new, now);
    gpost_sort(gpost_old, old);
    unsigned added = 0, removed = 0;
    for (unsigned i = 0, j = 0; i < now || j < old;) {
        int add = j == old || (i < now && gpost_new[i] < gpost_old[j]),
            rem = i == now || (j < old && gpost_old[j] < gpost_new[i]);
        if (!add && !rem) {
            ++i;
            ++j;
            continue;
        }
        if (add) {
            ++added;
            ++i;
        } else {
            ++removed;
            ++j;
        }
    }
    if (!added && !removed) {
        ++gpost_timers;
        InterlockedExchange(&gpost_busy, 0);
        SetLastError(error);
        return;
    }
    static gpost_row_t r;
    memset(&r, 0, sizeof(r));
    r.tick = stats.issued;
    r.unit = saved;
    r.unit_klass = (uint8_t)klass;
    r.now = now;
    r.old = old;
    memcpy(&r.time, &scan, 8);
    /* The scanning unit: its own scan entry, and its group in the sector. */
    static unsigned char self[GWIDE_ENTRY];
    gpost_scanner_t a;
    memset(&a, 0, sizeof(a));
    int entry = read_local(result, self, GWIDE_ENTRY);
    if (entry) {
        memcpy(a.pos, self + X4_OFF_GRAVIDAR_SCAN_ENTRY_POSITION, 12);
        memcpy(&a.size, self + X4_OFF_GRAVIDAR_SCAN_ENTRY_SIZE, 4);
        memcpy(&a.range, self + X4_OFF_GRAVIDAR_SCAN_ENTRY_RANGE, 4);
        memcpy(&a.factor, self + X4_OFF_GRAVIDAR_SCAN_ENTRY_FACTOR, 4);
        memcpy(&a.runtime, self, 8);
        for (unsigned i = 0; i < 3; i++) {
            r.pos[i] = gpost_bits(a.pos[i]);
        }
        r.range = gpost_bits(a.range);
        r.factor = gpost_bits(a.factor);
        r.size = gpost_bits(a.size);
        memcpy(&r.vis, self + 0xb4, 4);
        r.flags = gpost_entry_flags(self);
    } else {
        ++gpost_failures;
    }
    void *worker = NULL;
    uintptr_t groups[2] = {0, 0};
    unsigned group = 0, wide = 0;
    const unsigned char *home =
            entry && read_local(X4P(GPOST_WORKER), &worker, 8)
                    ? gwide_entry_home((const unsigned char *)worker, (const unsigned char *)result, groups,
                                       &group, &wide)
                    : NULL;
    if (home) {
        r.state |= GPOST_FOUND;
        r.group = group;
        r.wide = (uint8_t)wide;
        r.groups = (uint32_t)((groups[1] - groups[0]) / GWIDE_GROUP);
    } else {
        ++gpost_homeless;
    }
    uint64_t hash = 0;
    for (unsigned i = 0, j = 0; i < now || j < old;) {
        int add = j == old || (i < now && gpost_new[i] < gpost_old[j]),
            rem = i == now || (j < old && gpost_old[j] < gpost_new[i]);
        if (!add && !rem) {
            ++i;
            ++j;
            continue;
        }
        gpost_item_t item;
        gpost_key(add ? gpost_new[i] : gpost_old[j], &item);
        if (item.klass != WORLD_KEY_NONE) {
            hash += lockstep_mix(item.key ^ ((uint64_t)add << 63) ^ ((uint64_t)item.klass << 62));
        }
        if (add) {
            if (r.added < GPOST_LIST) {
                r.plus[r.added] = item;
            }
            ++r.added;
            ++i;
        } else {
            if (r.removed < GPOST_LIST) {
                r.minus[r.removed] = item;
            }
            ++r.removed;
            ++j;
        }
    }
    if (home) {
        gpost_walk(&r, groups, &a, now, old);
        for (unsigned i = 0; i < r.edges; i++) {
            gpost_item_t keyed;
            gpost_key(r.edge[i].runtime, &keyed);
            r.edge[i].key = keyed.key;
            r.edge[i].klass = keyed.klass;
            r.edge[i].type = keyed.type;
        }
    }
    for (unsigned i = 0; i < r.added && i < GPOST_LIST; i++) {
        if (!(r.plus[i].state & GPOST_FOUND)) {
            ++gpost_absent;
        }
    }
    for (unsigned i = 0; i < r.removed && i < GPOST_LIST; i++) {
        if (!(r.minus[i].state & GPOST_FOUND)) {
            ++gpost_absent;
        }
    }
    ++gpost_changes;
    gpost_digest += lockstep_mix(
            lockstep_seed(0x58344c4750535453ULL, r.tick, saved, hash, klass, 0)); /* "X4LGPSTS" */
    gpost_push(&r);
    InterlockedExchange(&gpost_busy, 0);
    SetLastError(error);
}

/* ---- Arming ---- */

/* Before the first admitted frame, on the UI thread, with the keyed unit apply armed. */
static int gpost_arm(int keyed) {
    if (gpost_armed) {
        return stats.active != 0;
    }
    if (!keyed || !stats.active || (boot_mode && boot_phase) || stats.issued ||
        GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    gpost_rows = 0;
    gpost_posts = gpost_changes = gpost_timers = gpost_dropped = gpost_unmapped = gpost_failures =
            gpost_oversize = gpost_digest = gpost_tick_rows = 0;
    gpost_homeless = gpost_absent = 0;
    gpost_tick = UINT64_MAX;
    gpost_armed = 1;
    InterlockedExchange(&gpost_active, 1);
    return 1;
}
static void gpost_restore(void) {
    InterlockedExchange(&gpost_active, 0);
}

/* ---- Rows and status ---- */

static char gpost_klass_char(uint32_t klass) {
    return klass == WORLD_KEY_SAVED ? 's' : klass == WORLD_KEY_CREATED ? 'c' : 'u';
}
/* A gathered item's values: position, distance, bound, visibility, size, flags, zone and width. */
static void gpost_list_values(status_row *list, const gpost_item_t *t) {
    status_append_text(list, "{p=");
    status_append_hex_digits(list, t->pos[0], 8);
    status_append_text(list, ",");
    status_append_hex_digits(list, t->pos[1], 8);
    status_append_text(list, ",");
    status_append_hex_digits(list, t->pos[2], 8);
    status_append_text(list, " d=");
    status_append_hex_digits(list, t->d, 8);
    status_append_text(list, " b=");
    status_append_hex_digits(list, t->bound, 8);
    status_append_text(list, " v=");
    status_append_hex_digits(list, t->vis, 8);
    status_append_text(list, " s=");
    status_append_hex_digits(list, t->size, 8);
    status_append_text(list, " fl=");
    status_append_hex(list, t->flags);
    status_append_text(list, " z=");
    status_append_uint(list, t->group);
    status_append_char(list, t->wide ? 'w' : 'n');
    status_append_text(list, "}");
}
static int gpost_list(char *out, size_t cap, const gpost_item_t *items, unsigned count) {
    unsigned shown = count < GPOST_LIST ? count : GPOST_LIST;
    if (cap) {
        out[0] = 0;
    }
    if (!shown) {
        return 0;
    }
    status_row list = status_begin(out, cap);
    for (unsigned i = 0; i < shown; i++) {
        const gpost_item_t *t = &items[i];
        status_append_text(&list, i ? "," : "");
        if (t->klass == WORLD_KEY_NONE) {
            status_append_text(&list, "u:");
            status_append_hex_u64(&list, t->key);
            status_append_text(&list, "/");
            status_append_hex_digits(&list, t->type, 8);
        } else {
            status_append_char(&list, gpost_klass_char(t->klass));
            status_append_text(&list, ":");
            status_append_hex64(&list, t->key);
        }
        if (!(t->state & GPOST_FOUND)) {
            status_append_text(&list, "{z=-}"); /* not gathered by this scan */
            continue;
        }
        gpost_list_values(&list, t);
    }
    return status_end_or_negative(&list);
}
/* A post row's zone: group/groups and w (wide) or n when the unit was gathered, else -. */
static void gpost_zone_text(status_row *zone_text, const gpost_row_t *r) {
    if (r->state & GPOST_FOUND) {
        status_append_uint(zone_text, r->group);
        status_append_text(zone_text, "/");
        status_append_uint(zone_text, r->groups);
        status_append_char(zone_text, r->wide ? 'w' : 'n');
    } else {
        status_append_text(zone_text, "-");
    }
}
static int gpost_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&gpost_rows, 0, 0);
    if ((LONG64)index >= count) {
        return 0;
    }
    status_row row = status_begin(out, cap);
    if (count > (LONG64)GPOST_RING && index < (uint64_t)(count - (LONG64)GPOST_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const gpost_row_t *r = &gpost_ring[index % GPOST_RING];
    static char plus[1536], minus[1536], edge[1536], zone[48];
    if (gpost_list(plus, sizeof(plus), r->plus, r->added) < 0 ||
        gpost_list(minus, sizeof(minus), r->minus, r->removed) < 0 ||
        gpost_list(edge, sizeof(edge), r->edge, r->edges) < 0) {
        return 0;
    }
    status_row zone_text = status_begin(zone, sizeof(zone));
    gpost_zone_text(&zone_text, r);
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_key(&row, "unit");
    status_append_char(&row, gpost_klass_char(r->unit_klass));
    status_append_text(&row, ":");
    status_append_hex64(&row, r->unit);
    status_key(&row, "sizes");
    status_append_uint(&row, r->old);
    status_append_text(&row, "/");
    status_append_uint(&row, r->now);
    status_uint(&row, "added", r->added);
    status_uint(&row, "removed", r->removed);
    status_hex64(&row, "time", r->time);
    status_key(&row, "a");
    status_append_text(&row, "{p=");
    status_append_hex_digits(&row, r->pos[0], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->pos[1], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->pos[2], 8);
    status_hex_digits(&row, "r", r->range, 8);
    status_hex_digits(&row, "f", r->factor, 8);
    status_hex_digits(&row, "s", r->size, 8);
    status_hex_digits(&row, "v", r->vis, 8);
    status_hex(&row, "fl", r->flags);
    status_key(&row, "z");
    status_append_text(&row, zone);
    status_append_text(&row, "}");
    status_text(&row, "plus", plus);
    status_text(&row, "minus", minus);
    status_text(&row, "edge", edge);
    if (r->state & GPOST_PROBE) {
        status_text(&row, "probe", "1");
    }
    return status_end(&row);
}
static int gpost_status(char *out, size_t cap) {
    status_row row = status_begin(out, cap);
    status_int(&row, "armed", gpost_armed);
    status_int(&row, "active", gpost_active);
    status_u64(&row, "posts", gpost_posts);
    status_u64(&row, "changes", gpost_changes);
    status_u64(&row, "timers", gpost_timers);
    status_i64(&row, "rows", gpost_rows);
    status_u64(&row, "dropped", gpost_dropped);
    status_u64(&row, "unmapped", gpost_unmapped);
    status_u64(&row, "oversize", gpost_oversize);
    status_u64(&row, "homeless", gpost_homeless);
    status_u64(&row, "absent", gpost_absent);
    status_u64(&row, "failures", gpost_failures);
    status_hex64(&row, "digest", gpost_digest);
    return status_end(&row);
}
