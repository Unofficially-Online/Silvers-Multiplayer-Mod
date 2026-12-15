/* Hash nearby ship motion each step and one slice of remote space every 64 steps.
 * Sort the blocks by portable identity before publishing them. The diagnostic ring
 * keeps exact per-ship rows in hash order, including docked ships and platform state.
 * A capped walk contributes a marker. On overflow only order-independent counts remain. */
#include "x4/diagnostics/motion_layout.h"
#define MDG_PERIOD 64u
#define MDG_DEPTH 8u
#define MDG_ENTRIES_MAX 2048u              /* sectors and cluster highways */
#define MDG_SPACES_MAX 1024u               /* spaces a step hashes */
#define MDG_SPACE_CHILDREN 32768u
#define MDG_SPACE_SHIPS 2048u
#define MDG_STEP_ROWS 16384u
#define MDG_RING_STEPS 256u
#define MDG_RING_ROWS 131072u
#define MDG_FLAG_NEAR 1u
#define MDG_FLAG_SLICE 2u
#define MDG_FLAG_NOKEY 4u                  /* no portable key */
#define MDG_FLAG_UNREAD 8u                 /* its controller's state unreadable */
#define MDG_FLAG_UNKNOWN 16u               /* a controller of a kind the census does not read either */
#define MDG_FLAG_CAPPED 32u                /* a marker row: the space held too many children or ships */
#define MDG_FLAG_DOCKED 64u                /* a ship in a docking bay of a near space (space = the bay) */
/* Slice watch (diagnostic, native_gate_motion_slice_watch = k, 1..64; default off): every step, after the step's
 * hash, the ships of the slice entries of index k-1 (the sectors and highways step 64n+k-1 hashes) go into the ring
 * as extra rows, never into the hash: a WATCH row (the bank the step produced, as above) and, for a
 * NavigationController, an OTHER row: the other bank's words, count = the read selector | the controller's cursor
 * +0xc8 << 8 | 1 << 16 when its Agent (+0x40, back pointer +0xef0) is read | the Agent's +0xf79 << 20 | +0xf7a << 24,
 * ctl = the Agent's flight model vtable RVA (+0xf10; 0 none), aux = the portable key of the Agent's reference +0xef8
 * (its runtime ID with bit 63 when it has no key). A far ship of one sector showed its pose equal and its velocity
 * apart at one slice step only; the sampled rows cannot say which bank or frame it came from. */
#define MDG_FLAG_WATCH 128u
#define MDG_FLAG_OTHER 256u
#define MDG_CTL_NONE 0u
typedef struct {
    uint64_t key, space; /* portable keys (0: none) */
    uint32_t type, ctl, flags, count; /* count: a marker row's children */
    uint32_t words
            [18]; /* six vectors' x/y/z bits; a dock controller: its state's 64-bit hash in words[0..1] */
    uint64_t aux; /* a docked row: its bay's platform hash (0 otherwise) */
    uint64_t hash;
} mdg_row;
typedef struct {
    uint64_t key, hash;
    uint32_t first, count, flags;
} mdg_block;
typedef struct {
    uint64_t tick, hash, first, tlate;
    uint32_t count, near_rows, slice_rows, spaces;
} mdg_step; /* tlate: see MOTION_STEP */
typedef struct {
    uint64_t key, runtime;
} mdg_entry;
typedef struct {
    uint64_t key, hash;
    const mdg_row *row;
} mdg_ref;
static struct {
    int armed;
    mdg_row *rows; /* this step's rows */
    mdg_block blocks[MDG_SPACES_MAX];
    unsigned nrows, nblocks;
    mdg_entry entries[MDG_ENTRIES_MAX];
    unsigned nentries, entries_full;
    uint64_t entries_tick; /* the step the slice list was built at (0: never) */
    mdg_row *ring; /* MDG_RING_ROWS rows */
    mdg_step steps[MDG_RING_STEPS];
    uint64_t ring_written; /* rows written to the ring since the start */
    uint64_t calls, us, max_us, sum_us, last_tick, last_hash, capped, nokey, unread, unknown;
    unsigned last_near, last_slice, last_spaces, last_children, galaxy_missing;
    mdg_ref refs[MDG_STEP_ROWS];
    mdg_row shadow[MDG_SPACE_SHIPS];
    unsigned index;
    uint64_t index_rows, index_ties, index_mismatch;
    int overflow;
    uint64_t tally, overflows, docked_rows, dock_capped;
    unsigned last_docked;
    unsigned watch_slice; /* 0: off; k: slice index k-1 every step (MDG_FLAG_WATCH) */
    uint64_t watch_rows, watch_dropped;
} mdg;
static const char *mdg_stage = "not_started";

