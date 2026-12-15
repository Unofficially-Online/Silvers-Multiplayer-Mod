/* Speech language (native_gate_speech_language, on by default after the speak timer).
 * Each client reads the English code point counts produced by launcher/speechlengths.py.
 * A line's end drives mission events and must be the same tick in every language.
 * X4LSPL1 followed by a zero byte, row count and reserved zero, then sorted triples
 * of page, line and length. All numbers are little-endian u32. */
#include "diagnostics/status_builder.h" /* this C row writer stays in the all-Rust DLL too */
typedef struct {
    uint32_t page, line, points;
} slang_entry;

static struct {
    slang_entry *table;
    uint32_t entries;
    int installed, on;
    const char *why;
    unsigned char *page;
    unsigned char original[5], patched[5];
    volatile LONG64 hits, misses, x4;
    slang_count_fn count_test;
} slang = {.why = "off"};

/* The table from a file's bytes (the format above); 1 when taken. The old table is kept on a refusal. */
static int slang_take(const unsigned char *data, size_t size) {
    static const unsigned char magic[8] = {'X', '4', 'L', 'S', 'P', 'L', '1', 0};
    uint32_t count = 0, zero = 1;
    if (!data || size < 16 || memcmp(data, magic, 8)) {
        return 0;
    }
    memcpy(&count, data + 8, 4);
    memcpy(&zero, data + 12, 4);
    if (zero || count > SLANG_MAX || size != 16u + (size_t)count * 12u) {
        return 0;
    }
    slang_entry *table = count ? malloc((size_t)count * sizeof(slang_entry)) : NULL;
    if (count && !table) {
        return 0;
    }
    for (uint32_t i = 0; i < count; i++) {
        memcpy(&table[i], data + 16 + (size_t)i * 12u, 12);
        if (i && (table[i].page < table[i - 1].page ||
                  (table[i].page == table[i - 1].page && table[i].line <= table[i - 1].line))) {
            free(table);
            return 0;
        }
    }
    free(slang.table);
    slang.table = table;
    slang.entries = count;
    return 1;
}
/* Load a UTF-8 path from the disposable profile. */
static int slang_load(const char *path) {
    WCHAR wide[MAX_PATH];
    int ok = 0;
    if (!path || !*path || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, MAX_PATH)) {
        slang.why = "path";
        return 0;
    }
    HANDLE file = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        slang.why = "no_file";
        return 0;
    }
    LARGE_INTEGER size;
    if (GetFileSizeEx(file, &size) && size.QuadPart >= 16 && size.QuadPart <= 16 + (LONGLONG)SLANG_MAX * 12) {
        unsigned char *data = malloc((size_t)size.QuadPart);
        DWORD got = 0;
        if (data && ReadFile(file, data, (DWORD)size.QuadPart, &got, NULL) && got == (DWORD)size.QuadPart) {
            ok = slang_take(data, (size_t)got);
        }
        free(data);
    }
    CloseHandle(file);
    slang.why = ok ? "-" : "table";
    return ok;
}

static uint64_t slang_key(uint32_t i) {
    return ((uint64_t)slang.table[i].page << 32) | slang.table[i].line;
}

#ifndef X4MP_RUST_SPEAK_TIMER
/* The count itself denotes a missing key. A zero-length line can be present. */
static uint32_t speak_duration_search(uint32_t page, uint32_t line, uint32_t count) {
    const uint64_t wanted = ((uint64_t)page << 32) | line;
    uint32_t lo = 0, hi = count;
    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2;
        const uint64_t key = slang_key(mid);
        if (key == wanted) {
            return mid;
        }
        if (key < wanted) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return count;
}
static double speak_duration_seconds(uint32_t points) {
    return (double)points * SLANG_FACTOR;
}
#endif

static int slang_find(uint32_t page, uint32_t line, uint32_t *points) {
    const uint32_t index = speak_duration_search(page, line, slang.entries);
    if (index >= slang.entries) {
        return 0;
    }
    *points = slang.table[index].points;
    return 1;
}

#include "x4/ui/speech_language_call.h"

static int slang_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", slang.installed);
    status_int(&row, "on", slang.on);
    status_u64(&row, "entries", slang.entries);
    status_i64(&row, "hits", slang.hits);
    status_i64(&row, "misses", slang.misses);
    status_i64(&row, "x4", slang.x4);
    status_text(&row, "why", slang.why);
    return status_end(&row);
}
