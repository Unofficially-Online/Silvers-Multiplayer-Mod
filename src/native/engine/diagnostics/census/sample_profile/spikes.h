/* Sample profile, part: spikes. The samples of every step window of at least sprof_spike_us become one
 * SAMPLE_SPIKE row: the tick, the window's length, per mark its samples, and the three most frequent
 * innermost X4 functions or call sites with the stack of the first sample of each. The window's samples wait
 * in buffers of the sampler thread; the rows go through a ring that the UI thread drains. With another thread
 * to sample, a window is one pass of that thread. */

/* ---- Windows and rows ---- */

#define SPROF_SPIKE_SAMPLES 8192u   /* samples kept of one window */
#define SPROF_SPIKE_RING 128u       /* rows waiting for the UI thread */
/* A top key's stack, innermost first: stack0 shows SPROF_SPIKE_FRAMES frames, stack1 and stack2 fewer. */
#define SPROF_SPIKE_FRAMES 24u
#define SPROF_SPIKE_FRAMES_MORE 12u
#define SPROF_STK_X4 0xfffeu   /* a frame code's module: X4, as a 9.00 RVA */
#define SPROF_STK_NONE 0xffffu /* a frame code's module: code in no module */
/* One spike row. */
typedef struct {
    uint64_t tick, us;
    uint32_t samples, lost;
    uint32_t marks[64];
    uint32_t top[3], top_n[3];
    uint64_t stack[3][SPROF_SPIKE_FRAMES];
    uint8_t depth[3];
} sprof_spike;
static uint64_t sprof_spike_us; /* 0: off */
/* The open window: the sampler thread's. */
static uint64_t sprof_win_start, sprof_win_tick, sprof_win_last;
static uint32_t sprof_win_n, sprof_win_lost;
static uint64_t sprof_win_seen[SPROF_SPIKE_SAMPLES];
static uint32_t sprof_win_inner[SPROF_SPIKE_SAMPLES];
static uint64_t sprof_win_stack[SPROF_SPIKE_SAMPLES][SPROF_SPIKE_FRAMES];
static uint8_t sprof_win_depth[SPROF_SPIKE_SAMPLES];
static uint32_t sprof_win_order[SPROF_SPIKE_SAMPLES];
/* The sample being noted, set by sprof_sample before sprof_spike_note: frame codes (module index << 32) |
 * RVA. */
