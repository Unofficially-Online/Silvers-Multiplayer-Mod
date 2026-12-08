/* Userdata view: X4's profile userdata is one table of the session; a menu's own writes stay local.
 * Each client's X4 loads its own profile's userdata, so MD and the reward cues saw different keys per client.
 * At the arming every key moves out of X4's documents into a local shadow for the menus; then only the
 * session's MD writes the documents, the same on every client, and a joiner takes the saver's documents.
 * Turn on: native_gate_userdata_view, on in every session (Windows gate); stop 147 if an entry changes.
 * History: docs/native/history/userdata.md */

/* How it works.
 *   canonical  at the arming both documents' keys move into the UI shadow: the table starts empty everywhere
 *              and holds what the session's MD writes (X4's own writes, unchanged)
 *   UI         the exports SetUserData, GetUserData and GetUserDataSigned point at jumps to the functions
 *              here: a menu's write stays on its client; a read sees the shadow first, then X4's documents
 *   join       the saver's documents ride the join package; the joiner's become exactly those before its
 *              first tick
 *   Timelines  their keys are never in the table, so X4's static reward cues see no value on any client */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in session/lua/userdata_lua.h.
 *   udv_arm()                       gate.userdata_view(1): UI thread, before the snapshot load
 *   udv_check()                     every gate tick: our three export table entries in place, else stop 147
 *   udv_restore()                   at the stop: X4's export entries back; the documents are not refilled
 *   udv_state(out, size)            gate.userdata_state: the saver's documents, for the join package
 *   udv_restore_state(text)         gate.userdata_restore: a joiner's documents become those, before its
 *                                   first tick
 *   udv_status(out, size)           gate.userdata_status: the USERDATA_VIEW row
 *   udv_get_user_data(name)         called by X4's UI through the export GetUserData: the shadow first
 *   udv_get_user_data_signed(name)  called through GetUserDataSigned: the shadow first
 *   udv_set_user_data(name, value)  called through SetUserData: into the shadow only */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_userdata_view   on (D.ON); false leaves X4's userdata per client
 *   Stop reason: UDV_STOP_REASON, an export table entry no longer ours.
 *   Status: udv_status, the USERDATA_VIEW row. */

/* ---- X4's documents and calls, and the state ---- */

#define UDV_STOP_REASON 147u /* docs/LOCKSTEP-REGISTRY.txt */
#define UDV_PROFILE 0x6cf1520u /* the profile object (pointer) */
#define UDV_DOC_A 0x178u
#define UDV_DOC_B 0x1a8u
#define UDV_LOOKUP 0x1229060u
#define UDV_SET 0x1265170u /* (document, key, const std::string *value) -> bool: X4's MD set */
#define UDV_REMOVE 0x1265360u /* (document, key): X4's MD remove */
#define UDV_EXPORT_GET 0x1ad670u
#define UDV_EXPORT_GET_SIGNED 0x1ad7e0u
#define UDV_EXPORT_SET 0x1ba0b0u
#define UDV_SHADOW 1024u
#define UDV_KEY 256u /* longest key kept (X4's longest stock key is under 64) */
#define UDV_VALUE 4096u
#define UDV_STATE_MAX 262144u
#define UDV_EXPORTS 3u
#define UDV_STUB 16u /* bytes per jump on the page */
typedef struct {
    char *key, *value;
} udv_entry_t;
typedef const char *(*udv_get_fn)(const char *);
typedef void (*udv_set_export_fn)(const char *, const char *);
typedef char (*udv_doc_set_fn)(void *, const char *, const void *);
typedef void (*udv_doc_remove_fn)(void *, const char *);
static udv_entry_t udv_shadow[UDV_SHADOW];
static unsigned udv_count;
static int udv_armed, udv_installed;
static const char *udv_why = "-";
static udv_get_fn udv_get_orig, udv_get_signed_orig;
static udv_set_export_fn udv_set_orig;
static udv_doc_set_fn udv_doc_set; /* tests substitute */
static udv_doc_remove_fn udv_doc_remove;
static unsigned char *udv_page;
static uint32_t *udv_entries[UDV_EXPORTS], udv_original[UDV_EXPORTS];
static volatile LONG64 udv_moved, udv_ui_writes, udv_ui_reads, udv_shadow_hits, udv_sim_writes, udv_full,
        udv_restored_keys, udv_restore_removed, udv_saved_keys;
