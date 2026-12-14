/* Status builder: builds a status row field by field in the caller's buffer.
 * Use it for every status row: status_begin, one call per field, then the end that the function answers with.
 * Every value goes through snprintf, so the row is byte for byte what one snprintf of the joined format
 * gives, also when the buffer cuts it (diagnostics/status_row.h reads a cut from the buffer's last byte).
 * Limits: nothing is written past the first cut; status_length still counts the whole row, as snprintf does.
 * History: docs/native/history/status_builder.md */
#ifndef LOCKSTEP_STATUS_BUILDER_H
#define LOCKSTEP_STATUS_BUILDER_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* ---- The row ---- */

/* A row being built. Owned by the one call that builds it (a local variable). */
typedef struct {
    char *out;             /* the caller's buffer */
    size_t capacity;       /* its size in bytes */
    size_t length; /* the row's length so far, counted as snprintf counts: it may pass the capacity */
    const char *separator; /* written before every item but the row's first */
    int items; /* items so far; the first one goes without the separator */
    int failed; /* an snprintf answered an error: the row is no row */
} status_row;

/* A new row at the start of the buffer: its first item has no separator. Nothing is written yet: the buffer
 * is untouched until the first item (which writes its ending 0 too). */
static inline status_row status_begin(char *out, size_t capacity) {
    status_row row;
    row.out = out;
    row.capacity = capacity;
    row.length = 0;
    row.separator = " ";
    row.items = 0;
    row.failed = 0;
    return row;
}

/* A part that continues someone else's row: its first item has the separator too. */
static inline status_row status_continue(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    row.items = 1;
    return row;
}

/* The separator written before the next items (a row of "a=1;b=2" takes ";"). */
static inline void status_separator(status_row *row, const char *separator) {
    row->separator = separator;
}

/* ---- Writing (as snprintf writes: the text cut at the buffer's end, always ended by 0) ---- */

/* Where the next byte goes, or NULL past the end (snprintf then only counts). With status_room and
 * status_counted it also lets a function of the old (out, capacity) shape write a part at the row's end. */
static inline char *status_at(const status_row *row) {
    if (row->length >= row->capacity) {
        return NULL;
    }
    return row->out + row->length;
}

/* The bytes left for the next snprintf, its ending 0 included. */
static inline size_t status_room(const status_row *row) {
    if (row->length >= row->capacity) {
        return 0;
    }
    return row->capacity - row->length;
}

/* Takes an snprintf's answer: the bytes it counted, or an error. */
static inline void status_counted(status_row *row, int written) {
    if (written < 0) {
        row->failed = 1;
        return;
    }
    row->length += (size_t)written;
}

/* The escape hatch: one value whose conversion has no appender below (%#x, %+.0f, %.*s). Kept a macro so the
 * value goes through snprintf itself (the test program's widest-value snprintf measures it). */
#define status_append_format(row, ...) \
    status_counted((row), (row)->failed ? 0 : snprintf(status_at(row), status_room(row), __VA_ARGS__))

/* Literal text, as snprintf's "%s" would write it (a null text through snprintf, which writes a word). */
static inline void status_append_text(status_row *row, const char *text) {
    if (row->failed) {
        return;
    }
    if (!text) {
        status_append_format(row, "%s", text);
        return;
    }
    const size_t length = strlen(text);
    const size_t room = status_room(row);
    if (room > 0) {
        const size_t copied = length < room - 1 ? length : room - 1;
        memcpy(row->out + row->length, text, copied);
        row->out[row->length + copied] = 0;
    }
    row->length += length;
}

/* ---- Values without a key (parts of a compound value such as held=1/2/3) ---- */

static inline void status_append_uint(status_row *row, unsigned value) {
    status_append_format(row, "%u", value);
}

static inline void status_append_int(status_row *row, int value) {
    status_append_format(row, "%d", value);
}

static inline void status_append_u64(status_row *row, uint64_t value) {
    status_append_format(row, "%llu", (unsigned long long)value);
}

static inline void status_append_i64(status_row *row, int64_t value) {
    status_append_format(row, "%lld", (long long)value);
}

/* Hexadecimal without leading zeros. */
static inline void status_append_hex(status_row *row, unsigned value) {
    status_append_format(row, "%x", value);
}

static inline void status_append_hex_u64(status_row *row, uint64_t value) {
    status_append_format(row, "%llx", (unsigned long long)value);
}

/* Hexadecimal with leading zeros to a width of digits (%08x is digits 8). */
static inline void status_append_hex_digits(status_row *row, unsigned value, int digits) {
    status_append_format(row, "%0*x", digits, value);
}

static inline void status_append_hex_u64_digits(status_row *row, uint64_t value, int digits) {
    status_append_format(row, "%0*llx", digits, (unsigned long long)value);
}

/* A 64-bit value as 16 hexadecimal digits (%016llx): addresses, digests, seeds. */
static inline void status_append_hex64(status_row *row, uint64_t value) {
    status_append_hex_u64_digits(row, value, 16);
}

static inline void status_append_char(status_row *row, char value) {
    status_append_format(row, "%c", value);
}

/* A fixed number of decimals (%.3f is decimals 3). */
static inline void status_append_fixed(status_row *row, double value, int decimals) {
    status_append_format(row, "%.*f", decimals, value);
}

/* Significant digits (%.4g is digits 4; %g is digits 6). */
static inline void status_append_general(status_row *row, double value, int digits) {
    status_append_format(row, "%.*g", digits, value);
}

/* ---- Items: the separator, then a key=value field or a bare word ---- */

