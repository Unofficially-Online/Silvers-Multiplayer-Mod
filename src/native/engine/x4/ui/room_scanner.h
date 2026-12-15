/* The room scanner's methods, listener table and visible room vector.
 * The zone pass supplies the source tree and runtime ID readers. */
#define PHR_ADD 0xad8a20u                /* a room scanner: add one room (scanner, room, -, time) */
#define PHR_ON_ADDED 0xad8c00u /* its slot 440: PlayerVisibleRoomAdded (listener, sender, time, room) */
#define PHR_ON_REMOVED 0xad8c10u /* its slot 441: PlayerVisibleRoomRemoved (listener, sender, time, room) */
#define PHR_START 0xad83f0u /* its slot 569: the start */
#define PHR_COLLECT 0x772190u /* the rooms that go with a room: (room, vector *out, 1) */
#define PHR_FREE 0x174f310u /* the vector's storage back (operator delete, sized) */
#define PHR_ADDED_SLOT 440u
#define PHR_REMOVED_SLOT 441u
#define PHR_START_SLOT 569u
#define PHR_STARTED 0x18u /* a scanner: its start ran */
#define PHR_ROOM_CLASS X4_CLASS_ID_ROOM
#define PHR_LISTENERS X4_OFF_EVENT_SOURCE_LISTENERS
#define PHR_ENTRY_SIZE 0x28u
#define PHR_ENTERED 0xb1 /* entity entered: a scanner that listens on a room for it holds that room */
static const struct {
    unsigned rva, size;
    const char *sha;
} phr_pin_table[] = {
        {PHR_ADD, 0x1a4u, "958c184f0146c0d5484a41de097eb318a15fc41648af9b0c2139dac98cec7d2f"},
        {PHR_ON_ADDED, 0x8u, "5722a2ad9a4931ca4e94af3c3cb0764e2bc64b7b3dfa3fa56b729a67874b487f"},
        {PHR_ON_REMOVED, 0x64u, "25f849a3bc6ace8f653c5ef94115ae5e264658de228cdeba3c69619b4cabb86b"},
        {PHR_COLLECT, 0x1f6u, "40406414dd8e6b06a5934d526424db15c6613b1d89127b8341c19c38c418954d"},
        {PHR_FREE, 0x5u, "2bfe6841644386f7ccbe96cec53800ac8bd03bbe22208861b894f64db857be9c"}};
