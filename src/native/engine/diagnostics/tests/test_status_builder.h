/* Status builder tests: synthetic tests of diagnostics/status_builder.h (no game runs here).
 * Each row is built twice, by the builder and by one snprintf of the joined format, into buffers of every
 * size from 0 to past the row's end, with the program's snprintf as it is and at its widest
 * (test_wide_snprintf.h beside it). The buffers must hold the same bytes, and the ends must answer what
 * the old return expressions gave. */

#define TEST_STATUS_BUILDER_BUFFER 768u
#define TEST_STATUS_BUILDER_FILL 'Z'

typedef void (*test_status_builder_build)(status_row *row);
typedef int (*test_status_builder_reference)(char *out, size_t capacity);

/* One row against its reference at every capacity; the row's text at full size goes to text. */
static void test_status_builder_compare(const char *name, test_status_builder_build build,
                                        test_status_builder_reference reference, char *text,
                                        size_t text_size) {
    char built[TEST_STATUS_BUILDER_BUFFER];
    char expected[TEST_STATUS_BUILDER_BUFFER];
    memset(expected, TEST_STATUS_BUILDER_FILL, sizeof(expected));
    const int whole = reference(expected, sizeof(expected));
    assert(whole >= 0 && (size_t)whole + 3 < sizeof(expected));
    for (size_t capacity = 0; capacity <= (size_t)whole + 3; ++capacity) {
        memset(built, TEST_STATUS_BUILDER_FILL, sizeof(built));
        memset(expected, TEST_STATUS_BUILDER_FILL, sizeof(expected));
        status_row row = status_begin(built, capacity);
        build(&row);
        const int n = reference(expected, capacity);
        if (memcmp(built, expected, sizeof(built)) != 0) {
            printf("status builder: %s differs from snprintf at capacity %u\n", name, (unsigned)capacity);
            assert(0);
        }
        /* the return expressions the status functions used */
        assert(status_end(&row) == (n > 0 && (size_t)n < capacity ? n : 0));
        assert(status_end_or_negative(&row) == (n < 0 || (size_t)n >= capacity ? -1 : n));
        assert(status_length(&row) == n);
        assert(status_fits(&row) == (n >= 0 && (size_t)n < capacity));
    }
    status_row row = status_begin(built, sizeof(built));
    build(&row);
    snprintf(text, text_size, "%s", built);
}

/* Every keyed appender, edge values. */
static void test_status_builder_fields_build(status_row *row) {
    status_uint(row, "u0", 0u);
    status_uint(row, "umax", 4294967295u);
    status_int(row, "imin", INT_MIN);
    status_int(row, "ineg", -1);
    status_u64(row, "u64max", UINT64_MAX);
    status_i64(row, "i64min", INT64_MIN);
    status_i64(row, "i64", 7);
    status_flag(row, "flag", 5);
    status_flag(row, "noflag", 0);
    status_hex(row, "hex", 48879u);
    status_hex_u64(row, "hexu64", 20015998343868ULL);
    status_hex_digits(row, "hex8", 171u, 8);
    status_hex_digits(row, "hex2", 2748u, 2);
    status_hex_u64_digits(row, "hex10", 644004ULL, 10);
    status_hex64(row, "hex64", 644004ULL);
    status_char(row, "char", 'q');
    status_text(row, "text", "abc");
    status_text(row, "empty", "");
    status_fixed(row, "f3", 3.14159, 3);
    status_fixed(row, "f0", -2.5, 0);
    status_fixed(row, "fneg0", -0.0, 1);
    status_general(row, "g6", 1234567.0, 6);
    status_general(row, "g4", -0.000123456, 4);
    status_general(row, "g17", 0.1, 17);
    status_general(row, "inf", HUGE_VAL, 3);
    status_format(row, "alt", "%#x", 255u);
    status_format(row, "plus", "%+.0f", 2.5);
    status_format(row, "precision", "%.*s", 2, "abcdef");
    status_word(row, "none");
}
static int test_status_builder_fields_reference(char *out, size_t capacity) {
    return snprintf(
            out, capacity,
            "u0=%u umax=%u imin=%d ineg=%d u64max=%llu i64min=%lld i64=%lld flag=%u noflag=%u hex=%x "
            "hexu64=%llx hex8=%08x hex2=%02x hex10=%010llx hex64=%016llx char=%c text=%s empty=%s f3=%.3f "
            "f0=%.0f fneg0=%.1f g6=%g g4=%.4g g17=%.17g inf=%.3g alt=%#x plus=%+.0f precision=%.*s none",
            0u, 4294967295u, INT_MIN, -1, (unsigned long long)UINT64_MAX, (long long)INT64_MIN, (long long)7,
            1u, 0u, 48879u, 20015998343868ULL, 171u, 2748u, 644004ULL, 644004ULL, 'q', "abc", "", 3.14159,
            -2.5, -0.0, 1234567.0, -0.000123456, 0.1, HUGE_VAL, 255u, 2.5, 2, "abcdef");
}