static char udv_last_sim[64];
/* Keys menus write that some MD script reads (an audit of X4 9.00 with every DLC). */
static const char *const udv_sim_keys[] = {"tutorial_started_from", "timelines_player_character_macro",
                                           "timelines_hub_player_isfemale"};

static int udv_pins(void) {
    return hash_ok(X4P(UDV_LOOKUP), 415,
                   "3c4da77dcee1ec2ceae72c7a9353dee0ef8136f299692c75c6bc3d44f13b33d8") &&
           hash_ok(X4P(UDV_SET), 280, "b4c577fb51d7dd95385f9af741cccf750cc4fa499ddd9ac5d1a19f43c19d0890") &&
           hash_ok(X4P(UDV_REMOVE), 208,
                   "1ed4a3ae50af615214e7dcebed0d29884ddcfcd407c0d11230e0a4fa00ba9e23") &&
           hash_ok(X4P(UDV_EXPORT_GET), 359,
                   "bd925a2cfbd959465e8a5ebc3d9e578fa98ddf71f83fd3cea0e74e70a9d2330b") &&
           hash_ok(X4P(UDV_EXPORT_GET_SIGNED), 370,
                   "8fbd36726df2901aabb27adb11f39e6bea5b428131cfc92a12e1348d47806005") &&
           hash_ok(X4P(UDV_EXPORT_SET), 1022,
                   "2161ad8a03edd2ce7a8a1421986fb5a05932c6d509c78dc15692d759fb71e705");
}

/* ---- The shadow (UI thread) ---- */

static int udv_find(const char *key) {
    for (unsigned i = 0; i < udv_count; i++) {
        if (!strcmp(udv_shadow[i].key, key)) {
            return (int)i;
        }
    }
    return -1;
}
static const char *udv_shadow_get(const char *key) {
    if (!key) {
        return NULL;
    }
    const int i = udv_find(key);
    return i < 0 ? NULL : udv_shadow[i].value;
}
static char *udv_dup(const char *text, size_t cap) {
    size_t n = strnlen(text, cap);
    char *out = malloc(n + 1);
    if (out) {
        memcpy(out, text, n);
        out[n] = 0;
    }
    return out;
}
/* 1 kept, 0 refused (too long, full, no memory). A key already there gets the new value. */
static int udv_shadow_put(const char *key, const char *value) {
    if (!key || !value || !key[0] || strnlen(key, UDV_KEY) >= UDV_KEY ||
        strnlen(value, UDV_VALUE) >= UDV_VALUE) {
        return 0;
    }
    char *v = udv_dup(value, UDV_VALUE);
    if (!v) {
        return 0;
    }
    const int i = udv_find(key);
    if (i >= 0) {
        free(udv_shadow[i].value);
        udv_shadow[i].value = v;
        return 1;
    }
    if (udv_count >= UDV_SHADOW) {
        free(v);
        InterlockedIncrement64(&udv_full);
        return 0;
    }
    char *k = udv_dup(key, UDV_KEY);
    if (!k) {
        free(v);
        return 0;
    }
    udv_shadow[udv_count].key = k;
    udv_shadow[udv_count].value = v;
    ++udv_count;
    return 1;
}
static void udv_shadow_clear(void) {
    for (unsigned i = 0; i < udv_count; i++) {
        free(udv_shadow[i].key);
        free(udv_shadow[i].value);
    }
    udv_count = 0;
}

/* ---- The UI's exports ---- */

static const char *udv_get_user_data(const char *name) {
    InterlockedIncrement64(&udv_ui_reads);
    const char *v = udv_armed ? udv_shadow_get(name) : NULL;
    if (v) {
        InterlockedIncrement64(&udv_shadow_hits);
        return v;
    }
    return udv_get_orig(name);
}
static const char *udv_get_user_data_signed(const char *name) {
    InterlockedIncrement64(&udv_ui_reads);
    const char *v = udv_armed ? udv_shadow_get(name) : NULL;
    if (v) {
        InterlockedIncrement64(&udv_shadow_hits);
        return v;
    }
    return udv_get_signed_orig(name);
}
static void udv_set_user_data(const char *name, const char *value) {
    if (!udv_armed || !name || !value) {
        udv_set_orig(name, value);
        return;
    } /* X4's own answer to a bad call */
    InterlockedIncrement64(&udv_ui_writes);
    for (unsigned i = 0; i < sizeof(udv_sim_keys) / sizeof(udv_sim_keys[0]); i++) {
        if (!strcmp(name, udv_sim_keys[i])) {
            InterlockedIncrement64(&udv_sim_writes);
            snprintf(udv_last_sim, sizeof(udv_last_sim), "%s", name);
        }
    }
    udv_shadow_put(name, value);
}