static uint64_t sprof_note_stack[SPROF_SPIKE_FRAMES];
static unsigned sprof_note_depth;
/* A sample's frames as frame codes, at most SPROF_SPIKE_FRAMES. */
static unsigned sprof_stack_encode(const uintptr_t *pcs, unsigned n, uint64_t *out) {
    unsigned d = 0;
    for (unsigned i = 0; i < n && d < SPROF_SPIKE_FRAMES; i++) {
        const unsigned m = sprof_module_of(pcs[i]);
        if (m == UINT_MAX) {
            out[d++] = (uint64_t)SPROF_STK_NONE << 32;
        } else if (m == sprof_x4) {
            out[d++] =
                    ((uint64_t)SPROF_STK_X4 << 32) | sprof_rva900((uint32_t)(pcs[i] - sprof_modules[m].base));
        } else {
            out[d++] = ((uint64_t)m << 32) | (uint32_t)(pcs[i] - sprof_modules[m].base);
        }
    }
    return d;
}
/* The ring: head written by the sampler thread, tail by the UI thread, both interlocked. */
static sprof_spike sprof_spikes[SPROF_SPIKE_RING];
static volatile LONG64 sprof_spike_head, sprof_spike_tail, sprof_spike_dropped, sprof_spike_windows;
static const uint32_t *sprof_order_keys; /* sprof_index_order's keys (the sampler thread's only) */
static int sprof_index_order(const void *a, const void *b) { /* sample indexes by key, then index */
    const uint32_t i = *(const uint32_t *)a, j = *(const uint32_t *)b, x = sprof_order_keys[i],
                   y = sprof_order_keys[j];
    return x != y ? (x < y ? -1 : 1) : (i < j ? -1 : i > j);
}
/* Ends the open window: a row when it lasted at least sprof_spike_us. */
static void sprof_spike_close(void) {
    if (!sprof_win_start) {
        return;
    }
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    const uint64_t us = f.QuadPart ? (sprof_win_last - sprof_win_start) * 1000000 / (uint64_t)f.QuadPart +
                                             sprof_period_ms * 1000u
                                   : 0;
    ++sprof_spike_windows;
    if (us >= sprof_spike_us && sprof_win_n) {
        const LONG64 head = sprof_spike_head;
        if (head - InterlockedCompareExchange64(&sprof_spike_tail, 0, 0) >= (LONG64)SPROF_SPIKE_RING) {
            ++sprof_spike_dropped;
        } else {
            sprof_spike *s = &sprof_spikes[head % SPROF_SPIKE_RING];
            memset(s, 0, sizeof(*s));
            s->tick = sprof_win_tick;
            s->us = us;
            s->samples = sprof_win_n;
            s->lost = sprof_win_lost;
            for (uint32_t i = 0; i < sprof_win_n; i++) {
                for (unsigned k = 0; k < SPROF_MARKS && k < 64; k++) {
                    if ((sprof_win_seen[i] >> k) & 1u) {
                        ++s->marks[k];
                    }
                }
            }
            for (uint32_t i = 0; i < sprof_win_n; i++) {
                sprof_win_order[i] = i;
            }
            sprof_order_keys = sprof_win_inner;
            qsort(sprof_win_order, sprof_win_n, sizeof(uint32_t), sprof_index_order);
            for (uint32_t i = 0; i < sprof_win_n;) {
                uint32_t j = i;
                const uint32_t key = sprof_win_inner[sprof_win_order[i]];
                while (j < sprof_win_n && sprof_win_inner[sprof_win_order[j]] == key) {
                    ++j;
                }
                const uint32_t c = j - i,
                               first = sprof_win_order[i]; /* the stable order: the key's first sample */
                if (key) {
                    for (unsigned t = 0; t < 3; t++) {
                        if (c > s->top_n[t]) {
                            for (unsigned u = 2; u > t; u--) {
                                s->top[u] = s->top[u - 1];
                                s->top_n[u] = s->top_n[u - 1];
                                s->depth[u] = s->depth[u - 1];
                                memcpy(s->stack[u], s->stack[u - 1], sizeof(s->stack[u]));
                            }
                            s->top[t] = key;
                            s->top_n[t] = c;
                            s->depth[t] = sprof_win_depth[first];
                            memcpy(s->stack[t], sprof_win_stack[first], sizeof(s->stack[t]));
                            break;
                        }
                    }
                }
                i = j;
            }
            InterlockedExchange64(&sprof_spike_head, head + 1);
        }
    }
    sprof_win_start = 0;
    sprof_win_n = 0;
    sprof_win_lost = 0;
}
/* One sample into the open window; a sample of another window closes it first. */
static void sprof_spike_note(int step, uint64_t started, uint64_t now, uint64_t seen, uint32_t inner) {
    if (!sprof_spike_us) {
        return;
    }
    if (sprof_win_start && (!step || started != sprof_win_start)) {
        sprof_spike_close();
    }
    if (!step || !started) {
        return;
    }
    if (!sprof_win_start) {
        sprof_win_start = started;
        sprof_win_tick = stats.issued;
    }
    if (sprof_win_n < SPROF_SPIKE_SAMPLES) {
        sprof_win_seen[sprof_win_n] = seen;
        sprof_win_inner[sprof_win_n] = inner;
        const unsigned d = sprof_note_depth < SPROF_SPIKE_FRAMES ? sprof_note_depth : SPROF_SPIKE_FRAMES;
        sprof_win_depth[sprof_win_n] = (uint8_t)d;
        memcpy(sprof_win_stack[sprof_win_n], sprof_note_stack, d * sizeof(uint64_t));
        ++sprof_win_n;
    } else {
        ++sprof_win_lost;
    }
    sprof_win_last = now;
}
/* A module's file name without folder and extension, at most 15 characters; "m" when unknown. UI thread. */
static const char *sprof_module_name(unsigned index) {
    static char names[SPROF_MODULES][16];
    static uint8_t named[SPROF_MODULES];
    if (index >= sprof_module_count || index >= SPROF_MODULES) {
        return "m";
    }
    if (!named[index]) {
        char path[MAX_PATH];
        DWORD got = GetModuleFileNameA((HMODULE)sprof_modules[index].base, path, MAX_PATH);
        const char *base = path;
        if (!got || got >= MAX_PATH) {
            path[0] = 0;
            got = 0;
        }
        for (DWORD i = 0; i < got; i++) {
            if (path[i] == '\\' || path[i] == '/') {
                base = path + i + 1;
            }
        }
        unsigned k = 0;
        for (; base[k] && base[k] != '.' && k < 15; k++) {
            names[index][k] = base[k];
        }
        names[index][k] = 0;
        if (!k) {
            names[index][0] = 'm';
            names[index][1] = 0;
        }
        named[index] = 1;
    }
    return names[index];
}