/* Compound values, another separator, a part that continues a row. */
static void test_status_builder_compound_build(status_row *row) {
    status_word(row, "WORLD_FIND_EVENT");
    status_key(row, "held");
    status_append_i64(row, -3);
    status_append_text(row, "/");
    status_append_u64(row, 4);
    status_append_text(row, ":");
    status_append_hex64(row, 65261ULL);
    status_key(row, "pos");
    status_append_fixed(row, 1.25, 1);
    status_append_text(row, ",");
    status_append_general(row, 2.0e-9, 3);
    status_append_char(row, 'x');
    status_append_hex(row, 31u);
    status_append_hex_u64(row, 11259375ULL);
    status_append_hex_digits(row, 7u, 4);
    status_append_hex_u64_digits(row, 9ULL, 3);
    status_append_uint(row, 12u);
    status_append_int(row, -12);
    status_append_format(row, "%#llx", 16ULL);
    status_separator(row, ";");
    status_u64(row, "slot", 3);
    status_text(row, "why", "none");
    status_key_indexed(row, "fs", 4u);
    status_append_int(row, -1);
    status_key_join(row, "sector", "_keyed");
    status_append_u64(row, 5u);
}
static int test_status_builder_compound_reference(char *out, size_t capacity) {
    return snprintf(out, capacity,
                    "WORLD_FIND_EVENT held=%lld/%llu:%016llx pos=%.1f,%.3g%c%x%llx%04x%03llx%u%d%#llx;"
                    "slot=%llu;why=%s;"
                    "fs%u=%d;%s_keyed=%llu",
                    (long long)-3, 4ULL, 65261ULL, 1.25, 2.0e-9, 'x', 31u, 11259375ULL, 7u, 9ULL, 12u, -12,
                    16ULL, 3ULL, "none", 4u, -1, "sector", 5ULL);
}
static void test_status_builder_continue_build(status_row *row) {
    status_row part = status_continue(row->out, row->capacity);
    status_uint(&part, "first", 1u);
    status_text(&part, "second", "two");
    *row = part;
}
static int test_status_builder_continue_reference(char *out, size_t capacity) {
    return snprintf(out, capacity, " first=%u second=%s", 1u, "two");
}
/* An empty text still writes its ending 0, as snprintf of "%s" with "" does. */
static void test_status_builder_empty_build(status_row *row) {
    status_append_text(row, "");
}
static int test_status_builder_empty_reference(char *out, size_t capacity) {
    return snprintf(out, capacity, "%s", "");
}

/* A null text is written as snprintf writes one for "%s" (the rows' old formats passed some such texts). */
static const char *test_status_builder_null_text(void) {
    const char *volatile text = NULL; /* not a constant: the compiler cannot see it is null */
    return text;
}
static void test_status_builder_null_build(status_row *row) {
    status_word(row, test_status_builder_null_text());
    status_text(row, "why", test_status_builder_null_text());
    status_uint(row, "after", 1u);
    status_key(row, "parts");
    status_append_text(row, test_status_builder_null_text());
    status_append_text(row, "/");
    status_key_join(row, test_status_builder_null_text(), "_keyed");
    status_append_uint(row, 2u);
    status_key_join(row, "sector", test_status_builder_null_text());
    status_append_uint(row, 3u);
}
static int test_status_builder_null_reference(char *out, size_t capacity) {
    const char *const text = test_status_builder_null_text();
    return snprintf(out, capacity, "%s why=%s after=%u parts=%s/ %s_keyed=%u sector%s=%u", text, text, 1u,
                    text, text, 2u, text, 3u);
}

