/* Border census: counts which scripts start or interrupt each other across a sector border.
 * It asks whether X4's sectors could run apart and talk by messages alone.
 * Use it in a long run of a busy save; the probe arms it at tick 300 and logs counts and the busiest pairs.
 * Turn on: native_gate_border_census = true (excluded diagnostic, off by default).
 * Limits: read only. Simulation thread only. At most 8192 distinct pairs; more only raise `full`.
 * History: docs/native/history/border_census.md */

/* How it works.
 * The keyed script RNG calls bord_note for every script scope it enters on the simulation thread. Each scope
 * gets a kind by who caused it and in which sectors both are. A script's sector is the first sector up its
 * entity's parents. The kinds that cross a border are also counted per pair: the event's keyword and both
 * scripts' names. */

/* Entry points.
 * The gate.* methods are in diagnostics/census/lua/border_census_lua.h.
 *   bord_arm()                    gate.border_census(): the probe at tick 300, UI thread
 *   bord_note(frame, source, r)   script_rng_watch (determinism/scripts/md/script_rng.h): each scope entered
 *   bord_status(out, size)        gate.border_census_status(): the probe every 600 ticks (BORDER_CENSUS)
 *   bord_row_text(i, out, size)   gate.border_row(i): the probe every 5400 ticks, all rows (BORDER_ROW) */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_border_census   excluded diagnostic, off
 *   Stop reason: none.
 *   Status: bord_status, the row border_census_status; bord_row_text, one row per pair. */

/* ---- Kinds and rows ---- */

#define BORD_ROWS 8192u
enum {
    BORD_AI_SAME,  /* a script's handler run at once inside another script's, both in one sector */
    BORD_AI_OTHER, /* the same in two sectors: a write across a border inside a step */
    BORD_AI_NONE,  /* the same, one of them in no sector */
    BORD_MD_AI,    /* MD inside a script's run */
    BORD_AI_MD,    /* a script inside MD's */
    BORD_MD_MD,    /* MD inside MD's */
    BORD_EV_SAME,  /* an event X4 delivers, its first object in the handler's sector */
    BORD_EV_OTHER, /* the same in another sector: a message across a border */
    BORD_EV_NONE,  /* the same with no object or no sector */
    BORD_EV_MD,    /* an MD cue's event */
    BORD_RUN,      /* a script's own timed run */
    BORD_KINDS
};
static const char *const bord_names[BORD_KINDS] = {"ai_same", "ai_other", "ai_none", "md_ai",
                                                   "ai_md",   "md_md",    "ev_same", "ev_other",
                                                   "ev_none", "ev_md",    "run"};
#define BORD_SECTOR_VT 0x2b1ea48u /* U::Sector's vtable */
/* One pair of the table: kind, event keyword and both scripts' names. */
typedef struct {
    uint64_t key, count, first;
    uint32_t keyword;
    uint8_t kind;
    char from[48], to[48];
} bord_row;

/* ---- State ---- */

/* Written by bord_note on the simulation thread, without a lock. The table, bord_first and bord_on are set at
 * arming on the UI thread, which also reads the status and rows: a torn count in a row is possible. */
static bord_row *bord_table; /* BORD_ROWS rows, open addressing by key */
/* Scopes per kind; pairs that found no row; the step it was armed at. */
static uint64_t bord_counts[BORD_KINDS], bord_full, bord_first;
static unsigned bord_used; /* rows in use */
static int bord_on;

/* ---- The sector of a script ---- */

/* The runtime ID of the first sector up the component's parents; 0 when there is none. */
static uint64_t bord_sector(uintptr_t component) {
    for (unsigned depth = 0; component && depth < 24u; depth++) {
        uintptr_t vt = 0, up = 0;
        uint64_t id = 0;
        if (!script_rng_read((void *)component, &vt, 8)) {
            return 0;
        }
        if (vt == (uintptr_t)X4P(BORD_SECTOR_VT)) {
            return script_rng_read((void *)(component + 8), &id, 8) ? id : 0;
        }
        if (!script_rng_read((void *)(component + 0x70), &up, 8)) {
            return 0;
        }
        component = up;
    }
    return 0;
}
/* The sector of an AI script's entity; 0 for MD and when there is none. */
static uint64_t bord_frame_sector(const script_rng_frame *f) {
    uintptr_t entity = 0;
    return f->id.kind == SCRIPT_RNG_AI && f->id.local &&
                           script_rng_read((void *)(f->id.local + 0x120), &entity, 8)
                   ? bord_sector(entity)
                   : 0;
}

/* ---- Counting ---- */

