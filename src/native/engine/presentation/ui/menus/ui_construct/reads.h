/* UI construct, part: reads of X4: strings, macro and connection names, a sequence's entries,
 * the class test, a container's planned sequence, its fingerprint, the plot. */

/* ---- Reads ---- */

/* A pointer read from X4's memory, NULL when it does not read. */
static void *uicons_ptr(const void *at) {
    void *p = NULL;
    if (!at || !read_local(at, &p, 8)) {
        return NULL;
    }
    return p;
}
/* An MSVC std::string (buffer or pointer, size +0x10, capacity +0x18): ASCII, at most 255 bytes. */
static int uicons_std_string(const unsigned char *at, char *out, unsigned *length) {
    uint64_t size = 0, cap = 0;
    const char *data = (const char *)at;
    if (!at || !read_local(at + 0x10, &size, 8) || !read_local(at + 0x18, &cap, 8) ||
        size > UIBUILD_STRING_MAX) {
        return 0;
    }
    if (cap >= 16 && !read_local(at, &data, 8)) {
        return 0;
    }
    if (size && (!data || !read_local(data, out, (size_t)size))) {
        return 0;
    }
    out[size] = 0;
    for (uint64_t i = 0; i < size; i++) {
        if (!out[i] || (unsigned char)out[i] >= 0x80) {
            return 0;
        }
    }
    *length = (unsigned)size;
    return 1;
}
/* A macro's and a connection's names. */
static int uicons_macro_name(void *macro, char *out, unsigned *length) {
    return macro && uicons_std_string((unsigned char *)macro + UICONS_MACRO_NAME, out, length);
}
static int uicons_connection_name(void *conn, char *out, unsigned *length) {
    return conn && uicons_std_string((unsigned char *)conn + UICONS_CONNECTION_NAME, out, length);
}
/* X4's macro database by name. */
static void *uicons_macro(const char *name, unsigned length) {
    struct {
        const char *data;
        uint64_t length;
    } view = {name, length};
    void *db = uicons_ptr(X4B(pnat_base, UICONS_MACRO_DB));
    return db && length && uicons_fn.macro ? uicons_fn.macro(db, &view, 0) : NULL;
}
/* The macro definition's connection by name, as X4's plan import finds it: the lower-case name's hash
 * (64-bit, basis 0x811c9dc5, multiply by 0x1000193 then xor), a lower bound over the table sorted by that
 * hash, an equal hash. */
static uint64_t uicons_name_hash(const char *name, unsigned length) {
    uint64_t h = 0x811c9dc5ULL;
    for (unsigned i = 0; i < length; i++) {
        unsigned c = (unsigned char)name[i];
        if (c >= 'A' && c <= 'Z') {
            c += 32;
        }
        h *= 0x1000193ULL;
        h ^= (uint64_t)c;
    }
    return h;
}
static void *uicons_connection(void *macro, const char *name, unsigned length) {
    unsigned char *def = macro ? uicons_ptr((unsigned char *)macro + UICONS_MACRO_DEF) : NULL;
    if (!def || !length) {
        return NULL;
    }
    uint64_t h = uicons_name_hash(name, length);
    if (h == 0x811c9dc5ULL) {
        return NULL;
    }
    unsigned char *begin = uicons_ptr(def + UICONS_DEF_CONNECTIONS),
                  *end = uicons_ptr(def + UICONS_DEF_CONNECTIONS + 8);
    if (!begin || end < begin || (size_t)(end - begin) % UICONS_CONNECTION_SIZE) {
        return NULL;
    }
    size_t lo = 0, hi = (size_t)(end - begin) / UICONS_CONNECTION_SIZE, n = hi;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        uint64_t at = 0;
        if (!read_local(begin + mid * UICONS_CONNECTION_SIZE + UICONS_CONNECTION_HASH, &at, 8)) {
            return NULL;
        }
        if (at >= h) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }
    uint64_t at = 0;
    if (lo >= n || !read_local(begin + lo * UICONS_CONNECTION_SIZE + UICONS_CONNECTION_HASH, &at, 8) ||
        at != h) {
        return NULL;
    }
    return begin + lo * UICONS_CONNECTION_SIZE;
}
/* A sequence's entries (begin, count), NULL when it has none or they do not read. */
static void **uicons_entries(void *sequence, size_t *count) {
    void **begin = sequence ? uicons_ptr(sequence) : NULL,
         **end = sequence ? uicons_ptr((unsigned char *)sequence + 8) : NULL;
    *count = 0;
    if (!begin || end < begin) {
        return NULL;
    }
    *count = (size_t)(end - begin);
    return begin;
}
/* An entry's index in the sequence, UICONS_NONE when it is not there. */
static unsigned uicons_index_of(void **entries, size_t count, void *entry) {
    for (size_t i = 0; entry && i < count && i < UICONS_NONE; i++) {
        if (uicons_ptr(entries + i) == entry) {
            return (unsigned)i;
        }
    }
    return UICONS_NONE;
}
/* The object's own class test, by vtable slot, as the stock code asks any component it found. */
static int uicons_is(void *object, unsigned slot, unsigned kind) {
    return object && ((unsigned char (*)(void *, unsigned))(*(void ***)object)[slot])(object, kind);
}
/* A container's planned sequence, NULL none. */
static void *uicons_planned(void *container) {
    return container ? ((void *(*)(void *))(*(void ***)container)[UICONS_PLANNED_SLOT])(container) : NULL;
}
/* The fingerprint of a sequence, a station's planned one: every entry's ID, names, predecessor, transform,
 * flags. */
