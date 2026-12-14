/* Coverage: which functions of a given list run during the first ticks of a session.
 * Each listed entry gets a one-shot breakpoint; the first run notes its tick and puts the byte back.
 * Use it to learn which of a list of functions (an inventory of floating-point code) the simulation runs.
 * Turn on: native_gate_coverage = N ticks, at most 6000, with coverage.txt beside the gate (diagnostic, off).
 * Limits: run with few other modules. Entries another hook owns are skipped. Pins see the saved byte.
 * History: docs/native/history/coverage.md */

/* How it works.
 * At the window's first tick each listed function's first byte is saved and replaced by int3. The first run
 * of a marked function traps on whatever thread runs it. The handler puts the byte back, notes the tick and
 * resumes at the entry, so each function traps once. After tick N, and at the stop, every byte not yet put
 * back is restored. Shared by both gates: core/gate.c (Windows) and linux/gate_coverage.h give the platform
 * functions. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in diagnostics/census/lua/coverage_lua.h.
 *   cov_load_text(text, size)        the list file at arming (Windows cov_load; Linux linux/gate_coverage.h)
 *   cov_arm(ticks)                   gate.coverage(ticks, from): before the first step, UI thread
 *   cov_frame(tick)                  gate.coverage_frame(tick), each admitted frame: marks at the first tick,
 *                                    unmarks after N
 *   cov_trap(address)                the platform's trap handler: one of ours, restore and resume
 *   cov_overlaps / cov_unpatch_copy  the integrity reads (hash_ok, read_local): see the saved byte
 *   cov_unmark()                     at the stop, before any other restore
 *   cov_status, cov_row              gate.coverage_status(), gate.coverage_row(i) (COVERAGE_ROW) */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_coverage        diagnostic, off: the last tick of the window, 1..6000
 *   native_gate_coverage_from   diagnostic, off: mark at this tick instead of tick 1 (Windows)
 *   Stop reason: none.
 *   Status: cov_status, one row; cov_row, the functions that ran in list order with their first tick. */

/* ---- Sites ---- */

#define COV_MAX 8192u
#ifndef COV_BASE
#define COV_BASE 0u /* listed addresses are image RVAs; Linux lists virtual addresses (COV_BASE 0x400000) */
#endif
#define COV_TABLE 16384u
/* Platform, optional: 1 when another hook owns the entry in a form the first-byte test does not see. */
#ifndef COV_ENTRY_FOREIGN
#define COV_ENTRY_FOREIGN(address) 0
#endif
typedef struct {
    uintptr_t address;
    volatile LONG64 tick;
    unsigned char saved;
    volatile LONG state;
} cov_site_t; /* state 0 off, 1 marked, 2 ran, 3 restored */

/* ---- State ---- */

/* The list, filled before arming. A site's state and tick change on the UI thread at marking and unmarking
 * and on the trapping thread, by interlocked operations. */
static cov_site_t cov_sites[COV_MAX];
static unsigned cov_table[COV_TABLE]; /* site index + 1, open addressing on the address */
/* Counts and the window: UI thread. */
static unsigned cov_count, cov_ticks, cov_marked, cov_skipped, cov_invalid, cov_armed, cov_open, cov_done;
static volatile LONG64 cov_hits, cov_foreign, cov_failures; /* any thread, interlocked */
static const char *cov_stage = "idle";

/* ---- Platform functions ---- */

/* The page holding an address made writable and executable for the window (once per page); all such pages
 * back to read and execute; inside the executable's code. The pages stay writable while marks are out, so a
 * handler on any thread puts a byte back with a plain store. */
static int cov_page_open(uintptr_t address);
static int cov_pages_close(void);
static int cov_in_text(uintptr_t address);
static void cov_flush(uintptr_t address);
static int cov_code_write(uintptr_t address, unsigned char value) {
    *(volatile unsigned char *)address = value;
    cov_flush(address);
    return 1;
}

/* ---- Lookup ---- */

static unsigned cov_slot(uintptr_t address) {
    return (unsigned)((address * 0x9e3779b97f4a7c15ull) >> 50) & (COV_TABLE - 1u);
}
static cov_site_t *cov_find(uintptr_t address) {
    for (unsigned n = 0, h = cov_slot(address); n < COV_TABLE; n++, h = (h + 1) & (COV_TABLE - 1u)) {
        const unsigned i = cov_table[h];
        if (!i) {
            return NULL;
        }
        if (cov_sites[i - 1].address == address) {
            return &cov_sites[i - 1];
        }
    }
    return NULL;
}
/* One listed address (relative to the image); before arming. Duplicates are dropped. */
static int cov_add(uint64_t relative) {
    if (cov_armed || cov_count >= COV_MAX) {
        return 0;
    }
    if (relative < COV_BASE) {
        ++cov_invalid;
        return 1;
    }
    const uintptr_t address = (uintptr_t)X4P((uintptr_t)(relative - COV_BASE));
    if (!cov_in_text(address)) {
        ++cov_invalid;
        return 1;
    }
    if (cov_find(address)) {
        return 1;
    }
    for (unsigned h = cov_slot(address);; h = (h + 1) & (COV_TABLE - 1u)) {
        if (!cov_table[h]) {
            cov_table[h] = cov_count + 1;
            break;
        }
    }
    cov_sites[cov_count].address = address;
    cov_sites[cov_count].state = 0;
    cov_sites[cov_count].tick = 0;
    cov_count++;
    return 1;
}