static uint64_t mdg_mix(uint64_t h, uint64_t v) {
    return lockstep_mix(h ^ v ^ 0x6d6f74696f6e3121ULL);
}
#include "x4/diagnostics/motion_controller.h"
static uint64_t mdg_row_hash(const mdg_row *r) {
    uint64_t h = mdg_mix(0, r->key);
    h = mdg_mix(h, r->space);
    h = mdg_mix(h, (uint64_t)r->type | (uint64_t)r->ctl << 32);
    h = mdg_mix(h, (uint64_t)(r->flags & ~(MDG_FLAG_NEAR | MDG_FLAG_SLICE)) | (uint64_t)r->count << 32);
    for (unsigned i = 0; i < 18; i += 2) {
        h = mdg_mix(h, (uint64_t)r->words[i] | (uint64_t)r->words[i + 1] << 32);
    }
    if (r->flags & MDG_FLAG_DOCKED) {
        h = mdg_mix(h, r->aux);
    }
    return h;
}
static int mdg_row_order(const void *x, const void *y) {
    const mdg_row *a = x, *b = y;
    if (a->key != b->key) {
        return a->key < b->key ? -1 : 1;
    }
    return a->hash < b->hash ? -1 : a->hash > b->hash;
}
/* X4MP_MOTION_INDEX=1 sorts references, 2 compares the resulting rows and hash to the original sort.
 * Only the UI frame writes the scratch arrays. A block never exceeds MDG_SPACE_SHIPS (a cap emits one
 * row). */

static int mdg_ref_order(const void *x, const void *y) {
    const mdg_ref *a = x, *b = y;
    if (a->key != b->key) {
        return a->key < b->key ? -1 : 1;
    }
    return a->hash < b->hash ? -1 : a->hash > b->hash;
}
static uint64_t mdg_block_hash(const mdg_block *b, const mdg_ref *refs) {
    uint64_t h = mdg_mix(0x5350414345ULL, b->key);
    h = mdg_mix(h, b->count);
    for (unsigned i = 0; i < b->count; i++) {
        h = mdg_mix(h, refs ? refs[i].hash : mdg.rows[b->first + i].hash);
    }
    return h;
}
/* Sort within a space. Keep block offsets stable when the blocks themselves are sorted later. */
static uint64_t mdg_order_block(const mdg_block *b) {
    mdg_row *rows = mdg.rows + b->first;
    const unsigned n = b->count;
    if (mdg.index && n > 1 && n <= MDG_SPACE_SHIPS) {
        mdg_ref *refs = mdg.refs + b->first;
        for (unsigned i = 0; i < n; i++) {
            refs[i] = (mdg_ref){rows[i].key, rows[i].hash, &rows[i]};
        }
        qsort(refs, n, sizeof(*refs), mdg_ref_order);
        /* A qsort tie can reorder different raw payloads differently at the two record widths.
         * Fall back for the entire block so the forensic ring stays byte-for-byte identical too. */
        for (unsigned i = 1; i < n; i++) {
            if (refs[i - 1].key == refs[i].key && refs[i - 1].hash == refs[i].hash) {
                ++mdg.index_ties;
                refs[0].row = NULL;
                qsort(rows, n, sizeof(*rows), mdg_row_order);
                return mdg_block_hash(b, NULL);
            }
        }
        mdg.index_rows += n;
        const uint64_t indexed = mdg_block_hash(b, refs);
        if (mdg.index == 1) {
            return indexed;
        }
        for (unsigned i = 0; i < n; i++) {
            mdg.shadow[i] = *refs[i].row;
        }
        qsort(rows, n, sizeof(*rows), mdg_row_order);
        const uint64_t old = mdg_block_hash(b, NULL);
        if (indexed != old || memcmp(mdg.shadow, rows, n * sizeof(*rows))) {
            ++mdg.index_mismatch;
        }
        return old;
    }
    qsort(rows, n, sizeof(*rows), mdg_row_order);
    return mdg_block_hash(b, NULL);
}
/* One gather into the ring in final block order. Singletons include missing-sector markers,
 * which have no index. Off and verify both publish the original sort's complete rows. */