static inline void status_separate(status_row *row) {
    if (row->items > 0) {
        status_append_text(row, row->separator);
    }
    ++row->items;
}

/* A word without a key (a row's name, or "none"). */
static inline void status_word(status_row *row, const char *word) {
    status_separate(row);
    status_append_text(row, word);
}

/* "key=", for a compound value written by the appenders above. */
static inline void status_key(status_row *row, const char *key) {
    status_separate(row);
    status_append_text(row, key);
    status_append_text(row, "=");
}

/* "<name><suffix>=", a key made of a name the row holds (sector_keyed=), for a value the appenders write. */
static inline void status_key_join(status_row *row, const char *name, const char *suffix) {
    status_separate(row);
    status_append_text(row, name);
    status_append_text(row, suffix);
    status_append_text(row, "=");
}

/* "<prefix><index>=", a key per slot or entry (slot3=), for a value written by the appenders above. */
static inline void status_key_indexed(status_row *row, const char *prefix, unsigned index) {
    status_separate(row);
    status_append_text(row, prefix);
    status_append_uint(row, index);
    status_append_text(row, "=");
}

static inline void status_uint(status_row *row, const char *key, unsigned value) {
    status_key(row, key);
    status_append_uint(row, value);
}

static inline void status_int(status_row *row, const char *key, int value) {
    status_key(row, key);
    status_append_int(row, value);
}

static inline void status_u64(status_row *row, const char *key, uint64_t value) {
    status_key(row, key);
    status_append_u64(row, value);
}

static inline void status_i64(status_row *row, const char *key, int64_t value) {
    status_key(row, key);
    status_append_i64(row, value);
}

/* A condition as 1 or 0. */
static inline void status_flag(status_row *row, const char *key, int condition) {
    status_uint(row, key, condition != 0);
}

static inline void status_hex(status_row *row, const char *key, unsigned value) {
    status_key(row, key);
    status_append_hex(row, value);
}

static inline void status_hex_u64(status_row *row, const char *key, uint64_t value) {
    status_key(row, key);
    status_append_hex_u64(row, value);
}

static inline void status_hex_digits(status_row *row, const char *key, unsigned value, int digits) {
    status_key(row, key);
    status_append_hex_digits(row, value, digits);
}

static inline void status_hex_u64_digits(status_row *row, const char *key, uint64_t value, int digits) {
    status_key(row, key);
    status_append_hex_u64_digits(row, value, digits);
}

static inline void status_hex64(status_row *row, const char *key, uint64_t value) {
    status_key(row, key);
    status_append_hex64(row, value);
}

static inline void status_char(status_row *row, const char *key, char value) {
    status_key(row, key);
    status_append_char(row, value);
}

static inline void status_text(status_row *row, const char *key, const char *text) {
    status_key(row, key);
    status_append_text(row, text);
}

static inline void status_fixed(status_row *row, const char *key, double value, int decimals) {
    status_key(row, key);
    status_append_fixed(row, value, decimals);
}

static inline void status_general(status_row *row, const char *key, double value, int digits) {
    status_key(row, key);
    status_append_general(row, value, digits);
}

/* The escape hatch with a key: status_format(&row, "turn", "%+.0f", value). */
#define status_format(row, key, ...)              \
    do {                                          \
        status_key((row), (key));                 \
        status_append_format((row), __VA_ARGS__); \
    } while (0)

/* ---- Parts that go in whole or not at all ---- */

/* Where the row stands, to take a part back to. */
typedef struct {
    size_t length;
    int items;
    int failed;
} status_mark;

static inline status_mark status_mark_here(const status_row *row) {
    status_mark mark;
    mark.length = row->length;
    mark.items = row->items;
    mark.failed = row->failed;
    return mark;
}

/* Keeps the part appended since the mark when more than spare bytes stay free after it; otherwise takes it
 * back and answers 0. A part taken back leaves its bytes behind the row's end, as a cut snprintf did. */
static inline int status_keep_whole(status_row *row, status_mark mark, size_t spare) {
    if (!row->failed && row->length + spare < row->capacity) {
        return 1;
    }
    row->length = mark.length;
    row->items = mark.items;
    row->failed = mark.failed;
    return 0;
}

/* As status_keep_whole, and a part taken back is cleared: the row's text ends at the mark again (the old
 * out[n] = 0 after a part that did not fit). */
static inline int status_keep_whole_or_clear(status_row *row, status_mark mark, size_t spare) {
    if (status_keep_whole(row, mark, spare)) {
        return 1;
    }
    if (row->length < row->capacity) {
        row->out[row->length] = 0;
    }
    return 0;
}

/* More than bytes free after the row's end (the old checks n + bytes < capacity). */
static inline int status_has_room(const status_row *row, size_t bytes) {
    return !row->failed && row->length + bytes < row->capacity;
}

/* ---- The end: each status function keeps the answer it gave before ---- */

/* The whole row fits. */
static inline int status_fits(const status_row *row) {
    return !row->failed && row->length < row->capacity;
}

/* The row's length; 0 when it is empty, cut or failed (most status functions). */
static inline int status_end(const status_row *row) {
    if (!status_fits(row) || row->length == 0) {
        return 0;
    }
    return (int)row->length;
}

/* The row's length; -1 when it is cut or failed. */
static inline int status_end_or_negative(const status_row *row) {
    if (!status_fits(row)) {
        return -1;
    }
    return (int)row->length;
}

/* What one snprintf of the whole row would answer: the full length (past the capacity when cut), or -1. */
static inline int status_length(const status_row *row) {
    if (row->failed) {
        return -1;
    }
    return (int)row->length;
}
#endif
