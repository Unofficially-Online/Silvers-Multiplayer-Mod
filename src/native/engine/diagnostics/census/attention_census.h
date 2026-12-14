/* Attention census: counts the live components at each attention level, by class and by sector.
 * It answers what each player's surroundings cost, and what is held at high detail that no player sees.
 * Use it in a performance run: the perfhw and perffar scenarios of tools/dev/action_tests.py arm it.
 * Turn on: native_gate_attention_census = N, a count every N ticks, 30..100000 (diagnostic, off by default).
 * Limits: read only, a few tens of ms per count. Full tables are counted, never fail the gate.
 * History: docs/native/history/attention_census.md */

/* How it works.
 * Every N ticks one walk of the component registry, by slot as session/join/join_world.h reads it, visits
 * every live component. Each is counted by class (its vtable) and level, by sector and level, and for the
 * high levels 5..11 by sector and class together. A component's sector is the first sector up its parents; a
 * parent's answer is cached for its other children. It only reads: nothing is written, hooked or called. */

/* Entry points (Lua methods registered in core/gate.c; caller tools/dev/native_gate_probe.lua).
 * The gate.* methods are in diagnostics/census/lua/attention_census_lua.h.
 *   acen_arm(every)          gate.attention_census(N): at arming, UI thread
 *   acen_run(tick)           gate.attention_census_run(tick): every N ticks, a count and its status row
 *   acen_row(i, out, size)   gate.attention_census_row(i): right after a count, rows 0.. until none
 *   acen_status(out, size)   the status text of gate.attention_census_run (ATTENTION_CENSUS) */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_attention_census   diagnostic, off: ticks between two counts, 30..100000
 *   Stop reason: none.
 *   Status: acen_status, one row (ATTENTION_CENSUS); acen_row, the rows ATTENTION_CENSUS_ROW that
 *   tools/dev/perf_far.py reads by their keys. */

/* ---- Tables ---- */

#define ACEN_REGISTRY 0x6cf1500u   /* the component registry's map */
#define ACEN_BLOCKS 0x58u          /* its 32 block pointers */
#define ACEN_SECTOR_VT 0x2b1ea48u  /* U::Sector's vtable */
#define ACEN_LEVELS 12u            /* attention levels 0..11 */
#define ACEN_CLASSES 2048u   /* powers of two */
#define ACEN_SECTORS 1024u
#define ACEN_PAIRS 16384u
#define ACEN_PAIR_FIRST 5u   /* pairs count the levels from here up */
#define ACEN_PAIR_LEVELS (ACEN_LEVELS - ACEN_PAIR_FIRST)
#define ACEN_CACHE 8192u     /* parents whose sector is known */
typedef struct {
    uintptr_t vtable;
    uint32_t levels[ACEN_LEVELS];
} acen_class;
typedef struct {
    const unsigned char *sector;
    uint64_t runtime;
    uint32_t levels[ACEN_LEVELS];
    int used;
} acen_sector;
typedef struct {
    uint32_t sector;
    uintptr_t vtable;
    uint32_t levels[ACEN_PAIR_LEVELS];
} acen_pair;

/* ---- State (UI thread: arming, counting and rows) ---- */

/* The open-addressed tables of one count; a table more than half full counts into acen_full instead. */
static acen_class acen_classes[ACEN_CLASSES];
static acen_sector acen_sectors[ACEN_SECTORS];
static acen_pair acen_pairs[ACEN_PAIRS];
static struct {
    const unsigned char *parent;
    uint32_t sector;
} acen_cache[ACEN_CACHE];
static unsigned acen_class_count, acen_sector_count, acen_pair_count, acen_every; /* acen_every 0: off */
static uint32_t acen_rows_class[ACEN_CLASSES],
        acen_rows_pair[ACEN_PAIRS];   /* the used entries, sorted for the rows */
static uint32_t acen_levels[ACEN_LEVELS]; /* every live component, per level */
/* The last count's tick, total and time in us; failed reads; full tables (classes, sectors, pairs); runs. */
static uint64_t acen_tick = UINT64_MAX, acen_total, acen_faults, acen_full[3], acen_us, acen_runs;
static unsigned char *acen_registry; /* tests: a synthetic registry; NULL: the engine's */
static uint32_t acen_block_slots = 1u << 20; /* tests shrink it */
static uintptr_t acen_sector_vt; /* tests: their own sector vtable; 0: the image's */

