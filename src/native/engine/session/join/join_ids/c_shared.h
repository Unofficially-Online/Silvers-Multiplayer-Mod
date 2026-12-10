/* Join IDs, kept C part: X4's calls and sites, the types, and the state the load's hooks keep per thread
 * (TLS) with the switches: C-owned during the transition. Included by session/join/join_ids.h at this spot,
 * and by join_ids/rust.h. */

/* ---- X4's calls and sites ---- */
/* UniverseClass::Import: the attribute lookup right before the class switch */
#define JOIN_IDS_NODE_SITE 0x8e320fu
#define JOIN_IDS_NODE_ENTRY 0x7a9b50u
#define JOIN_IDS_NODE_THUNK 144u
#define JOIN_IDS_CONN_SITE 0x8e573bu /* a connection node's name (attribute 0xe4) */
#define JOIN_IDS_CONN_THUNK 160u
#define JOIN_IDS_MADE_SITE 0x8e5764u /* the connection's get-or-make */
#define JOIN_IDS_MADE_ENTRY 0x3d87e0u
#define JOIN_IDS_MADE_THUNK 176u
/* (node, key, fallback) -> const std::string *, the value or the fallback */
#define JOIN_IDS_ATTRIBUTE 0xccff0u
#define JOIN_IDS_KEY 0x1feu /* id */
#define JOIN_IDS_EMPTY 0x31c0f60u /* the empty string the import passes as the fallback */
/* InsertAtSlot(map, object, slot, {bucket, entry}) -> generation << 25 | slot */
#define JOIN_IDS_INSERT 0xcc500u
#define JOIN_IDS_ENSURE 0xcc670u /* EnsureFreeSlots(map) */
#define JOIN_IDS_COMPONENT_A 0x3d2431u /* AssignNewID returns here: U::Component's two constructors */
#define JOIN_IDS_COMPONENT_B 0x3d1dd1u
#define JOIN_IDS_CONNECTION 0x9972f3u /* and here: the connection 0x997210 makes at an index */
enum {
    JOIN_IDS_NONE,
    JOIN_IDS_COMPONENT,
    JOIN_IDS_CONN
};
typedef struct {
    uint64_t saved;
    unsigned kind;
} join_ids_pending_t;
typedef uint64_t (*join_ids_insert_fn)(void *map, void *object, uint32_t slot, void *ref);
typedef unsigned char (*join_ids_ensure_fn)(void *map);
typedef const void *(*join_ids_attribute_fn)(void *node, uint64_t key, const void *fallback);
typedef uint64_t (*join_ids_node_fn)(void *, uint64_t, uint64_t, uint64_t);
typedef void *(*join_ids_made_fn)(void *, void *, void *, void *);

/* ---- State (counters interlocked, on the load's threads; arm on the UI thread) ---- */

/* Per thread: the saved ID a node's import noted, and the one the next allocation places. */
static __thread join_ids_pending_t join_ids_pending;
static __thread uint64_t join_ids_placing;
static int join_ids_on; /* native_gate_join_ids */
static uint32_t join_ids_want; /* the session's next slot */
/* The replay's private list (kept C join_ids_assign_replay takes from it; join_ids_replay sets it up). */
#define JOIN_IDS_REPLAY_MAX 256u
static rid_local_t join_ids_replay_list;