/* The values at the ends of each kind's range, and floating point values that are no numbers. */
static void test_status_builder_ends_build(status_row *row) {
    status_int(row, "imax", INT_MAX);
    status_i64(row, "i64max", INT64_MAX);
    status_u64(row, "u64zero", 0u);
    status_hex_digits(row, "hex0", 0u, 8);
    status_hex64(row, "hexmax", UINT64_MAX);
    status_fixed(row, "nan", NAN, 3);
    status_fixed(row, "minf", -HUGE_VAL, 2);
    status_general(row, "gnan", -NAN, 4);
    status_fixed(row, "big", 1e300, 2);
    status_general(row, "tiny", 4.9e-324, 6);
    status_char(row, "nul", 0);
    status_text(row, "after", "end");
}
static int test_status_builder_ends_reference(char *out, size_t capacity) {
    return snprintf(out, capacity,
                    "imax=%d i64max=%lld u64zero=%llu hex0=%08x hexmax=%016llx nan=%.3f minf=%.2f gnan=%.4g "
                    "big=%.2f tiny=%g nul=%c after=%s",
                    INT_MAX, (long long)INT64_MAX, 0ULL, 0u, (unsigned long long)UINT64_MAX, (double)NAN,
                    -HUGE_VAL, (double)-NAN, 1e300, 4.9e-324, 0, "end");
}

/* A list whose items go in whole or not at all, with one byte to spare, "-" when none went in (the shape of
 * the Gravidar shadow's census): the old snprintf loop and the builder with marks. */
static int test_status_builder_whole_reference(char *out, size_t capacity, unsigned items) {
    int n = snprintf(out, capacity, " census=%u callers=", items);
    if (n <= 0 || (size_t)n >= capacity) {
        return 0;
    }
    unsigned shown = 0;
    for (unsigned i = 0; i < items; i++) {
        const int m = snprintf(out + n, capacity - (size_t)n, "%s%llx:%s", shown ? "," : "",
                               (unsigned long long)(4096u + i), "worker");
        if (m <= 0 || (size_t)m >= capacity - (size_t)n - 1) {
            break;
        }
        n += m;
        ++shown;
    }
    if (!shown && (size_t)n + 1 < capacity) {
        out[n++] = '-';
        out[n] = 0;
    }
    return n;
}
static int test_status_builder_whole_build(char *out, size_t capacity, unsigned items) {
    status_row row = status_continue(out, capacity);
    status_uint(&row, "census", items);
    status_key(&row, "callers");
    if (!status_fits(&row)) {
        return 0;
    }
    unsigned shown = 0;
    for (unsigned i = 0; i < items; i++) {
        const status_mark before = status_mark_here(&row);
        status_append_text(&row, shown ? "," : "");
        status_append_hex_u64(&row, 4096u + i);
        status_append_text(&row, ":");
        status_append_text(&row, "worker");
        if (!status_keep_whole(&row, before, 1)) {
            break;
        }
        ++shown;
    }
    if (!shown && status_has_room(&row, 1)) {
        status_append_text(&row, "-");
    }
    return status_length(&row);
}
static void test_status_builder_whole(void) {
    char built[TEST_STATUS_BUILDER_BUFFER];
    char expected[TEST_STATUS_BUILDER_BUFFER];
    for (unsigned items = 0; items <= 6; items += 3) {
        for (size_t capacity = 0; capacity < 120; ++capacity) {
            memset(built, TEST_STATUS_BUILDER_FILL, sizeof(built));
            memset(expected, TEST_STATUS_BUILDER_FILL, sizeof(expected));
            const int got = test_status_builder_whole_build(built, capacity, items);
            const int want = test_status_builder_whole_reference(expected, capacity, items);
            if (got != want || memcmp(built, expected, sizeof(built)) != 0) {
                printf("status builder: whole parts differ from snprintf at capacity %u, %u items\n",
                       (unsigned)capacity, items);
                assert(0);
            }
        }
    }
}

/* A part whole or not at all, cleared when it does not fit (the path stamps' players part): the old snprintf
 * pair and the builder with a mark. */