static void mdg_ring_block(const mdg_block *b) {
    const unsigned n = b->count;
    if (!n) {
        return;
    }
    const mdg_ref *refs = mdg.index == 1 && n > 1 && n <= MDG_SPACE_SHIPS && mdg.refs[b->first].row
                                  ? mdg.refs + b->first
                                  : NULL;
    for (unsigned j = 0; j < n; j++) {
        mdg.ring[(mdg.ring_written + j) % MDG_RING_ROWS] = refs ? *refs[j].row : mdg.rows[b->first + j];
    }
    mdg.ring_written += n;
}

static int mdg_block_order(const void *x, const void *y) {
    const mdg_block *a = x, *b = y;
    if (a->key != b->key) {
        return a->key < b->key ? -1 : 1;
    }
    return a->hash < b->hash ? -1 : a->hash > b->hash;
}
/* One space's ships into this step's rows (a block). A step whose rows or spaces do not fit
 * (mdg.overflow) keeps walking and counting: its hash is then the overflow marker and the counts
 * (each space's ships, or its cap), which no order changes. */
typedef struct {
    uint64_t space;
    unsigned flags, children, ships, dock_children, dock_capped;
} mdg_space_walk;
/* One ship's row: space is the near space's key, or a docked ship's bay key (with its platform hash). */
static int mdg_ship_row(mdg_space_walk *w, unsigned char *ship, uint64_t runtime, uint32_t type,
                        uint64_t space, unsigned flags, uint64_t aux) {
    if (++w->ships > MDG_SPACE_SHIPS) {
        return 0;
    }
    if (mdg.overflow || mdg.nrows >= MDG_STEP_ROWS) {
        mdg.overflow = 1;
        return 1;
    }
    mdg_row *r = &mdg.rows[mdg.nrows++];
    memset(r, 0, sizeof(*r));
    r->key = mdg_key(runtime);
    r->space = space;
    r->type = type;
    r->flags = flags;
    r->aux = aux;
    if (!r->key) {
        r->flags |= MDG_FLAG_NOKEY;
        ++mdg.nokey;
    }
    mdg_motion(ship, r);
    if (r->flags & MDG_FLAG_UNREAD) {
        ++mdg.unread;
    }
    if (r->flags & MDG_FLAG_UNKNOWN) {
        ++mdg.unknown;
    }
    if (flags & MDG_FLAG_DOCKED) {
        ++mdg.docked_rows;
    }
    r->hash = mdg_row_hash(r);
    if (flags & MDG_FLAG_WATCH) {
        ++mdg.watch_rows;
        if (r->ctl == MDG_NAV_VTABLE) {
            mdg_watch_other(ship, r);
        }
    }
    return 1;
}
#include "x4/diagnostics/motion_spaces.h"
static int mdg_alloc(void) {
    if (!mdg.rows) {
        mdg.rows = VirtualAlloc(NULL, sizeof(*mdg.rows) * MDG_STEP_ROWS, MEM_COMMIT | MEM_RESERVE,
                                PAGE_READWRITE);
#ifdef SESSION_BUFFER
        SESSION_BUFFER(mdg.rows);
#endif
    }
    if (!mdg.ring) {
        mdg.ring = VirtualAlloc(NULL, sizeof(*mdg.ring) * MDG_RING_ROWS, MEM_COMMIT | MEM_RESERVE,
                                PAGE_READWRITE);
#ifdef SESSION_BUFFER
        SESSION_BUFFER(mdg.ring);
#endif
    }
    return mdg.rows && mdg.ring;
}

