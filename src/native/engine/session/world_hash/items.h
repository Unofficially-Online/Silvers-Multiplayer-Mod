/* World census part: the item table, its state, the navigation pins, the watches, the hash helpers. Included
 * by session/world_hash.h only. */

/* Optional created identities (determinism/creation/world_created.h, default off): their
 * rows follow every saved row (high bit set) and references resolve to them. */
static uint64_t world_identity_portable(uint64_t runtime);
static int created_enabled(void);
/* session/join/join.h: a hot joiner's rows of the session's gone objects; the created objects whose row the
 * session held at T. */
static uint32_t join_gone_keys(const uint64_t **keys);
static uint32_t join_row_keys(const uint64_t **keys);
static uint64_t created_runtime_of(uint64_t id); /* determinism/creation/world_created.h */
/* A joiner's GONE rows taken, and those it has rows of itself. */
static unsigned world_hash_gone_added, world_hash_gone_dupes;
#define WORLD_HASH_CREATED_MAX 524288u /* CREATED_LIVE */
#define WORLD_HASH_DOMAINS 4u
#define WORLD_HASH_PAGE 12u
#define WORLD_TIMING_BYTES 96u
typedef struct {
    uint64_t runtime, saved, parent;
    unsigned type, flags;
    unsigned ctl; /* its movement controller's vtable RVA (+0x200; 0 none): the full record's k file */
    unsigned char hash[WORLD_HASH_DOMAINS][32];
    unsigned char timing[WORLD_TIMING_BYTES], timing_length;
    unsigned char nav_raw[WORLD_NAV_RAW_BYTES], nav_raw_length;
} world_hash_item;
typedef struct {
    unsigned char data[1024];
    unsigned length;
} world_hash_data;
#define WORLD_HASH_WATCH_MAX 64u
typedef struct {
    uint64_t saved, runtime;
    void *object;
    world_hash_data data[WORLD_HASH_DOMAINS];
} world_hash_watch;
static world_hash_watch world_hash_watches[WORLD_HASH_WATCH_MAX];
static unsigned world_hash_watch_count;
typedef struct {
    uintptr_t vtable;
    unsigned flags;
} world_class_cache;
/* Every capture read goes through world_hash_reader: the guarded copy (sample_read) by default, fast enough
 * for some ten reads of each object. Tests compare it with read_local. */
static int (*world_hash_reader)(const void *, void *, size_t) = sample_read;
static world_hash_item *world_hash_items, *world_hash_created;
static unsigned *world_hash_changed;
static unsigned world_hash_count, world_hash_created_count, world_hash_changes, world_hash_alive,
        world_hash_class_unknown;
static unsigned world_hash_motion_unknown, world_hash_parent_unknown;
static uint64_t world_hash_tick, world_hash_scans, world_hash_failures;
static uint64_t world_hash_failure_id;
static unsigned world_hash_schema = 1;
static const char *world_hash_stage = "not_started";
static world_class_cache world_classes[512];
static unsigned world_class_count;
/* Optional per-item observer of a capture (read-only; NULL by default): the motion watch's zone membership
 * (diagnostics/watches/motion_watch.h) sees every recorded item with its live object, in key order. */
static void (*world_hash_member_note)(uint64_t tick, const world_hash_item *item, unsigned char *object);
/* Optional per-item observer after the item's domain hashes are final (read-only; NULL by default): the
 * hybrid sectors' census split (determinism/attention/hybrid.h) sorts each item into the outside or inside
 * roots. */
static void (*world_hash_after_item)(uint64_t tick, const world_hash_item *item, unsigned char *object);
static char world_hash_summary[768], world_hash_state[384];
static BCRYPT_ALG_HANDLE world_sha_algorithm;
static BCRYPT_HASH_HANDLE world_sha_row, world_sha_roots[WORLD_HASH_DOMAINS];

/* The native bank number can differ after a different number of load/menu
 * swaps. Record it without changing either selector or any controller cursor. */
typedef struct {
    uint32_t read, write;
} world_bank_phase;
static world_bank_phase world_banks_before, world_banks_after;
static int world_banks_read(world_bank_phase *phase) {
    return world_hash_reader(X4P(0x38f4ee4), &phase->read, 4) &&
           world_hash_reader(X4P(0x2f4b6f4), &phase->write, 4) && phase->read <= 1 && phase->write <= 1 &&
           phase->read + phase->write == 1;
}