/* ---- The UI thread's drain ---- */

/* The next spike row (UI thread), 0 when none waits. */
static int sprof_spike_row(char *out, size_t capacity) {
    const LONG64 tail = sprof_spike_tail;
    if (tail >= InterlockedCompareExchange64(&sprof_spike_head, 0, 0)) {
        return 0;
    }
    const sprof_spike *s = &sprof_spikes[tail % SPROF_SPIKE_RING];
    status_row row = status_begin(out, capacity);
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "dur_us", s->us);
    status_uint(&row, "samples", s->samples);
    status_uint(&row, "lost", s->lost);
    status_key(&row, "marks");
    for (unsigned k = 0; k < SPROF_MARKS && k < 64 && status_fits(&row); k++) {
        if (s->marks[k]) {
            status_append_text(&row, sprof_marks[k].label);
            status_append_text(&row, ":");
            status_append_uint(&row, s->marks[k]);
            status_append_text(&row, ",");
        }
    }
    status_key(&row, "top");
    for (unsigned t = 0; t < 3 && status_fits(&row); t++) {
        if (s->top_n[t]) {
            status_append_hex(&row, s->top[t] & ~SPROF_SITE);
            status_append_text(&row, (s->top[t] & SPROF_SITE) ? "s" : "");
            status_append_text(&row, ":");
            status_append_uint(&row, s->top_n[t]);
            status_append_text(&row, ",");
        }
    }
    for (unsigned t = 0; t < 3 && status_fits(&row); t++) {
        if (s->top_n[t] && s->depth[t]) {
            status_key_indexed(&row, "stack", t);
            const unsigned d =
                    t ? (s->depth[t] < SPROF_SPIKE_FRAMES_MORE ? s->depth[t] : SPROF_SPIKE_FRAMES_MORE)
                      : s->depth[t];
            for (unsigned i = 0; i < d && status_fits(&row); i++) {
                const unsigned m = (unsigned)(s->stack[t][i] >> 32);
                const uint32_t rva = (uint32_t)s->stack[t][i];
                if (m == SPROF_STK_X4) {
                    status_append_hex(&row, rva);
                    status_append_text(&row, ",");
                } else if (m == SPROF_STK_NONE) {
                    status_append_text(&row, "?,");
                } else if (m == sprof_self) {
                    status_append_text(&row, "g:");
                    status_append_hex(&row, rva);
                    status_append_text(&row, ",");
                } else {
                    status_append_text(&row, sprof_module_name(m));
                    status_append_text(&row, ":");
                    status_append_hex(&row, rva);
                    status_append_text(&row, ",");
                }
            }
        }
    }
    InterlockedExchange64(&sprof_spike_tail, tail + 1);
    return status_end(&row);
}