/* ---- X4's documents ---- */

static unsigned char *udv_document(uint32_t which) {
    unsigned char *profile = NULL;
    if (!read_local(X4P(UDV_PROFILE), &profile, 8) || !profile) {
        return NULL;
    }
    return profile + which;
}
/* The children of a document: the array and the count (0 without a root). */
static size_t udv_children(unsigned char *doc, unsigned char ***items) {
    unsigned char *root = NULL, *vec, **data = NULL;
    uint64_t cap = 0, count = 0;
    *items = NULL;
    if (!doc || !read_local(doc + 0x28, &root, 8) || !root) {
        return 0;
    }
    vec = root + 0xd0;
    if (!read_local(vec + 0x20, &cap, 8) || !read_local(vec + 0x28, &count, 8) || count > 65536) {
        return 0;
    }
    if (cap == 4) {
        data = (unsigned char **)vec;
    } else if (!read_local(vec, &data, 8) || !data) {
        return 0;
    }
    *items = data;
    return (size_t)count;
}
/* A child's name and value (an MSVC std::string: its buffer inline below 16 bytes of capacity); 0 if unreadable. */
static int udv_child(unsigned char *child, const char **name, char *value, size_t cap) {
    const char *n = NULL;
    unsigned char *s = NULL;
    uint64_t size = 0, scap = 0;
    const char *data;
    value[0] = 0;
    if (!child || !read_local(child + 0x10, &n, 8) || !n) {
        return 0;
    }
    *name = n;
    if (!read_local(child + 0x18, &s, 8) || !s) {
        return 1; /* no text: '' */
    }
    if (!read_local(s + 0x10, &size, 8) || !read_local(s + 0x18, &scap, 8) || size >= cap) {
        return 0;
    }
    if (scap >= 16) {
        if (!read_local(s, &data, 8) || !data) {
            return 0;
        }
    } else {
        data = (const char *)s;
    }
    if (size && !read_local(data, value, (size_t)size)) {
        return 0;
    }
    value[size] = 0;
    return 1;
}
/* An MSVC std::string over text (X4's set copies it). */
typedef struct {
    union {
        char buf[16];
        const char *ptr;
    } u;
    uint64_t size, cap;
} udv_string_t;
static void udv_string(udv_string_t *s, const char *text) {
    const size_t n = strlen(text);
    memset(s, 0, sizeof(*s));
    s->size = n;
    if (n < 16) {
        memcpy(s->u.buf, text, n);
        s->cap = 15;
    } else {
        s->u.ptr = text;
        s->cap = n;
    }
}
/* Every key of a document into the shadow (the first one of a name wins: the shadow keeps document A's), then out of it. */
static int udv_move_document(unsigned char *doc) {
    char **keys = NULL;
    size_t nkeys = 0, cap = 0;
    unsigned char **items;
    size_t count = udv_children(doc, &items);
    char *value = malloc(UDV_VALUE);
    if (!value) {
        return 0;
    }
    for (size_t i = 0; i < count; i++) {
        unsigned char *child = NULL;
        const char *name = NULL;
        if (!read_local(items + i, &child, 8) || !udv_child(child, &name, value, UDV_VALUE)) {
            continue;
        }
        char key[UDV_KEY];
        if (strnlen(name, UDV_KEY) >= UDV_KEY) {
            continue;
        }
        snprintf(key, sizeof(key), "%s", name);
        if (udv_find(key) < 0) {
            udv_shadow_put(key, value);
        }
        if (nkeys == cap) {
            cap = cap ? cap * 2 : 32;
            char **grown = realloc(keys, cap * sizeof(*keys));
            if (!grown) {
                break;
            }
            keys = grown;
        }
        keys[nkeys++] = udv_dup(key, UDV_KEY);
    }
    free(value);
    for (size_t i = 0; i < nkeys; i++) {
        if (keys[i]) {
            udv_doc_remove(doc, keys[i]);
            InterlockedIncrement64(&udv_moved);
            free(keys[i]);
        }
    }
    free(keys);
    return 1;
}

