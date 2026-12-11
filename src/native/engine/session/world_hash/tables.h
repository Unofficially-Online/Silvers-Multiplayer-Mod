/* World census part, kept C: the item tables, the SHA-256 handles, the reader, the summary texts and the
 * navigation pins, with the neighbours' calls they need. Included by session/world_hash.h and (Rust build)
 * session/world_hash/c_kept.h. */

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
/* Every capture read goes through world_hash_reader: the guarded copy (sample_read) by default, fast enough
 * for some ten reads of each object. Tests compare it with read_local. */
static int (*world_hash_reader)(const void *, void *, size_t) = sample_read;
static world_hash_item *world_hash_items, *world_hash_created;
static unsigned *world_hash_changed;
static BCRYPT_ALG_HANDLE world_sha_algorithm;
static BCRYPT_HASH_HANDLE world_sha_row, world_sha_roots[WORLD_HASH_DOMAINS];
/* the Rust state's name for the first root (c_kept.h; type checks) */
#define world_sha_root0 (world_sha_roots[0])
static char world_hash_summary[768], world_hash_state[384];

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
 * pin the native layout with the original byte substituted. */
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