static unsigned char *mdg_near_spaces(void) {
    /* NEAR: the spaces holding a slot ship (each once) */
    unsigned char *held[PILOT_SLOTS], *galaxy = NULL;
    unsigned nheld = 0;
    for (unsigned i = 0; i < pilot_slot_count && i < PILOT_SLOTS; i++) {
        unsigned char *ship = mdg_live(mdg_find(pilot_slots[i].runtime), NULL, NULL);
        uint64_t runtime = 0;
        if (!ship) {
            continue;
        }
        if (!galaxy) {
            galaxy = mdg_galaxy(ship);
        }
        unsigned char *space = mdg_space_of(ship, &runtime);
        if (!space) {
            continue;
        }
        unsigned seen = 0;
        for (unsigned j = 0; j < nheld; j++) {
            seen |= held[j] == space;
        }
        if (seen) {
            continue;
        }
        held[nheld++] = space;
        mdg_space(space, runtime, MDG_FLAG_NEAR);
    }
    return galaxy;
}

static unsigned mdg_slice_spaces(uint64_t tick, unsigned char *galaxy) {
    unsigned unread = 0;
    /* SLICE: the list at each period start (and the first call), then this step's entries */
    mdg_stage = "slice";
    if (!mdg.entries_tick || !mdg.nentries || tick % MDG_PERIOD == 0) {
        mdg_list_build(galaxy, tick);
    }
    for (unsigned i = (unsigned)(tick % MDG_PERIOD); i < mdg.nentries; i += MDG_PERIOD) {
        uint64_t runtime = 0;
        uint32_t type = 0;
        unsigned char *entry = mdg_live(mdg_find(mdg.entries[i].runtime), &runtime, &type);
        if (!entry) { /* gone: a marker, the same on every client */
            mdg.tally += mdg_mix(mdg_mix(MDG_FLAG_SLICE, mdg.entries[i].key), 0xfffffffcu);
            if (!mdg.overflow && mdg.nrows < MDG_STEP_ROWS && mdg.nblocks < MDG_SPACES_MAX) {
                mdg_row *r = &mdg.rows[mdg.nrows];
                memset(r, 0, sizeof(*r));
                r->space = mdg.entries[i].key;
                r->flags = MDG_FLAG_SLICE | MDG_FLAG_CAPPED;
                r->count = 0xfffffffcu;
                r->hash = mdg_row_hash(r);
                mdg.blocks[mdg.nblocks++] =
                        (mdg_block){r->space, mdg_mix(0x474f4e45ULL, r->hash), mdg.nrows, 1, MDG_FLAG_SLICE};
                ++mdg.nrows;
            } else {
                mdg.overflow = 1;
            }
            continue;
        }
        if (type == MDG_HIGHWAY) {
            mdg_space(entry, runtime, MDG_FLAG_SLICE);
        } else {
            mdg_space(entry, runtime, MDG_FLAG_SLICE); /* ships right under the sector */
            if (mdg_children(entry, mdg_slice_space, NULL) < 0) {
                ++mdg.unread;
                ++unread;
            }
        }
    }
    return unread;
}

static uint64_t mdg_order_spaces(uint64_t tick, unsigned unread, unsigned *near_rows) {
    /* The step's hash: near blocks, then slice blocks, each group in (key, hash) order. */
    mdg_stage = "hash";
    unsigned nnear_blocks = 0;
    for (unsigned i = 0; i < mdg.nblocks; i++) {
        if (mdg.blocks[i].flags & MDG_FLAG_NEAR) {
            ++nnear_blocks;
        }
    }
    qsort(mdg.blocks, nnear_blocks, sizeof(*mdg.blocks), mdg_block_order);
    qsort(mdg.blocks + nnear_blocks, mdg.nblocks - nnear_blocks, sizeof(*mdg.blocks), mdg_block_order);
    uint64_t h = mdg_mix(0x4d4f54494f4e31ULL, tick % MDG_PERIOD);
    h = mdg_mix(h, mdg.nentries);
    h = mdg_mix(h, nnear_blocks);
    for (unsigned i = 0; i < mdg.nblocks; i++) {
        h = mdg_mix(h, mdg.blocks[i].hash);
    }
    h = mdg_mix(h, unread); /* a sector whose zones could not all be read */
    if (mdg.overflow) { /* too much for the rows: the counts alone (no rows in the ring) */
        ++mdg.overflows;
        mdg.nblocks = 0;
        mdg.nrows = *near_rows = 0;
        h = mdg_mix(mdg_mix(0x4f564552464c4f57ULL, tick % MDG_PERIOD), mdg.tally);
        h = mdg_mix(mdg_mix(h, mdg.nentries), unread);
    }
    return h;
}

