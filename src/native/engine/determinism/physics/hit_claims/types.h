/* Hit claims, part: the module's types and constants; it defines no variable and no function.
 * Included first by hit_claims.h. */

/* ---- The input container ---- */

#define INPUT_MUX_TAG 0x4du
#define INPUT_MUX_VERSION 1u
#define INPUT_MUX_MAX 240u
#define INPUT_KIND_PILOT 0x01u
#define INPUT_KIND_CHAT 0x43u /* chat parts (tools/dev/native_gate_chat_core.lua), presentation only */
#define INPUT_CHAT_VERSION 1u
#define INPUT_KIND_HITS 0x48u
#define INPUT_KIND_JOIN 0x4au /* hot join records (session/join/join.h, tools/dev/native_gate_join.py) */
#define INPUT_JOIN_VERSION 1u
/* the periodic save report (tools/dev/native_gate_probe.lua) */
#define INPUT_KIND_SAVE 0x56u
#define INPUT_SAVE_VERSION 1u
#define INPUT_SAVE_BYTES 9u
#define INPUT_KIND_NAVMESH 0x4eu
#define INPUT_NAVMESH_BYTES 4u
#define INPUT_KIND_OCTREE 0x4fu
#define INPUT_OCTREE_BYTES 20u
#define INPUT_KIND_ORDERS 0x50u
#define INPUT_KIND_STOCK 0x53u
#define INPUT_STOCK_VERSION 5u /* players/input/pilot_stock.h PSTK_VERSION */
#define INPUT_KIND_UI 0x55u
#define INPUT_UI_VERSION 1u
#define INPUT_KIND_FFI 0x58u /* relayed UI FFI calls (presentation/ui/replay/ui_exports.h) */
#define INPUT_FFI_VERSION 1u
#define INPUT_KIND_HYBRID 0x59u
#define INPUT_HYBRID_VERSION 1u
/* the sectors a player's map shows (tools/dev/native_gate_map_fresh_core.lua) */
#define INPUT_KIND_IDS 0x49u
#define INPUT_IDS_VERSION 1u
#define INPUT_IDS_OK(p, n) \
    ((n) >= 22u && ((n) - 8u) % 14u == 0 && (p)[0] == INPUT_IDS_VERSION && (p)[7] == ((n) - 8u) / 14u)
#define INPUT_KIND_MAPVIEW 0x5au
#define INPUT_MAPVIEW_VERSION 1u
#define INPUT_MAPVIEW_OP 6u
#define INPUT_MAPVIEW_MAX 25u
#define INPUT_MAPVIEW_OK(p, n)                                                                   \
    ((n) > INPUT_MAPVIEW_OP && (n) <= INPUT_MAPVIEW_MAX && ((n) - 1u) % INPUT_MAPVIEW_OP == 0 && \
     (p)[0] == INPUT_MAPVIEW_VERSION)
typedef struct {
    const unsigned char *pilot, *hits, *orders, *octree, *stock, *ui, *ffi, *hybrid, *join, *chat, *navmesh,
            *save, *mapview, *ids;
    unsigned pilot_len, hits_len, orders_len, octree_len, stock_len, ui_len, ffi_len, hybrid_len, join_len,
            chat_len, navmesh_len, save_len, mapview_len, ids_len;
} input_sections;

/* ---- Hit claims ---- */

#define HIT_CLAIM_BYTES 26u
#define HIT_CLAIM_VERSION 1u
#define HIT_CLAIMS_MAX 8u
#define HIT_INCOMING 1u
#define HIT_OUTGOING 2u
#define HIT_WINDOW 8u
#define HIT_RING 64u
#define HIT_SLOTS 8u
#define HIT_STAGED_MAX 64u
#define HIT_CONSUMED_CAP 4096u
#define HIT_POINT_UNIT_MM 125
#define HIT_TOLERANCE_MM 10000 /* 10 m: prediction error plus shape extent */
#define HIT_POINT_MARGIN_MM 5000
#define HIT_DEFER_TICKS 4u /* plus the lookahead k: the wait of a deferred shooter claim */
/* hit_staged.claim.flags only (the wire byte stays 0): a deferred shooter claim */
#define HIT_STAGED_DEFERRED 0x100u
#define HIT_DOMAIN 0x484954434c4d3156ULL /* "HITCLM1V" */
#define HIT_PROJECTILE_DOMAIN 0x50524f4a4b455931ULL

enum {
    HIT_POLICY_SHOOTER = 1,
    HIT_POLICY_VICTIM,
    HIT_POLICY_FIRST
};
enum {
    HIT_ACCEPTED,
    HIT_REFUSED_LATE,
    HIT_REFUSED_FAR,
    HIT_REFUSED_PROJECTILE,
    HIT_REFUSED_CONSUMED,
    HIT_REFUSED_TARGET,
    HIT_REFUSED_OWNER,
    HIT_REFUSED_SELF,
    HIT_REFUSED_POINT,
    HIT_REFUSED_DISTANCE,
    HIT_REFUSED_PVP,
    HIT_REFUSED_APPLY,
    HIT_DEFERRED,
    HIT_RESULTS
};
typedef struct {
    unsigned kind, flags;
    uint16_t observe16;
    uint64_t projectile, target;
    int16_t point[3];
} hit_claim;
typedef struct {
    hit_claim claim;
    uint64_t observe, apply;
    unsigned slot, index;
} hit_staged;
/* The simulated state a claim is validated against (hit_native's world callbacks). */
typedef struct {
    uint64_t shooter;
    int64_t position[3], velocity[3];
} hit_projectile; /* mm and mm per tick */
typedef struct {
    int64_t position[3], velocity[3], radius;
    int32_t rows[9];
} hit_target; /* rows Q30, local axes in parent */
typedef struct {
    void *context;
    int (*projectile)(void *context, uint64_t key,
                      hit_projectile *out); /* 1: exists and not yet resolved natively */
    int (*target)(void *context, uint64_t id, hit_target *out); /* 1: exists and operational */
    uint64_t (*slot_ship)(void *context, unsigned slot); /* predicted slot ship identity, 0 none */
    int (*apply)(void *context, const hit_staged *claim,
                 const int64_t world_mm[3]); /* native hit; 1 applied */
} hit_world;
typedef struct {
    uint64_t projectile, target, receipt;
    unsigned slot, index, result;
} hit_outcome;