#define PHR_PIN_COUNT (sizeof(phr_pin_table) / sizeof(*phr_pin_table))
static const uint32_t phr_vtables[] = {0x2be8f70u, 0x2bed820u, 0x2be47b8u};
#define PHR_VTABLES (sizeof(phr_vtables) / sizeof(*phr_vtables))
typedef struct {
    void **begin, **end, **capacity;
} phr_vector;
typedef void (*phr_room_fn)(void *listener, void *sender, double time, void *room);
typedef void (*phr_collect_fn)(void *room, phr_vector *out, int flag);
typedef void (*phr_free_fn)(void *storage, size_t bytes);
static const void *phr_vt[PHR_VTABLES]; /* the running image's vtables (a test's) */
static phr_room_fn phr_added, phr_removed;
static phr_collect_fn phr_collect;
static phr_free_fn phr_free;
static int phr_bind_scanners(void) {
    for (unsigned i = 0; i < PHR_PIN_COUNT; i++) {
        if (!hash_ok(X4P(phr_pin_table[i].rva), phr_pin_table[i].size, phr_pin_table[i].sha)) {
            pin_failed_rva = phr_pin_table[i].rva;
            return 0;
        }
    }
    for (unsigned i = 0; i < PHR_VTABLES; i++) {
        void *const *vtable = (void *const *)(X4P(phr_vtables[i]));
        if (vtable[PHR_ADDED_SLOT] != (void *)(X4P(PHR_ON_ADDED)) ||
            vtable[PHR_REMOVED_SLOT] != (void *)(X4P(PHR_ON_REMOVED)) ||
            vtable[PHR_START_SLOT] != (void *)(X4P(PHR_START))) {
            pin_failed_rva = phr_vtables[i];
            return 0;
        }
        phr_vt[i] = vtable;
    }
    phr_added = (phr_room_fn)(X4P(PHR_ON_ADDED));
    phr_removed = (phr_room_fn)(X4P(PHR_ON_REMOVED));
    phr_collect = (phr_collect_fn)(X4P(PHR_COLLECT));
    phr_free = (phr_free_fn)(X4P(PHR_FREE));
    return 1;
}
static int phr_is_scanner(const unsigned char *source) {
    const void *vtable = NULL;
    if (!source || !read_local(source, &vtable, 8) || !vtable) {
        return 0;
    }
    for (unsigned i = 0; i < PHR_VTABLES; i++) {
        if (phr_vt[i] && vtable == phr_vt[i]) {
            return 1;
        }
    }
    return 0;
}
/* X4's start walk: the first room among p and its parents; NULL none or unreadable. */
static unsigned char *phr_room_of(unsigned char *p) {
    for (unsigned depth = 0; p && depth < PHZ_DEPTH; depth++) {
        if (phz_is(p, PHR_ROOM_CLASS)) {
            return p;
        }
        if (!read_local(p + PHZ_PARENT, &p, 8)) {
            return NULL;
        }
    }
    return NULL;
}
/* Does `scanner` listen on `room` for entity entered (X4's add left it there)? -1 unreadable. */
static int phr_listens(const unsigned char *room, const unsigned char *scanner) {
    unsigned char *table = NULL, *begin = NULL, *end = NULL;
    if (!room || !read_local(room + PHR_LISTENERS, &table, 8)) {
        return -1;
    }
    if (!table) {
        return 0;
    }
    if (!read_local(table, &begin, 8) || !read_local(table + 8, &end, 8) || end < begin ||
        (size_t)(end - begin) > PHR_ENTRY_SIZE * 1024u) {
        return -1;
    }
    for (unsigned char *entry = begin; entry < end; entry += PHR_ENTRY_SIZE) {
        int32_t type = 0;
        unsigned char **from = NULL, **to = NULL;
        if (!read_local(entry, &type, 4)) {
            return -1;
        }
        if (type != PHR_ENTERED) {
            continue;
        }
        if (!read_local(entry + 8, &from, 8) || !read_local(entry + 16, &to, 8) || to < from ||
            (size_t)(to - from) > 4096u) {
            return -1;
        }
        for (unsigned char **at = from; at < to; at++) {
            unsigned char *who = NULL;
            if (!read_local(at, &who, 8)) {
                return -1;
            }
            if (who == scanner) {
                return 1;
            }
        }
        return 0;
    }
    return 0;
}
/* The started room scanners of the manager (at most `capacity`); the count found, -1 unreadable. */
static int phr_scanners(unsigned char *manager, unsigned char **out, unsigned capacity) {
    unsigned char *node = NULL;
    unsigned count = 0;
    if (!read_local(manager + PHZ_MAP_FIRST, &node, 8)) {
        return -1;
    }
    for (unsigned n = 0; node && node != manager + PHZ_MAP_HEADER; n++) {
        unsigned char *begin = NULL, *end = NULL;
        if (n >= PHZ_NODES || !read_local(node + PHZ_NODE_BEGIN, &begin, 8) ||
            !read_local(node + PHZ_NODE_END, &end, 8) || end < begin || (size_t)(end - begin) > 8u * 4096u) {
            return -1;
        }
        for (unsigned char *at = begin; at < end; at += 8) {
            unsigned char *source = NULL, started = 0;
            if (!read_local(at, &source, 8) || !phr_is_scanner(source) ||
                !read_local(source + PHR_STARTED, &started, 1) || !started) {
                continue;
            }
            if (count < capacity) {
                out[count++] = source;
            }
        }
        node = phz_next(node);
    }
    return (int)count;
}
static double phr_time(void) {
    double now = 0;
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    if (slots && slots[0]) {
        memcpy(&now, (unsigned char *)slots[0] + 0x300, 8); /* the thread's time, as X4's start passes it */
    }
    return now;
}
/* The aligned vector's allocation starts at the pointer just before its data. */
static int phr_rooms(unsigned char *room, unsigned char **out, unsigned capacity) {
    phr_vector v;
    unsigned count = 0;
    int fault = 0;
    memset(&v, 0, sizeof(v));
    __try {
        phr_collect(room, &v, 1);
        for (void **at = v.begin; at && at < v.end; at++) {
            if (*at && count < capacity) {
                out[count++] = (unsigned char *)*at;
            }
        }
        if (v.begin) {
            size_t bytes = (size_t)((unsigned char *)v.capacity - (unsigned char *)v.begin) & ~(size_t)7;
            void *storage = v.begin;
            if (bytes >= 0x1000u) {
                bytes += 0x27u;
                storage = ((void **)v.begin)[-1];
            }
            phr_free(storage, bytes);
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    return fault ? -1 : (int)count;
}
static int phr_call(phr_room_fn fn, unsigned char *scanner, unsigned char *player, double time,
                    unsigned char *room) {
    int fault = 0;
    uint64_t word = 0, *rng = pres_rng_hold(&word);
    __try {
        fn(scanner, player, time, room);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    pres_rng_back(rng, word);
    return !fault;
}