/* The slice watch's rows (see MDG_FLAG_WATCH): after the step's hash and ring rows, appended to the step; every
 * counter, cap and list the hash or the status reads is as before. */
static void mdg_watch_step(mdg_step *s) {
    const unsigned nrows = mdg.nrows, nblocks = mdg.nblocks, children = mdg.last_children;
    const int overflow = mdg.overflow;
    const uint64_t tally = mdg.tally, capped = mdg.capped, nokey = mdg.nokey, unread = mdg.unread,
                   unknown = mdg.unknown, docked = mdg.docked_rows, dock_capped = mdg.dock_capped,
                   index_rows = mdg.index_rows, index_ties = mdg.index_ties,
                   index_mismatch = mdg.index_mismatch;
    mdg.overflow = 0;
    for (unsigned i = mdg.watch_slice - 1u; i < mdg.nentries; i += MDG_PERIOD) {
        uint64_t runtime = 0;
        uint32_t type = 0;
        unsigned char *entry = mdg_live(mdg_find(mdg.entries[i].runtime), &runtime, &type);
        if (!entry) {
            continue;
        }
        mdg_space(entry, runtime, MDG_FLAG_SLICE | MDG_FLAG_WATCH);
        if (type != MDG_HIGHWAY) {
            (void)mdg_children(entry, mdg_watch_space, NULL);
        }
    }
    if (mdg.overflow) {
        ++mdg.watch_dropped;
    }
    for (unsigned i = nblocks; i < mdg.nblocks; i++) {
        mdg_ring_block(&mdg.blocks[i]);
    }
    s->count = (uint32_t)(mdg.ring_written - s->first);
    mdg.nrows = nrows;
    mdg.nblocks = nblocks;
    mdg.last_children = children;
    mdg.overflow = overflow;
    mdg.tally = tally;
    mdg.capped = capped;
    mdg.nokey = nokey;
    mdg.unread = unread;
    mdg.unknown = unknown;
    mdg.docked_rows = docked;
    mdg.dock_capped = dock_capped;
    mdg.index_rows = index_rows;
    mdg.index_ties = index_ties;
    mdg.index_mismatch = index_mismatch;
}

