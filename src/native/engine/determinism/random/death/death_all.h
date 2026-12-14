/* Death all: the keyed seed of every ship's wreck drift, and two diagnostic row rings.
 * X4's kill listener draws a wreck's drift from the delivering thread's RNG word, which the UI frame moves
 * differently per PC. death.h runs the listener on a word seeded from the tick, the ship's portable key and
 * the kill reason, then puts the word back. Rows: DEATH_ALL_ROW (keyed deaths), WRECK_CLOCK (wreck poses).
 * On in every session: native_gate_death_rng = 'all'. Rows: native_gate_death_all_rows and
 * native_gate_wreck_clock_rows (diagnostic, off by default). History: docs/native/history/death.md */

/* Entry points (this file is part of the death module: determinism/random/death.h includes it).
 *   death_all_seed(tick, key, reason)   death.h's listener, each keyed kill
 *   death_all_note(...)                 death.h's listener, each keyed kill in an admitted step
 *   death_all_row(index, out, cap)      Lua gate.death_all_row(): the DEATH_ALL_ROW rows
 *   wreck_clock_note(...)               death.h's wreck_clock_pose, each wreck pose read in the window
 *   wreck_clock_row(index, out, cap)    Lua gate.wreck_clock_row(): the WRECK_CLOCK rows
 * The Lua methods are in determinism/random/lua/death_all_lua.h. */

/* ---- The seed ---- */

#define DEATH_ALL_DOMAIN 0x44454154485f414cULL /* "DEATH_AL" */
static uint64_t death_all_seed(uint64_t tick, uint64_t key, unsigned reason) {
    return lockstep_mix(lockstep_mix(lockstep_mix(DEATH_ALL_DOMAIN ^ tick) ^ key) ^ (uint64_t)reason);
}

/* ---- Keyed-death rows (diagnostic) ---- */

/* Each keyed death: tick, key, reason, the listener's time argument and the thread's game time as it
 * enters. The same text on both gates. Written by the UI thread only (the keyed path's guard). */
#define DEATH_ALL_ROWS 256u
typedef struct {
    uint64_t tick, key, time, clock;
    unsigned reason;
} death_all_row_t;
static death_all_row_t death_all_ring[DEATH_ALL_ROWS];
static uint64_t death_all_row_count;

static void death_all_note(uint64_t tick, uint64_t key, unsigned reason, double time, uint64_t clock) {
    death_all_row_t *r = &death_all_ring[death_all_row_count % DEATH_ALL_ROWS];
    r->tick = tick;
    r->key = key;
    r->reason = reason;
    memcpy(&r->time, &time, 8);
    r->clock = clock;
    ++death_all_row_count;
}

__attribute__((unused)) static int death_all_row(uint64_t index, char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    if (index >= death_all_row_count) {
        return 0;
    }
    if (death_all_row_count > DEATH_ALL_ROWS && index < death_all_row_count - DEATH_ALL_ROWS) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const death_all_row_t *r = &death_all_ring[index % DEATH_ALL_ROWS];
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_hex64(&row, "key", r->key);
    status_uint(&row, "reason", r->reason);
    status_hex64(&row, "time", r->time);
    status_hex64(&row, "clock", r->clock);
    return status_end(&row);
}

/* ---- Wreck clock rows (diagnostic) ---- */

/* Every call of a wreck's pose function in the ticks {first, last}: the time asked for, the calling
 * thread's game time (current and previous), the thread, and the first four X4 return addresses.
 * The same text on both gates. Any thread writes rows. */
#define WRECK_CLOCK_ROWS 4096u
typedef struct {
    uint64_t tick, self, time, cur, prev;
    uint32_t chain[4];
    unsigned char thread;
} wreck_clock_row_t;
static wreck_clock_row_t wreck_clock_ring[WRECK_CLOCK_ROWS];
static volatile LONG64 wreck_clock_count;
static uint64_t wreck_clock_first, wreck_clock_last;

static void wreck_clock_note(const void *self, double time, uint64_t cur, uint64_t prev, unsigned thread,
                             const uint32_t chain[4]) {
    if (!wreck_clock_last || stats.issued < wreck_clock_first || stats.issued > wreck_clock_last) {
        return;
    }
    const LONG64 index = InterlockedIncrement64(&wreck_clock_count) - 1;
    wreck_clock_row_t *r = &wreck_clock_ring[(uint64_t)index % WRECK_CLOCK_ROWS];
    r->tick = stats.issued;
    r->self = (uint64_t)(uintptr_t)self;
    memcpy(&r->time, &time, 8);
    r->cur = cur;
    r->prev = prev;
    r->thread = (unsigned char)thread;
    memcpy(r->chain, chain, sizeof(r->chain));
}

__attribute__((unused)) static int wreck_clock_row(uint64_t index, char *out, size_t capacity) {
    const LONG64 count = InterlockedCompareExchange64(&wreck_clock_count, 0, 0);
    status_row row = status_begin(out, capacity);
    if ((LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)WRECK_CLOCK_ROWS && index < (uint64_t)(count - (LONG64)WRECK_CLOCK_ROWS)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const wreck_clock_row_t *r = &wreck_clock_ring[index % WRECK_CLOCK_ROWS];
    static const char *const threads[3] = {"ui", "main", "other"};
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_hex_u64(&row, "self", r->self & 0xffffffu);
    status_hex64(&row, "time", r->time);
    status_hex64(&row, "cur", r->cur);
    status_hex64(&row, "prev", r->prev);
    status_text(&row, "thread", threads[r->thread < 3 ? r->thread : 2]);
    status_key(&row, "chain");
    status_append_hex(&row, r->chain[0]);
    status_append_text(&row, ",");
    status_append_hex(&row, r->chain[1]);
    status_append_text(&row, ",");
    status_append_hex(&row, r->chain[2]);
    status_append_text(&row, ",");
    status_append_hex(&row, r->chain[3]);
    return status_end(&row);
}
