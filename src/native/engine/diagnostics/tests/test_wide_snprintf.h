/* Wide snprintf (tests): the test program's snprintf; core/tests/test_gate.c includes it before core/gate.c.
 * With test_wide on, every integer conversion prints the widest value of its type: a status row's worst case.
 * With test_wide off (always, but in diagnostics/tests/test_status_row.h) it is vsnprintf.
 * History: docs/native/history/status_row.md */

/* How it works. With test_wide on, every integer conversion of the format prints the widest value of its type
 * (the most negative for a signed one) through the conversion's own flags, width and precision; strings,
 * characters, pointers and floating point values print as they are. A status row built that way is the row's
 * worst case by its format for the lists as they stand: what a long game's counters can reach. The answer is
 * the full length, as snprintf's. An append past its buffer's end is seen here too:
 * 'n+=snprintf(text+n,sizeof(text)-(size_t)n,...)' without a look at n hands over a capacity that wrapped
 * below zero once n passed the size, and the real snprintf would write beyond the buffer. With test_wide on
 * such a call writes nothing and is counted (test_wide_past, the first formats kept). */
#ifndef TEST_WIDE_SNPRINTF_H
#define TEST_WIDE_SNPRINTF_H
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <limits.h>
static int test_wide;
#define TEST_WIDE_PAST 24u
static unsigned test_wide_past, test_wide_past_kept;
static const char *test_wide_past_format[TEST_WIDE_PAST], *test_wide_past_where[TEST_WIDE_PAST];
static const char *test_wide_where = "-"; /* who is building a row now (the test's own label) */
static void test_wide_put(char *out, size_t capacity, size_t *at, const char *text, int length) {
    for (int i = 0; i < length; i++) {
        if (capacity && *at + 1 < capacity) {
            out[*at] = text[i];
        }
        ++*at;
    }
}
static int test_wide_snprintf(char *out, size_t capacity, const char *format, ...) {
    va_list args;
    va_start(args, format);
    if (!test_wide) {
        const int n = vsnprintf(out, capacity, format, args);
        va_end(args);
        return n;
    }
    if (capacity > ((size_t)1 << 40)) { /* a size that wrapped: the append is past its buffer's end */
        ++test_wide_past;
        unsigned known = 0;
        for (unsigned i = 0; i < test_wide_past_kept; i++) {
            known |= test_wide_past_format[i] == format;
        }
        if (!known && test_wide_past_kept < TEST_WIDE_PAST) {
            test_wide_past_where[test_wide_past_kept] = test_wide_where;
            test_wide_past_format[test_wide_past_kept++] = format;
        }
        capacity = 0; /* count the length, write nothing */
    }
    size_t at = 0;
    char spec[48], piece[512];
    for (const char *p = format; *p;) {
        if (*p != '%') {
            test_wide_put(out, capacity, &at, p, 1);
            ++p;
            continue;
        }
        if (p[1] == '%') {
            test_wide_put(out, capacity, &at, "%", 1);
            p += 2;
            continue;
        }
        size_t s = 0;
        spec[s++] = *p++;
        int stars[2], star_count = 0;
        while (*p && strchr("-+ #0", *p) && s < sizeof(spec) - 8) {
            spec[s++] = *p++;
        }
        if (*p == '*') {
            stars[star_count++] = va_arg(args, int);
            spec[s++] = *p++;
        } else {
            while (*p >= '0' && *p <= '9' && s < sizeof(spec) - 8) {
                spec[s++] = *p++;
            }
        }
        if (*p == '.') {
            spec[s++] = *p++;
            if (*p == '*') {
                stars[star_count++] = va_arg(args, int);
                spec[s++] = *p++;
            } else {
                while (*p >= '0' && *p <= '9' && s < sizeof(spec) - 8) {
                    spec[s++] = *p++;
                }
            }
        }
        int longs = 0, size_type = 0, shorts = 0; /* l count; z, j or t; h count */
        for (;;) {
            if (*p == 'l') {
                ++longs;
                spec[s++] = *p++;
            } else if (*p == 'h') {
                ++shorts;
                spec[s++] = *p++;
            } else if (*p == 'z' || *p == 'j' || *p == 't') {
                size_type = *p;
                spec[s++] = *p++;
            } else {
                break;
            }
        }
        const char conversion = *p ? *p++ : 0;
        spec[s++] = conversion;
        spec[s] = 0;
        int length = 0;
#define TEST_WIDE_PRINT(value)                                                           \
    (star_count == 2   ? snprintf(piece, sizeof(piece), spec, stars[0], stars[1], value) \
     : star_count == 1 ? snprintf(piece, sizeof(piece), spec, stars[0], value)           \
                       : snprintf(piece, sizeof(piece), spec, value))
        if (conversion == 'd' || conversion == 'i') {
            if (longs >= 2 || size_type == 'j') {
                (void)va_arg(args, long long);
                length = TEST_WIDE_PRINT(LLONG_MIN);
            } else if (size_type == 'z' || size_type == 't') {
                (void)va_arg(args, ptrdiff_t);
                length = TEST_WIDE_PRINT((ptrdiff_t)INTPTR_MIN);
            } else if (longs == 1) {
                (void)va_arg(args, long);
                length = TEST_WIDE_PRINT(LONG_MIN);
            } else {
                (void)va_arg(args, int);
                length = TEST_WIDE_PRINT(shorts >= 2   ? (int)SCHAR_MIN
                                         : shorts == 1 ? (int)SHRT_MIN
                                                       : INT_MIN);
            }
        } else if (conversion == 'u' || conversion == 'x' || conversion == 'X' || conversion == 'o') {
            if (longs >= 2 || size_type == 'j') {
                (void)va_arg(args, unsigned long long);
                length = TEST_WIDE_PRINT(ULLONG_MAX);
            } else if (size_type == 'z' || size_type == 't') {
                (void)va_arg(args, size_t);
                length = TEST_WIDE_PRINT((size_t)SIZE_MAX);
            } else if (longs == 1) {
                (void)va_arg(args, unsigned long);
                length = TEST_WIDE_PRINT(ULONG_MAX);
            } else {
                (void)va_arg(args, unsigned);
                length = TEST_WIDE_PRINT(shorts >= 2   ? (unsigned)UCHAR_MAX
                                         : shorts == 1 ? (unsigned)USHRT_MAX
                                                       : UINT_MAX);
            }
        } else if (conversion == 'c') {
            const int value = va_arg(args, int);
            length = TEST_WIDE_PRINT(value);
        } else if (conversion == 's') {
            const char *value = va_arg(args, const char *);
            if (!star_count && s == 2) { /* a plain %s: the whole text, however long (the piece holds 511) */
                const char *text = value ? value : "(null)";
                test_wide_put(out, capacity, &at, text, (int)strlen(text));
                continue;
            }
            length = TEST_WIDE_PRINT(value);
        } else if (conversion == 'p') {
            void *value = va_arg(args, void *);
            length = TEST_WIDE_PRINT(value);
        } else if (conversion && strchr("fFeEgGaA", conversion)) {
            const double value = va_arg(args, double);
            length = TEST_WIDE_PRINT(value);
        } else {
            va_end(args);
            return -1;
        } /* a conversion this does not know: the caller's row fails, the test says so */
#undef TEST_WIDE_PRINT
        if (length < 0) {
            va_end(args);
            return -1;
        }
        if ((size_t)length >=
            sizeof(piece)) { /* a long string: its head through the piece, the length counted in full */
            test_wide_put(out, capacity, &at, piece, (int)sizeof(piece) - 1);
            at += (size_t)length - (sizeof(piece) - 1);
        } else {
            test_wide_put(out, capacity, &at, piece, length);
        }
    }
    va_end(args);
    if (capacity) {
        out[at < capacity ? at : capacity - 1] = 0;
    }
    return (int)at;
}
#endif