/* ---- Arming ---- */

static int acen_arm(double every) {
    if (!isfinite(every) || every < 30 || every > 100000 || floor(every) != every) {
        return 0;
    }
    acen_every = (unsigned)every;
    return 1;
}

/* ---- The sector of a component ---- */

static uint32_t acen_hash(uintptr_t a, uint32_t mask) {
    return (uint32_t)(((uint64_t)a * 0x9e3779b97f4a7c15ULL) >> 40) & mask;
}
/* The sector's index + 1 (0: none), a new entry when it is the first object of that sector. */
static uint32_t acen_sector_index(const unsigned char *sector) {
    for (uint32_t h = acen_hash((uintptr_t)sector, ACEN_SECTORS - 1u), n = 0; n < ACEN_SECTORS;
         n++, h = (h + 1u) & (ACEN_SECTORS - 1u)) {
        if (acen_sectors[h].used && acen_sectors[h].sector == sector) {
            return h + 1u;
        }
        if (!acen_sectors[h].used) {
            if (acen_sector_count >= ACEN_SECTORS / 2u) {
                break;
            }
            acen_sectors[h].used = 1;
            acen_sectors[h].sector = sector;
            ++acen_sector_count;
            if (!read_local(sector + 8, &acen_sectors[h].runtime, 8)) {
                acen_sectors[h].runtime = 0;
            }
            return h + 1u;
        }
    }
    ++acen_full[1];
    return 0;
}
/* The object's sector index + 1: itself, or the first sector up its parents. A parent's answer is cached. */
static uint32_t acen_sector_of(const unsigned char *object, uintptr_t vtable) {
    const uintptr_t sector_vt = acen_sector_vt ? acen_sector_vt : (uintptr_t)X4P(ACEN_SECTOR_VT);
    if (vtable == sector_vt) {
        return acen_sector_index(object);
    }
    const unsigned char *chain[18], *p = NULL;
    unsigned n = 0;
    uint32_t found = 0;
    if (!read_local(object + 0x70, &p, 8)) {
        ++acen_faults;
        return 0;
    }
    while (p && n < 17u) {
        const uint32_t h = acen_hash((uintptr_t)p, ACEN_CACHE - 1u);
        uintptr_t vt = 0;
        if (acen_cache[h].parent == p) {
            found = acen_cache[h].sector;
            break;
        }
        chain[n++] = p;
        if (!read_local(p, &vt, 8)) {
            ++acen_faults;
            break;
        }
        if (vt == sector_vt) {
            found = acen_sector_index(p);
            break;
        }
        if (!read_local(p + 0x70, &p, 8)) {
            ++acen_faults;
            break;
        }
    }
    for (unsigned i = 0; i < n; i++) {
        const uint32_t h = acen_hash((uintptr_t)chain[i], ACEN_CACHE - 1u);
        acen_cache[h].parent = chain[i];
        acen_cache[h].sector = found;
    }
    return found;
}

/* ---- The visit and the walk ---- */