/* ---- State for a joiner ---- */

static int udv_hex(char *out, size_t cap, const char *text, size_t *at) {
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (*at + 3 > cap) {
            return 0;
        }
        snprintf(out + *at, 3, "%02x", *p);
        *at += 2;
    }
    return 1;
}
/* "v1|a:<hex key>=<hex value>,...|b:..." of both documents; 0 when it does not fit or a document cannot be read. */
static int udv_state(char *out, size_t cap) {
    size_t at = 0;
    char *value = malloc(UDV_VALUE);
    if (!value || cap < 8) {
        free(value);
        return 0;
    }
    memcpy(out, "v1", 2);
    at = 2;
    const uint32_t docs[2] = {UDV_DOC_A, UDV_DOC_B};
    for (int d = 0; d < 2; d++) {
        if (at + 3 >= cap) {
            free(value);
            return 0;
        }
        out[at++] = '|';
        out[at++] = d ? 'b' : 'a';
        out[at++] = ':';
        unsigned char **items;
        unsigned char *doc = udv_document(docs[d]);
        size_t count = udv_children(doc, &items), kept = 0;
        for (size_t i = 0; i < count; i++) {
            unsigned char *child = NULL;
            const char *name = NULL;
            if (!read_local(items + i, &child, 8) || !udv_child(child, &name, value, UDV_VALUE)) {
                free(value);
                return 0;
            }
            if (kept && at + 1 < cap) {
                out[at++] = ',';
            }
            if (!udv_hex(out, cap, name, &at) || at + 1 >= cap) {
                free(value);
                return 0;
            }
            out[at++] = '=';
            if (!udv_hex(out, cap, value, &at)) {
                free(value);
                return 0;
            }
            ++kept;
            InterlockedIncrement64(&udv_saved_keys);
        }
    }
    free(value);
    if (at >= cap) {
        return 0;
    }
    out[at] = 0;
    return (int)at;
}
static int udv_unhex(const char *hex, size_t n, char *out, size_t cap) {
    if (n % 2 || n / 2 >= cap) {
        return 0;
    }
    for (size_t i = 0; i < n; i += 2) {
        unsigned v = 0;
        for (int j = 0; j < 2; j++) {
            const char c = hex[i + j];
            v = v * 16 + (unsigned)(c >= '0' && c <= '9'   ? c - '0'
                                    : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                                           : 99);
        }
        if (v > 255 || !v) {
            return 0;
        }
        out[i / 2] = (char)v;
    }
    out[n / 2] = 0;
    return 1;
}
/* The document becomes exactly the listed keys: every other key goes, every listed one is set. */
static int udv_apply_document(unsigned char *doc, const char *list, size_t length) {
    char key[UDV_KEY];
    char *value = malloc(UDV_VALUE);
    if (!value || !doc) {
        free(value);
        return 0;
    }
    /* first what the joiner has that the list lacks */
    for (int again = 0; again < 4096; again++) {
        unsigned char **items;
        size_t count = udv_children(doc, &items), i;
        const char *name = NULL;
        int gone = 0;
        for (i = 0; i < count; i++) {
            unsigned char *child = NULL;
            if (!read_local(items + i, &child, 8) || !udv_child(child, &name, value, UDV_VALUE)) {
                continue;
            }
            char needle[2 * UDV_KEY + 2];
            size_t at = 0;
            if (!udv_hex(needle, sizeof(needle) - 1, name, &at)) {
                continue;
            }
            needle[at] = '=';
            needle[at + 1] = 0;
            int listed = 0;
            for (const char *p = list; p < list + length;) {
                const char *end = memchr(p, ',', (size_t)(list + length - p));
                if (!end) {
                    end = list + length;
                }
                if ((size_t)(end - p) > at && !memcmp(p, needle, at + 1)) {
                    listed = 1;
                    break;
                }
                p = end + 1;
            }
            if (!listed) {
                snprintf(key, sizeof(key), "%s", name);
                udv_doc_remove(doc, key);
                InterlockedIncrement64(&udv_restore_removed);
                gone = 1;
                break;
            }
        }
        if (!gone) {
            break;
        }
    }
    for (const char *p = list; p < list + length;) {
        const char *end = memchr(p, ',', (size_t)(list + length - p));
        if (!end) {
            end = list + length;
        }
        const char *eq = memchr(p, '=', (size_t)(end - p));
        if (end > p) {
            if (!eq || !udv_unhex(p, (size_t)(eq - p), key, sizeof(key))) {
                free(value);
                return 0;
            }
            if (eq + 1 == end) {
                value[0] = 0;
            } else if (!udv_unhex(eq + 1, (size_t)(end - eq - 1), value, UDV_VALUE)) {
                free(value);
                return 0;
            }
            udv_string_t s;
            udv_string(&s, value);
            if (!udv_doc_set(doc, key, &s)) {
                free(value);
                return 0;
            }
            InterlockedIncrement64(&udv_restored_keys);
        }
        p = end + 1;
    }
    free(value);
    return 1;
}
static int udv_restore_state(const char *text) {
    if (!text || strncmp(text, "v1|a:", 5)) {
        return 0;
    }
    const char *b = strstr(text, "|b:");
    if (!b) {
        return 0;
    }
    return udv_apply_document(udv_document(UDV_DOC_A), text + 5, (size_t)(b - (text + 5))) &&
           udv_apply_document(udv_document(UDV_DOC_B), b + 3, strlen(b + 3));
}