static uint64_t uicons_fingerprint(void *sequence) {
    if (!sequence) {
        return UICONS_BASE_NONE;
    }
    size_t count = 0;
    void **entries = uicons_entries(sequence, &count);
    uint64_t h = pstk_fnv((const unsigned char *)&count, 8, UICONS_FNV);
    for (size_t i = 0; entries && i < count; i++) {
        unsigned char *e = uicons_ptr(entries + i), raw[0x40];
        char name[UIBUILD_STRING_MAX + 1];
        unsigned n = 0;
        uint64_t id = 0;
        unsigned char flags[3] = {0};
        if (!e) {
            h = pstk_fnv((const unsigned char *)"-", 1, h);
            continue;
        }
        read_local(e + UICONS_E_ID, &id, 8);
        h = pstk_fnv((const unsigned char *)&id, 8, h);
        if (uicons_macro_name(uicons_ptr(e + UICONS_E_MACRO), name, &n)) {
            h = pstk_fnv((const unsigned char *)name, n + 1, h);
        }
        if (uicons_connection_name(uicons_ptr(e + UICONS_E_CONNECTION), name, &n)) {
            h = pstk_fnv((const unsigned char *)name, n + 1, h);
        }
        unsigned pred = uicons_index_of(entries, count, uicons_ptr(e + UICONS_E_PRED));
        h = pstk_fnv((const unsigned char *)&pred, 4, h);
        if (uicons_connection_name(uicons_ptr(e + UICONS_E_PRED_CONNECTION), name, &n)) {
            h = pstk_fnv((const unsigned char *)name, n + 1, h);
        }
        if (read_local(e + UICONS_E_TRANSFORM, raw, sizeof(raw))) {
            h = pstk_fnv(raw, sizeof(raw), h);
        }
        if (read_local(e + UICONS_E_FIXED, flags, 3)) {
            h = pstk_fnv(flags, 3, h);
        }
    }
    uint32_t bookmark = 0;
    unsigned char flag = 0;
    read_local((unsigned char *)sequence + 0x30, &bookmark, 4);
    read_local((unsigned char *)sequence + 0x34, &flag, 1);
    h = pstk_fnv((const unsigned char *)&bookmark, 4, h);
    return pstk_fnv(&flag, 1, h);
}
/* The planned sequence holds an entry with this construction ID. */
static int uicons_known_id(void *planned, uint64_t id) {
    size_t count = 0;
    void **entries = uicons_entries(planned, &count);
    for (size_t i = 0; id && entries && i < count; i++) {
        uint64_t at = 0;
        unsigned char *e = uicons_ptr(entries + i);
        if (e && read_local(e, &at, 8) && at == id) {
            return 1;
        }
    }
    return 0;
}
/* The plot's size and centre bits, through the build family's functions. */
static void uicons_plot(uint64_t container, uint32_t out[6]) {
    memset(out, 0, 24);
    if (uibuild_fn.plot_size && uibuild_fn.plot_center) {
        uibuild_fn.plot_size(out, container);
        uibuild_fn.plot_center(out + 3, container);
    }
}