/* One live component into the class, sector and pair tables. */
static void acen_visit(const unsigned char *object) {
    unsigned char life = 0;
    uint32_t level = 0;
    uintptr_t vtable = 0;
    if (!read_local(object, &vtable, 8) || !read_local(object + 0xd3, &life, 1) ||
        !read_local(object + 0x1ec, &level, 4)) {
        ++acen_faults;
        return;
    }
    if (life == 2) {
        return; /* dead */
    }
    if (level >= ACEN_LEVELS) {
        level = 0;
    }
    ++acen_total;
    ++acen_levels[level];
    for (uint32_t h = acen_hash(vtable, ACEN_CLASSES - 1u), n = 0;; n++, h = (h + 1u) & (ACEN_CLASSES - 1u)) {
        if (n == ACEN_CLASSES || (!acen_classes[h].vtable && acen_class_count >= ACEN_CLASSES / 2u)) {
            ++acen_full[0];
            break;
        }
        if (!acen_classes[h].vtable) {
            acen_classes[h].vtable = vtable;
            ++acen_class_count;
        }
        if (acen_classes[h].vtable == vtable) {
            ++acen_classes[h].levels[level];
            break;
        }
    }
    const uint32_t sector = acen_sector_of(object, vtable);
    if (sector) {
        ++acen_sectors[sector - 1u].levels[level];
    }
    if (level < ACEN_PAIR_FIRST) {
        return;
    }
    for (uint32_t h = acen_hash(vtable * 31u + sector, ACEN_PAIRS - 1u), n = 0;;
         n++, h = (h + 1u) & (ACEN_PAIRS - 1u)) {
        if (n == ACEN_PAIRS || (!acen_pairs[h].vtable && acen_pair_count >= ACEN_PAIRS / 2u)) {
            ++acen_full[2];
            break;
        }
        if (!acen_pairs[h].vtable) {
            acen_pairs[h].vtable = vtable;
            acen_pairs[h].sector = sector;
            ++acen_pair_count;
        }
        if (acen_pairs[h].vtable == vtable && acen_pairs[h].sector == sector) {
            ++acen_pairs[h].levels[level - ACEN_PAIR_FIRST];
            break;
        }
    }
}
/* The rows' order: classes by vtable, pairs by the sector's runtime ID, then vtable. */
static int acen_class_order(const void *a, const void *b) {
    const uintptr_t x = acen_classes[*(const uint32_t *)a].vtable,
                    y = acen_classes[*(const uint32_t *)b].vtable;
    return x < y ? -1 : x > y;
}
static int acen_pair_order(const void *a, const void *b) {
    const acen_pair *x = &acen_pairs[*(const uint32_t *)a], *y = &acen_pairs[*(const uint32_t *)b];
    const uint64_t rx = x->sector ? acen_sectors[x->sector - 1u].runtime : 0,
                   ry = y->sector ? acen_sectors[y->sector - 1u].runtime : 0;
    if (rx != ry) {
        return rx < ry ? -1 : 1;
    }
    return x->vtable < y->vtable ? -1 : x->vtable > y->vtable;
}
/* One count of the whole registry. 0: not armed, or the registry cannot be read. */
static int acen_run(uint64_t tick) {
    if (!acen_every) {
        return 0;
    }
    LARGE_INTEGER t0, t1, f;
    QueryPerformanceCounter(&t0);
    memset(acen_classes, 0, sizeof(acen_classes));
    memset(acen_sectors, 0, sizeof(acen_sectors));
    memset(acen_pairs, 0, sizeof(acen_pairs));
    memset(acen_cache, 0, sizeof(acen_cache));
    memset(acen_levels, 0, sizeof(acen_levels));
    acen_class_count = acen_sector_count = acen_pair_count = 0;
    acen_total = 0;
    unsigned char *reg = acen_registry;
    if (!reg && (!read_local(X4P(ACEN_REGISTRY), &reg, 8) || !reg)) {
        ++acen_faults;
        return 0;
    }
    for (uint32_t b = 0; b < 32u; b++) {
        unsigned char *block = NULL;
        if (!read_local(reg + ACEN_BLOCKS + 8u * b, &block, 8)) {
            ++acen_faults;
            return 0;
        }
        if (!block) {
            continue;
        }
        const uint32_t buckets = (acen_block_slots + 2u) / 3u;
        for (uint32_t k = 0; k < buckets; k++) {
            unsigned char bucket[32];
            uint32_t flags;
            if (!read_local(block + (size_t)k * 32u, bucket, 32)) {
                ++acen_faults;
                break;
            }
            memcpy(&flags, bucket + 0x1c, 4);
            /* a bucket holds three slots; a slot is live when its flag bits 1 and 4 are set */
            for (uint32_t e = 0; e < 3u && k * 3u + e < acen_block_slots; e++) {
                unsigned char *object;
                if ((flags >> (16u + 4u * e) & 5u) != 5u) {
                    continue;
                }
                memcpy(&object, bucket + 8u * e, 8);
                if (object) {
                    acen_visit(object);
                }
            }
        }
    }
    unsigned nc = 0, np = 0;
    for (uint32_t i = 0; i < ACEN_CLASSES; i++) {
        if (acen_classes[i].vtable) {
            acen_rows_class[nc++] = i;
        }
    }
    for (uint32_t i = 0; i < ACEN_PAIRS; i++) {
        if (acen_pairs[i].vtable) {
            acen_rows_pair[np++] = i;
        }
    }
    qsort(acen_rows_class, nc, sizeof(*acen_rows_class), acen_class_order);
    qsort(acen_rows_pair, np, sizeof(*acen_rows_pair), acen_pair_order);
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&f);
    acen_us = (uint64_t)((t1.QuadPart - t0.QuadPart) * 1000000 / f.QuadPart);
    acen_tick = tick;
    ++acen_runs;
    return 1;
}