/* ---- The export table ---- */

static const char *const udv_names[UDV_EXPORTS] = {"GetUserData", "GetUserDataSigned", "SetUserData"};
static const uint32_t udv_rvas[UDV_EXPORTS] = {UDV_EXPORT_GET, UDV_EXPORT_GET_SIGNED, UDV_EXPORT_SET};
/* An export table entry holds the running build's RVA (the loader's), not a 9.00 one: the stub's offset from the image. */
static uint32_t udv_stub_rva(unsigned i) {
    const unsigned char *stub = udv_page + i * UDV_STUB;
    return (uint32_t)(stub - image);
}
static unsigned char *udv_alloc_page(unsigned char *base, size_t size) {
    uintptr_t start = ((uintptr_t)base + size + 0xffffu) & ~(uintptr_t)0xffff;
    for (uintptr_t at = start; at + 0x1000u - (uintptr_t)base < 0xffff0000u; at += 0x10000u) {
        unsigned char *p = VirtualAlloc((void *)at, 0x1000u, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (p) {
            return p;
        }
    }
    return NULL;
}
static void udv_unpatch(void) {
    for (unsigned i = 0; i < UDV_EXPORTS; i++) {
        if (udv_entries[i] && *udv_entries[i] == udv_stub_rva(i)) {
            ux_set_entry(udv_entries[i], udv_original[i]);
        }
    }
    udv_installed = 0;
}
/* The entries of the three exports in base's export table, each holding the build's RVA of its export. */
static int udv_find_entries(unsigned char *base, size_t size) {
    uint32_t *functions, *names, count, nfunctions;
    uint16_t *ordinals;
    if (!ux_directory(base, size, &functions, &names, &ordinals, &count, &nfunctions)) {
        return 0;
    }
    for (unsigned j = 0; j < UDV_EXPORTS; j++) {
        udv_entries[j] = NULL;
    }
    for (uint32_t i = 0; i < count; i++) {
        if (names[i] >= size || ordinals[i] >= nfunctions) {
            return 0;
        }
        const char *name = (const char *)base + names[i];
        for (unsigned j = 0; j < UDV_EXPORTS; j++) {
            if (!strcmp(name, udv_names[j])) {
                udv_entries[j] = &functions[ordinals[i]];
                udv_original[j] = functions[ordinals[i]];
            }
        }
    }
    for (unsigned j = 0; j < UDV_EXPORTS; j++) {
        if (!udv_entries[j] || udv_original[j] != (uint32_t)(X4B(base, udv_rvas[j]) - base)) {
            return 0;
        }
    }
    return 1;
}

/* ---- Arm, check, restore ---- */

/* Pins and export entries checked, both documents moved into the shadow, then the entries swapped;
 * 0 and udv_why. */
static int udv_arm(void) {
    if (udv_armed) {
        return 1;
    }
    if (!image || !stats.active) {
        udv_why = "not_started";
        return 0;
    }
    if (stats.issued || boot_phase || GetCurrentThreadId() != ui_thread) {
        udv_why = "late_or_thread";
        return 0;
    }
    if (!udv_pins()) {
        udv_why = "pins";
        return 0;
    }
    if (!udv_find_entries(image, 0x6fa9000u)) {
        udv_why = "exports";
        return 0;
    }
    if (!udv_document(UDV_DOC_A)) {
        udv_why = "profile";
        return 0;
    }
    if (!udv_doc_set) {
        udv_doc_set = (udv_doc_set_fn)(void *)X4P(UDV_SET);
    }
    if (!udv_doc_remove) {
        udv_doc_remove = (udv_doc_remove_fn)(void *)X4P(UDV_REMOVE);
    }
    udv_get_orig = (udv_get_fn)(void *)X4P(UDV_EXPORT_GET);
    udv_get_signed_orig = (udv_get_fn)(void *)X4P(UDV_EXPORT_GET_SIGNED);
    udv_set_orig = (udv_set_export_fn)(void *)X4P(UDV_EXPORT_SET);
    if (!udv_page) {
        udv_page = udv_alloc_page(image, 0x6fa9000u);
    }
    DWORD old;
    if (!udv_page || !VirtualProtect(udv_page, 0x1000u, PAGE_READWRITE, &old)) {
        udv_why = "page";
        return 0;
    }
    void *targets[UDV_EXPORTS] = {(void *)udv_get_user_data, (void *)udv_get_user_data_signed,
                                  (void *)udv_set_user_data};
    memset(udv_page, 0xcc, 0x1000u);
    for (unsigned i = 0; i < UDV_EXPORTS; i++) { /* jmp qword [rip+0]; dq target */
        unsigned char *s = udv_page + i * UDV_STUB;
        s[0] = 0xff;
        s[1] = 0x25;
        memset(s + 2, 0, 4);
        memcpy(s + 6, &targets[i], 8);
    }
    if (!VirtualProtect(udv_page, 0x1000u, PAGE_EXECUTE_READ, &old)) {
        udv_why = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), udv_page, 0x1000u);
    udv_shadow_clear();
    udv_moved = 0;
    udv_move_document(udv_document(UDV_DOC_A));
    udv_move_document(udv_document(UDV_DOC_B));
    for (unsigned i = 0; i < UDV_EXPORTS; i++) {
        if (!ux_set_entry(udv_entries[i], udv_stub_rva(i))) {
            udv_installed = 1;
            udv_unpatch();
            udv_why = "patch";
            return 0;
        }
    }
    udv_installed = 1;
    udv_armed = 1;
    udv_why = "armed";
    return 1;
}
static int udv_check(void) {
    if (!udv_installed) {
        return 1;
    }
    for (unsigned i = 0; i < UDV_EXPORTS; i++) {
        if (*udv_entries[i] != udv_stub_rva(i)) {
            udv_why = "entry_changed";
            return 0;
        }
    }
    return 1;
}
static void udv_restore(void) {
    if (!udv_installed) {
        return;
    }
    udv_unpatch();
    udv_armed = 0;
    udv_why = "restored";
}

/* ---- Status ---- */

static int udv_status(char *out, size_t cap) {
    size_t a = 0, b = 0;
    unsigned char **items;
    if (udv_armed) {
        a = udv_children(udv_document(UDV_DOC_A), &items);
        b = udv_children(udv_document(UDV_DOC_B), &items);
    }
    int n = snprintf(
            out, cap,
            "armed=%d why=%s moved=%lld shadow=%u store=%zu/%zu ui_writes=%lld ui_reads=%lld shadow_hits=%lld sim_writes=%lld "
            "last_sim=%s full=%lld saved=%lld restored=%lld removed=%lld",
            udv_armed, udv_why, (long long)udv_moved, udv_count, a, b, (long long)udv_ui_writes,
            (long long)udv_ui_reads, (long long)udv_shadow_hits, (long long)udv_sim_writes,
            udv_last_sim[0] ? udv_last_sim : "-", (long long)udv_full, (long long)udv_saved_keys,
            (long long)udv_restored_keys, (long long)udv_restore_removed);
    return n > 0 && (size_t)n < cap ? n : 0;
}