/* A frame's script name for a row, blanks as '_'; "-" without a frame. */
static void bord_copy(char out[48], const script_rng_frame *f) {
    const char *name = f ? f->id.name[0]                                       ? f->id.name
                               : f->owner && f->owner->id.local == f->id.local ? f->owner->id.name
                                                                               : ""
                         : "-";
    size_t n = strlen(name);
    if (n > 47) {
        n = 47;
    }
    memcpy(out, name, n);
    out[n] = 0;
    for (size_t i = 0; i < n; i++) {
        if (out[i] == ' ') {
            out[i] = '_';
        }
    }
}
/* One script scope entered: its kind, and the pair's row when it crosses. */
static void bord_note(const script_rng_frame *f, unsigned source, uintptr_t record) {
    const script_rng_frame *p = f->parent;
    if (p && p->id.local == f->id.local && f->id.local) {
        return; /* the same script's own nested run */
    }
    const int ai = f->id.kind == SCRIPT_RNG_AI, event = source != SR_EXEC && source != SR_RANGE;
    unsigned kind;
    uint32_t keyword = 0;
    unsigned char e[24];
    uint64_t object = 0;
    if (event && record && script_rng_read((void *)record, e, sizeof(e))) {
        uint32_t tag;
        memcpy(&keyword, e, 4);
        memcpy(&tag, e + 8, 4);
        if (tag == 0xa) {
            /* the event's first value is a component */
            memcpy(&object, e + 16, 8);
        }
    }
    if (p && p->id.kind) {
        if (ai && p->id.kind == SCRIPT_RNG_AI) {
            const uint64_t a = bord_frame_sector(p), b = bord_frame_sector(f);
            kind = !a || !b ? BORD_AI_NONE : a == b ? BORD_AI_SAME : BORD_AI_OTHER;
        } else {
            kind = ai ? BORD_MD_AI : p->id.kind == SCRIPT_RNG_AI ? BORD_AI_MD : BORD_MD_MD;
        }
    } else if (!event) {
        ++bord_counts[BORD_RUN];
        return;
    } else if (!ai) {
        kind = BORD_EV_MD;
    } else {
        /* a delivered event: its first object through X4's registry Find */
        void *map = *(void **)(X4P(0x6cf1500));
        const uint64_t a = object && map ? bord_sector((uintptr_t)((world_hash_find_fn)(X4P(0xced70)))(
                                                   map, object, 4))
                                         : 0,
                       b = bord_frame_sector(f);
        kind = !a || !b ? BORD_EV_NONE : a == b ? BORD_EV_SAME : BORD_EV_OTHER;
    }
    ++bord_counts[kind];
    char from[48], to[48];
    bord_copy(from, p);
    bord_copy(to, f);
    uint64_t key = 0xcbf29ce484222325ULL;
    for (const char *c = from; *c; c++) {
        key = (key ^ (unsigned char)*c) * 0x100000001b3ULL;
    }
    for (const char *c = to; *c; c++) {
        key = (key ^ (unsigned char)*c) * 0x100000001b3ULL;
    }
    key = lockstep_mix(key ^ ((uint64_t)keyword << 8) ^ kind) | 1u;
    for (unsigned n = 0, s = (unsigned)key & (BORD_ROWS - 1u); n < 64u;
         n++, s = (s + 1u) & (BORD_ROWS - 1u)) {
        bord_row *r = &bord_table[s];
        if (r->key == key) {
            ++r->count;
            return;
        }
        if (!r->key) {
            r->key = key;
            r->count = 1;
            r->first = stats.issued;
            r->keyword = keyword;
            r->kind = (uint8_t)kind;
            memcpy(r->from, from, 48);
            memcpy(r->to, to, 48);
            ++bord_used;
            return;
        }
    }
    ++bord_full;
}

/* ---- Arming ---- */

/* gate.border_census(): on the UI thread once the script streams are armed. 1 when armed. */
static int bord_arm(void) {
    if (bord_on) {
        return 1;
    }
    if (!script_rng_armed || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!bord_table) {
        bord_table =
                VirtualAlloc(NULL, sizeof(*bord_table) * BORD_ROWS, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }
    if (!bord_table) {
        return 0;
    }
    bord_first = stats.issued;
    script_rng_watch = bord_note;
    return bord_on = 1;
}

/* ---- Status and rows ---- */

static int bord_status(char *out, size_t capacity) {
    int n = snprintf(out, capacity, "on=%d first=%llu rows=%u full=%llu", bord_on,
                     (unsigned long long)bord_first, bord_used, (unsigned long long)bord_full);
    for (unsigned k = 0; k < BORD_KINDS && n > 0 && (size_t)n < capacity; k++) {
        n += snprintf(out + n, capacity - (size_t)n, " %s=%llu", bord_names[k],
                      (unsigned long long)bord_counts[k]);
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}
/* Row i (0..BORD_ROWS-1) of the table: 0 an empty slot, -1 past the end. */
static int bord_row_text(unsigned i, char *out, size_t capacity) {
    if (!bord_table || i >= BORD_ROWS) {
        return -1;
    }
    const bord_row *r = &bord_table[i];
    if (!r->key) {
        return 0;
    }
    int n = snprintf(out, capacity, "kind=%s keyword=%u count=%llu first=%llu from=%s to=%s",
                     bord_names[r->kind], r->keyword, (unsigned long long)r->count,
                     (unsigned long long)r->first, r->from[0] ? r->from : "-", r->to[0] ? r->to : "-");
    return n > 0 && (size_t)n < capacity ? n : 0;
}