/* ---- The trap ---- */

/* The handler's half: 1 when the trap was ours and the entry is restored; the caller resumes there. */
static int cov_trap(uintptr_t address) {
    cov_site_t *s = cov_find(address);
    if (!s) {
        InterlockedIncrement64(&cov_foreign);
        return 0;
    }
    const LONG state = InterlockedCompareExchange(&s->state, 0, 0);
    if (state == 1 && InterlockedCompareExchange(&s->state, 2, 1) == 1) {
        InterlockedExchange64(&s->tick, (LONG64)stats.issued);
        InterlockedIncrement64(&cov_hits);
        cov_code_write(address, s->saved);
        return 1;
    }
    /* Another thread is putting it back, or did: the byte is (or is about to be) the original. */
    for (unsigned spin = 0; spin < 1000000 && *(volatile unsigned char *)address == 0xcc; spin++) {
    }
    return *(volatile unsigned char *)address != 0xcc;
}
static int cov_install_handler(void); /* platform */

/* ---- The integrity checks' view of marked code ---- */

/* A code read over an entry whose mark is out sees the saved byte, so pins over it keep passing. On Windows
 * core/gate.c's fp_patch_overlaps and fp_patch_view call these. Sorted by address in cov_mark, before any
 * mark goes out; read on any thread. */
static unsigned cov_sorted[COV_MAX], cov_sorted_count;
static int cov_sorted_cmp(const void *a, const void *b) {
    const uintptr_t x = cov_sites[*(const unsigned *)a].address, y = cov_sites[*(const unsigned *)b].address;
    return x < y ? -1 : x > y;
}
static void cov_sort(void) {
    for (unsigned i = 0; i < cov_count; i++) {
        cov_sorted[i] = i;
    }
    qsort(cov_sorted, cov_count, sizeof(*cov_sorted), cov_sorted_cmp);
    cov_sorted_count = cov_count;
}
static inline unsigned cov_lower(uintptr_t address) {
    unsigned lo = 0, hi = cov_sorted_count;
    while (lo < hi) {
        const unsigned mid = (lo + hi) / 2;
        if (cov_sites[cov_sorted[mid]].address < address) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo;
}
/* 1 when a mark is out inside source..source+bytes. */
static inline int cov_overlaps(const void *source, size_t bytes) {
    if (!cov_open || cov_done || !cov_sorted_count || !source) {
        return 0;
    }
    const uintptr_t lo = (uintptr_t)source, hi = lo + bytes;
    for (unsigned k = cov_lower(lo); k < cov_sorted_count; k++) {
        cov_site_t *s = &cov_sites[cov_sorted[k]];
        if (s->address >= hi) {
            break;
        }
        if (InterlockedCompareExchange(&s->state, 1, 1) == 1) {
            return 1;
        }
    }
    return 0;
}
/* Puts the saved bytes of the marks still out into a copy of source..source+bytes. */
static inline void cov_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!cov_open || cov_done || !cov_sorted_count || !source) {
        return;
    }
    const uintptr_t lo = (uintptr_t)source, hi = lo + bytes;
    for (unsigned k = cov_lower(lo); k < cov_sorted_count; k++) {
        cov_site_t *s = &cov_sites[cov_sorted[k]];
        if (s->address >= hi) {
            break;
        }
        if (InterlockedCompareExchange(&s->state, 1, 1) == 1) {
            ((unsigned char *)copy)[s->address - lo] = s->saved;
        }
    }
}

/* ---- Marking and unmarking ---- */