/* The step's part: "MOTION_1:<hash>:<near rows>:<slice rows>". 0 on a failure (the stage says where). */
static int mdg_frame(uint64_t tick, char *out, size_t capacity) {
    LARGE_INTEGER start;
    QueryPerformanceCounter(&start);
    mdg_stage = "alloc";
    if (!tick || !mdg_alloc()) {
        return 0;
    }
    mdg.nrows = mdg.nblocks = 0;
    mdg.last_children = 0;
    mdg.overflow = 0;
    mdg.tally = 0;
    const uint64_t docked_before = mdg.docked_rows;
    unsigned char *galaxy = mdg_near_spaces();
    unsigned near_rows = mdg.nrows;
    const unsigned unread = mdg_slice_spaces(tick, galaxy);
    const uint64_t h = mdg_order_spaces(tick, unread, &near_rows);
    /* the ring, in block order */
    mdg_step *s = &mdg.steps[tick % MDG_RING_STEPS];
    s->tick = tick;
    s->hash = h;
    s->first = mdg.ring_written;
    s->count = 0;
    s->near_rows = near_rows;
    s->slice_rows = mdg.nrows - near_rows;
    s->spaces = mdg.nblocks;
    s->tlate = (uint64_t)tp_late
            /* the traffic pass's own late queues so far (determinism/attention/traffic_rows.h; 0
             * without it) */
            [1];
    for (unsigned i = 0; i < mdg.nblocks; i++) {
        mdg_ring_block(&mdg.blocks[i]);
    }
    s->count = (uint32_t)(mdg.ring_written - s->first);
    if (mdg.watch_slice && mdg.watch_slice <= MDG_PERIOD) {
        mdg_stage = "watch";
        mdg_watch_step(s);
    }
    mdg.last_docked = (unsigned)(mdg.docked_rows - docked_before);
    mdg.last_tick = tick;
    mdg.last_hash = h;
    mdg.last_near = near_rows;
    mdg.last_slice = mdg.nrows - near_rows;
    mdg.last_spaces = mdg.nblocks;
    LARGE_INTEGER stop, frequency;
    QueryPerformanceCounter(&stop);
    QueryPerformanceFrequency(&frequency);
    mdg.us = frequency.QuadPart ? (uint64_t)((stop.QuadPart - start.QuadPart) * 1000000 / frequency.QuadPart)
                                : 0;
    if (mdg.us > mdg.max_us) {
        mdg.max_us = mdg.us;
    }
    mdg.sum_us += mdg.us;
    ++mdg.calls;
    mdg_stage = "ok";
    const int n = snprintf(out, capacity, "MOTION_1:%016llx:%u:%u", (unsigned long long)h, near_rows,
                           mdg.nrows - near_rows);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
#include "x4/diagnostics/motion_pins.h"
static int mdg_status(char *out, size_t capacity) {
    const int n = snprintf(
            out, capacity,
            "armed=%d stage=%s steps=%llu tick=%llu hash=%016llx near=%u slice=%u spaces=%u "
            "children=%u entries=%u "
            "period=%u us=%llu max_us=%llu avg_us=%llu capped=%llu nokey=%llu unread=%llu "
            "unknown=%llu overflows=%llu galaxy_missing=%u "
            "docked=%u dock_capped=%llu",
            mdg.armed, mdg_stage, (unsigned long long)mdg.calls, (unsigned long long)mdg.last_tick,
            (unsigned long long)mdg.last_hash, mdg.last_near, mdg.last_slice, mdg.last_spaces,
            mdg.last_children, mdg.nentries, MDG_PERIOD, (unsigned long long)mdg.us,
            (unsigned long long)mdg.max_us, (unsigned long long)(mdg.calls ? mdg.sum_us / mdg.calls : 0),
            (unsigned long long)mdg.capped, (unsigned long long)mdg.nokey, (unsigned long long)mdg.unread,
            (unsigned long long)mdg.unknown, (unsigned long long)mdg.overflows, mdg.galaxy_missing,
            mdg.last_docked, (unsigned long long)mdg.dock_capped);
    if (!mdg.index || n < 0 || (size_t)n >= capacity) {
        return n;
    }
    const uint64_t saved = mdg.index == 1 ? mdg.index_rows * (sizeof(mdg_row) - sizeof(mdg_ref)) : 0;
    const int extra =
            snprintf(out + n, capacity - (size_t)n,
                     " index=%u index_rows=%llu sort_bytes_saved=%llu index_ties=%llu index_mismatch=%llu",
                     mdg.index, (unsigned long long)mdg.index_rows, (unsigned long long)saved,
                     (unsigned long long)mdg.index_ties, (unsigned long long)mdg.index_mismatch);
    return extra < 0 ? extra : n + extra;
}

static size_t mdg_raw_rows(const mdg_step *s, uint64_t t, char *out, size_t capacity, size_t at, int *full) {
    int n;
    for (uint32_t j = 0; j < s->count; j++) {
        const mdg_row *r = &mdg.ring[(s->first + j) % MDG_RING_ROWS];
        n = snprintf(out + at, capacity - at,
                     "MOTION_SHIP tick=%llu key=%016llx space=%016llx type=%x ctl=%x flags=%x count=%u "
                     "hash=%016llx w=",
                     (unsigned long long)t, (unsigned long long)r->key, (unsigned long long)r->space, r->type,
                     r->ctl, r->flags, r->count, (unsigned long long)r->hash);
        if (n < 0 || (size_t)n + 18u * 8u + 24u >= capacity - at) {
            out[at] = 0;
            *full = 1;
            return at;
        }
        at += (size_t)n;
        at += (size_t)hex_words(out + at, capacity - at, r->words, 18);
        if (r->flags & (MDG_FLAG_DOCKED | MDG_FLAG_OTHER)) {
            /* a docked row: its bay's platform hash; a watch's OTHER row: the reference */
            n = snprintf(out + at, capacity - at, " aux=%016llx", (unsigned long long)r->aux);
            if (n < 0 || (size_t)n + 2u >= capacity - at) {
                out[at] = 0;
                *full = 1;
                return at;
            }
            at += (size_t)n;
        }
        out[at++] = '\n';
        out[at] = 0;
    }
    return at;
}

#define MDG_HASHES_PER_LINE 120u
static size_t mdg_hash_rows(const mdg_step *s, uint64_t t, int all, char *out, size_t capacity, size_t at,
                            int *full) {
    int n = snprintf(
            out + at, capacity - at,
            "MOTION_STEP tick=%llu hash=%016llx near=%u slice=%u spaces=%u rows=%u scope=%s tlate=%llu\n",
            (unsigned long long)t, (unsigned long long)s->hash, s->near_rows, s->slice_rows, s->spaces,
            s->count, all ? "all" : "near", (unsigned long long)s->tlate);
    if (n < 0 || (size_t)n >= capacity - at) {
        out[at] = 0;
        *full = 1;
        return at;
    }
    at += (size_t)n;
    size_t line = 0;
    unsigned in_line = 0;
    for (uint32_t j = 0; j < s->count; j++) {
        const mdg_row *r = &mdg.ring[(s->first + j) % MDG_RING_ROWS];
        if (!all && !(r->flags & MDG_FLAG_NEAR)) {
            continue;
        }
        if (!in_line) {
            line = at;
            n = snprintf(out + at, capacity - at, "MOTION_HASHES tick=%llu i=%u", (unsigned long long)t, j);
            if (n < 0 || (size_t)n >= capacity - at) {
                out[line] = 0;
                *full = 1;
                return line;
            }
            at += (size_t)n;
        }
        n = snprintf(out + at, capacity - at, " %llx:%llx:%016llx:%x", (unsigned long long)r->key,
                     (unsigned long long)r->space, (unsigned long long)r->hash, r->flags);
        if (n < 0 || (size_t)n + 2u >= capacity - at) {
            out[line] = 0;
            *full = 1;
            return line;
        }
        at += (size_t)n;
        if (++in_line == MDG_HASHES_PER_LINE) {
            out[at++] = '\n';
            out[at] = 0;
            in_line = 0;
        }
    }
    if (in_line) {
        out[at++] = '\n';
        out[at] = 0;
    }
    return at;
}

/* Emit hashes for the near rows or every row, followed by raw rows inside the requested
 * window. If an output line does not fit, return only the preceding complete lines. */
static size_t mdg_rows_text(uint64_t from, uint64_t to, uint64_t all_from, uint64_t all_to, uint64_t raw_from,
                            uint64_t raw_to, char *out, size_t capacity) {
    size_t at = 0;
    int full = 0;
    if (!mdg.ring || !capacity) {
        return 0;
    }
    out[0] = 0;
    for (uint64_t t = from; t <= to && t >= from; t++) {
        const mdg_step *s = &mdg.steps[t % MDG_RING_STEPS];
        if (s->tick != t || s->first + MDG_RING_ROWS < mdg.ring_written) {
            continue; /* not held, or its rows overwritten */
        }
        const int all = t >= all_from && t <= all_to;
        at = mdg_hash_rows(s, t, all, out, capacity, at, &full);
        if (full) {
            return at;
        }
        if (t < raw_from || t > raw_to) {
            continue;
        }
        at = mdg_raw_rows(s, t, out, capacity, at, &full);
        if (full) {
            return at;
        }
    }
    return at;
}