/* ---- Status and rows ---- */

/* levels as "a/b/c..."; 0 when out is too small. */
static int acen_level_text(char *out, size_t cap, const uint32_t *levels, unsigned count) {
    int n = 0;
    for (unsigned i = 0; i < count; i++) {
        const int m = snprintf(out + n, cap - (size_t)n, "%s%u", i ? "/" : "", levels[i]);
        if (m <= 0 || (size_t)(n + m) >= cap) {
            return 0;
        }
        n += m;
    }
    return n;
}
static int acen_status(char *out, size_t capacity) {
    char levels[ACEN_LEVELS * 11u + 1u];
    if (!acen_level_text(levels, sizeof(levels), acen_levels, ACEN_LEVELS)) {
        return 0;
    }
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", acen_every != 0);
    status_uint(&row, "every", acen_every);
    status_u64(&row, "at", acen_tick == UINT64_MAX ? 0 : acen_tick);
    status_u64(&row, "runs", acen_runs);
    status_u64(&row, "total", acen_total);
    status_text(&row, "levels", levels);
    status_uint(&row, "classes", acen_class_count);
    status_uint(&row, "sectors", acen_sector_count);
    status_uint(&row, "pairs", acen_pair_count);
    status_u64(&row, "faults", acen_faults);
    status_key(&row, "full");
    status_append_u64(&row, acen_full[0]);
    status_append_text(&row, "/");
    status_append_u64(&row, acen_full[1]);
    status_append_text(&row, "/");
    status_append_u64(&row, acen_full[2]);
    status_u64(&row, "us", acen_us);
    return status_end(&row);
}
/* A sector's portable key; 0 for a created sector or none. */
static uint64_t acen_key_of(uint64_t runtime) {
    unsigned klass = 0;
    return runtime ? world_identity_key(runtime, &klass) : 0;
}
/* Row index: the classes, then the sectors in table order, then the pairs; 0 past the end. A vtable is
 * written as its RVA in the running image: the tool reads the class names from that build's X4.exe. */
static int acen_row(unsigned index, char *out, size_t capacity) {
    char levels[ACEN_LEVELS * 11u + 1u];
    status_row row = status_begin(out, capacity);
    const uintptr_t base = (uintptr_t)image;
    if (index < acen_class_count) {
        const acen_class *c = &acen_classes[acen_rows_class[index]];
        if (!acen_level_text(levels, sizeof(levels), c->levels, ACEN_LEVELS)) {
            return 0;
        }
        status_text(&row, "kind", "class");
        status_hex_u64(&row, "vt", c->vtable - base);
        status_text(&row, "levels", levels);
        return status_end(&row);
    }
    index -= acen_class_count;
    if (index < acen_sector_count) {
        unsigned seen = 0;
        for (uint32_t i = 0; i < ACEN_SECTORS; i++) {
            if (acen_sectors[i].used && seen++ == index) {
                if (!acen_level_text(levels, sizeof(levels), acen_sectors[i].levels, ACEN_LEVELS)) {
                    return 0;
                }
                status_text(&row, "kind", "sector");
                status_hex64(&row, "id", acen_key_of(acen_sectors[i].runtime));
                status_hex_u64(&row, "rt", acen_sectors[i].runtime);
                status_text(&row, "levels", levels);
                return status_end(&row);
            }
        }
        return 0;
    }
    index -= acen_sector_count;
    if (index < acen_pair_count) {
        const acen_pair *p = &acen_pairs[acen_rows_pair[index]];
        const uint64_t runtime = p->sector ? acen_sectors[p->sector - 1u].runtime : 0;
        if (!acen_level_text(levels, sizeof(levels), p->levels, ACEN_PAIR_LEVELS)) {
            return 0;
        }
        status_text(&row, "kind", "pair");
        status_hex64(&row, "id", acen_key_of(runtime));
        status_hex_u64(&row, "rt", runtime);
        status_hex_u64(&row, "vt", p->vtable - base);
        status_text(&row, "high", levels);
        return status_end(&row);
    }
    return 0;
}