typedef struct {
    unsigned rva, length;
    const char *sha;
} world_nav_pin;
static int world_nav_live_prefixes(void);
static const world_nav_pin world_nav_pins[] = {
        {0xea2a20u, 537u, "d301bea94b279ddce92ced403bafdd17a90ed2eb83c5cc5944cf2ae600fc4a4f"},
        {0xea35e0u, 1319u, "55ee34c5ef450f0f308b7c55a920eb84e65c03d6c5f8c84b0079d914eaec691c"},
        {0xea4e90u, 925u, "866c1a72a063e9f56e225683d74d234b724b7e3c696bbb1bcc4e8b90282d4f50"},
        {0xea4a00u, 375u, "c55b28f9e7b1f10a740d2436077b498e29a6940031da6d5d0c04afeeb8fba117"},
        /* Existing Transition/creation hooks own only the first eight bytes.
         * world_nav_live_prefixes verifies original or exact resident thunk forms. */
        {0xea4c08u, 646u, "3bb6417ac6b4c5a53fb99185b685b514f7d431f64ea1bacfd035c9957e6e9ea7"},
        {0xeac530u, 582u, "7b02058e82f6d8acf92e189f5982eae449af06dc045fcb41be1d182ea374267c"},
        {0xeac380u, 421u, "f2175c1111b65cb926d637d544d2ab5b3c20626de01588df983387c797935865"},
        {0xe85368u, 1360u, "4ffffa48ec9049508f62919f72914d5c88149a1e4a1f291a3b9fd0433a2e2e32"},
        {0xe8f250u, 10613u, "ae0d8b729a39a75f83b1c3d783585f587de1cc2e5eff846620f2f0c482504f52"},
        {0xeac170u, 123u, "8487d9a8922f92b790f68759933ac3011a10746f828a634ffc5fcb68ab24bd36"}};
/* The travel snapshot rewrites one displacement byte inside Agent_UpdatePathing;
 * pin the native layout with the original byte substituted, as world trace does. */
static int tsnap_unpatched_hash(unsigned rva, ULONG length, const char *expected);
static int world_nav_layout_pins(void) {
    if (!world_nav_live_prefixes()) {
        return 0;
    }
    for (unsigned i = 0; i < sizeof(world_nav_pins) / sizeof(*world_nav_pins); i++) {
        if (!tsnap_unpatched_hash(world_nav_pins[i].rva, world_nav_pins[i].length, world_nav_pins[i].sha)) {
            return 0;
        }
    }
    return 1;
}

static int world_hash_watch_add(const char *text, size_t length) {
    if (!text || length != 16 || world_hash_scans || world_hash_watch_count == WORLD_HASH_WATCH_MAX) {
        return 0;
    }
    uint64_t saved = 0;
    for (size_t i = 0; i < length; i++) {
        unsigned digit = (unsigned)(text[i] >= '0' && text[i] <= '9'   ? text[i] - '0'
                                    : text[i] >= 'a' && text[i] <= 'f' ? text[i] - 'a' + 10
                                                                       : 16);
        if (digit > 15) {
            return 0;
        }
        saved = (saved << 4) | digit;
    }
    if (!saved) {
        return 0;
    }
    unsigned pos = 0;
    while (pos < world_hash_watch_count && world_hash_watches[pos].saved < saved) {
        ++pos;
    }
    if (pos < world_hash_watch_count && world_hash_watches[pos].saved == saved) {
        return 0;
    }
    memmove(world_hash_watches + pos + 1, world_hash_watches + pos,
            (world_hash_watch_count - pos) * sizeof(*world_hash_watches));
    memset(world_hash_watches + pos, 0, sizeof(*world_hash_watches));
    world_hash_watches[pos].saved = saved;
    ++world_hash_watch_count;
    return 1;
}

static int world_hash_add(world_hash_data *b, const void *data, unsigned length) {
    if (length > sizeof(b->data) - b->length) {
        return 0;
    }
    memcpy(b->data + b->length, data, length);
    b->length += length;
    return 1;
}
static int world_hash_read(world_hash_data *b, const void *source, unsigned length) {
    if (length > sizeof(b->data) - b->length || !world_hash_reader(source, b->data + b->length, length)) {
        return 0;
    }
    b->length += length;
    return 1;
}