static int test_status_builder_cleared_reference(char *out, size_t capacity) {
    int n = snprintf(out, capacity, "armed=%d", 1);
    if (n > 0 && (size_t)n < capacity) {
        const int m = snprintf(out + n, capacity - (size_t)n, " players=%u/%llu hash_v=%d", 3u, 12345ULL, 2);
        if (m > 0 && (size_t)m < capacity - (size_t)n) {
            n += m;
        } else {
            out[n] = 0;
        }
    }
    return n > 0 && (size_t)n < capacity ? n : 0;
}
static int test_status_builder_cleared_build(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", 1);
    if (status_fits(&row)) {
        const status_mark mark = status_mark_here(&row);
        status_key(&row, "players");
        status_append_uint(&row, 3u);
        status_append_text(&row, "/");
        status_append_u64(&row, 12345ULL);
        status_int(&row, "hash_v", 2);
        status_keep_whole_or_clear(&row, mark, 0);
    }
    return status_end(&row);
}
static void test_status_builder_cleared(void) {
    char built[TEST_STATUS_BUILDER_BUFFER];
    char expected[TEST_STATUS_BUILDER_BUFFER];
    for (size_t capacity = 0; capacity < 60; ++capacity) {
        memset(built, TEST_STATUS_BUILDER_FILL, sizeof(built));
        memset(expected, TEST_STATUS_BUILDER_FILL, sizeof(expected));
        const int got = test_status_builder_cleared_build(built, capacity);
        const int want = test_status_builder_cleared_reference(expected, capacity);
        if (got != want || memcmp(built, expected, sizeof(built)) != 0) {
            printf("status builder: a cleared part differs from snprintf at capacity %u\n",
                   (unsigned)capacity);
            assert(0);
        }
    }
}

static void test_status_builder(void) {
    char text[TEST_STATUS_BUILDER_BUFFER];
    for (int wide = 0; wide <= 1; ++wide) {
        test_wide = wide;
        test_status_builder_compare("fields", test_status_builder_fields_build,
                                    test_status_builder_fields_reference, text, sizeof(text));
        if (!wide) {
            assert(strstr(text, "umax=4294967295 imin=-2147483648 ") &&
                   strstr(text, " hex64=000000000009d3a4 "));
            assert(strstr(text, " flag=1 noflag=0 ") && strstr(text, " alt=0xff plus=+") &&
                   strstr(text, " precision=ab none"));
        } else {
            assert(strstr(text, " hex64=ffffffffffffffff ") && strstr(text, " text=abc empty= "));
        }
        test_status_builder_compare("compound", test_status_builder_compound_build,
                                    test_status_builder_compound_reference, text, sizeof(text));
        test_status_builder_compare("continue", test_status_builder_continue_build,
                                    test_status_builder_continue_reference, text, sizeof(text));
        test_status_builder_compare("empty", test_status_builder_empty_build,
                                    test_status_builder_empty_reference, text, sizeof(text));
        test_status_builder_compare("null text", test_status_builder_null_build,
                                    test_status_builder_null_reference, text, sizeof(text));
        test_status_builder_compare("ends", test_status_builder_ends_build,
                                    test_status_builder_ends_reference, text, sizeof(text));
        test_status_builder_whole();
        test_status_builder_cleared();
    }
    test_wide = 0;
    /* status_begin writes nothing: a function may begin its row before a path that answers without one */
    char out[16];
    memset(out, TEST_STATUS_BUILDER_FILL, sizeof(out));
    status_row untouched = status_begin(out, sizeof(out));
    assert(out[0] == TEST_STATUS_BUILDER_FILL && status_end(&untouched) == 0 &&
           status_length(&untouched) == 0);
    /* a failed row (snprintf answered an error) is no row: nothing more is written, every end says so */
    status_row row = status_begin(out, sizeof(out));
    status_uint(&row, "a", 1u);
    row.failed = 1;
    status_uint(&row, "b", 2u);
    assert(!strcmp(out, "a=1") && !status_fits(&row) && status_end(&row) == 0);
    assert(status_end_or_negative(&row) == -1 && status_length(&row) == -1);
    puts("status builder: every appender writes what one snprintf of the joined format writes, "
         "at every buffer size, widest values too; the ends answer as the old return expressions tests PASS");
}