/* At the start of the window's first tick, UI thread. */
static void cov_mark(void) {
    if (!cov_armed || cov_open || cov_done) {
        return;
    }
    cov_sort();
    cov_open = 1;
    if (!cov_install_handler()) {
        cov_stage = "handler";
        InterlockedIncrement64(&cov_failures);
        return;
    }
    for (unsigned i = 0; i < cov_count; i++) {
        cov_site_t *s = &cov_sites[i];
        const unsigned char first = *(volatile unsigned char *)s->address;
        if (first == 0xe9 || first == 0xcc || COV_ENTRY_FOREIGN(s->address)) {
            ++cov_skipped;
            continue;
        }
        if (!cov_page_open(s->address)) {
            InterlockedIncrement64(&cov_failures);
            continue;
        }
        s->saved = first;
        InterlockedExchange(&s->state, 1);
        cov_code_write(s->address, 0xcc);
        ++cov_marked;
    }
    cov_stage = "marked";
}
/* After tick N, and at stop: every mark not yet hit goes back. */
static void cov_unmark(void) {
    if (!cov_open || cov_done) {
        return;
    }
    for (unsigned i = 0; i < cov_count; i++) {
        cov_site_t *s = &cov_sites[i];
        if (InterlockedCompareExchange(&s->state, 3, 1) == 1) {
            cov_code_write(s->address, s->saved);
        }
    }
    if (!cov_pages_close()) {
        InterlockedIncrement64(&cov_failures);
    }
    cov_done = 1;
    cov_stage = "done";
}
/* Per admitted frame at its start, UI thread. */
static void cov_frame(uint64_t tick) {
    if (!cov_armed || cov_done) {
        return;
    }
    if (tick == 1 && !cov_open) {
        cov_mark();
    }
    if (tick > cov_ticks) {
        cov_unmark();
    }
}
/* Before the first step, UI thread, with the list loaded: 1 when armed. */
static int cov_arm(unsigned ticks) {
    if (cov_armed) {
        return stats.active && ticks == cov_ticks;
    }
    if (!ticks || ticks > 6000 || !cov_count || !stats.active || (boot_mode && boot_phase) || stats.issued ||
        GetCurrentThreadId() != ui_thread) {
        cov_stage = "refused";
        return 0;
    }
    cov_ticks = ticks;
    cov_armed = 1;
    cov_stage = "armed";
    return 1;
}

/* ---- Status and rows ---- */

static int cov_status(char *out, size_t cap) {
    status_row row = status_begin(out, cap);
    status_uint(&row, "armed", cov_armed);
    status_uint(&row, "ticks", cov_ticks);
    status_uint(&row, "listed", cov_count);
    status_uint(&row, "invalid", cov_invalid);
    status_uint(&row, "marked", cov_marked);
    status_uint(&row, "skipped", cov_skipped);
    status_i64(&row, "hits", cov_hits);
    status_i64(&row, "foreign", cov_foreign);
    status_i64(&row, "failures", cov_failures);
    status_text(&row, "stage", cov_stage);
    return status_end(&row);
}
/* Row i: the i-th listed function that ran (after the marks are off), with its first tick. */
static unsigned cov_row_cursor, cov_row_site;
static int cov_row(uint64_t index, char *out, size_t cap) {
    if (!cov_done) {
        return 0;
    }
    if (index < cov_row_cursor) {
        cov_row_cursor = 0;
        cov_row_site = 0;
    }
    for (; cov_row_site < cov_count; cov_row_site++) {
        const cov_site_t *s = &cov_sites[cov_row_site];
        if (s->state != 2) {
            continue;
        }
        if (cov_row_cursor == index) {
            status_row row = status_begin(out, cap);
            status_u64(&row, "index", index);
            status_hex_u64(&row, "address", s->address - (uintptr_t)X4P(COV_BASE));
            status_i64(&row, "tick", s->tick);
            ++cov_row_cursor;
            ++cov_row_site;
            return status_end(&row);
        }
        ++cov_row_cursor;
    }
    return 0;
}

/* ---- The list file ---- */

/* Hexadecimal addresses, one per line, '#' comments. 0 when a line is not an address or the list is full. */
static int cov_load_text(const char *text, size_t size) {
    size_t i = 0;
    while (i < size) {
        uint64_t value = 0;
        int digits = 0;
        if (text[i] == '#') {
            while (i < size && text[i] != '\n') {
                i++;
            }
            continue;
        }
        if (i + 1 < size && text[i] == '0' && (text[i + 1] == 'x' || text[i + 1] == 'X')) {
            i += 2;
        }
        for (; i < size; i++) {
            const char c = text[i];
            int d = c >= '0' && c <= '9'   ? c - '0'
                    : c >= 'a' && c <= 'f' ? c - 'a' + 10
                    : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                           : -1;
            if (d < 0) {
                break;
            }
            value = value * 16 + (uint64_t)d;
            if (++digits > 16) {
                return 0;
            }
        }
        if (digits && !cov_add(value)) {
            return 0;
        }
        while (i < size && text[i] != '\n') {
            if (text[i] != '\r' && text[i] != ' ' && text[i] != '\t') {
                return 0;
            }
            i++;
        }
        i++;
    }
    return 1;
}
