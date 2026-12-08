/* Join part: the stop reason, section kinds, package versions, the records of versions 1 to 12.
 * Included by session/join/join.h only. */

/* ---- The stop reason, X4's globals and offsets ---- */

#define JOIN_STOP_REASON 200u
#define JOIN_AI_DIRECTOR 0x6cf15f0u
#define JOIN_MD_SCHEDULER 0x6cf1828u
#define JOIN_MD_SEQ 0x38f52a4u
#define JOIN_TREE_INSERT 0x10c85d0u
#define JOIN_TREE_ERASE 0xb4b810u
#define JOIN_CTX_VTABLE 0x2c6a270u
#define JOIN_SAVE 0x9f0dd0u
#define JOIN_SAVE_POSSIBLE 0x9f2510u
#define JOIN_SAVE_GAME 0x3d196f0u
#define JOIN_SAVE_COUNTDOWN 0x3d198a8u
#define JOIN_SAVE_MODIFIED 0x31c20c7u
/* X4's compresssaves byte: the join save runs with it 0 and the writer thread compresses (join_save_gzip). */
#define JOIN_SAVE_COMPRESS 0x2f4b9bdu
#define JOIN_CTX_LIST 0x6cf2808u /* AI::g_AIScriptContextList: its first context */
#define JOIN_CTX_TAIL 0x6cf2de0u /* its last context */
#define JOIN_CTX_PREV 0xb0u
#define JOIN_CTX_NEXT 0xb8u
#define JOIN_CUE_VTABLE CUE_PATH_VT /* MD::Cue's vtable */
#define JOIN_DIR_TREE 0x1c0u
#define JOIN_TREE_ROOT 0x08u
#define JOIN_TREE_FIRST 0x20u
#define JOIN_TREE_SIZE 0x28u
#define JOIN_DIR_VEC 0x200u
#define JOIN_DIR_VEC_INDEX 0x230u
#define JOIN_NODE_KEY 0x20u
#define JOIN_NODE_CTX 0x28u
#define JOIN_CTX_SCRIPT 0xd8u
#define JOIN_CTX_ENTITY 0x120u
#define JOIN_CTX_MASK 0x188u
#define JOIN_CTX_REASON 0x18cu
#define JOIN_CTX_DUE 0x190u
#define JOIN_CTX_NODE 0x1a8u
#define JOIN_CTX_VEC 0x1b0u
#define JOIN_MD_HEAP 0x40u
#define JOIN_MD_RELEASE 0x58u
#define JOIN_MD_QUEUED 0xa0u
/* A static cue's path fields are determinism/scripts/md/cue_name.h's. */
#define JOIN_CUE_NAME CUE_PATH_NAME /* a static cue's own name */
#define JOIN_CUE_SCRIPT CUE_PATH_SCRIPT /* a static cue's MD script, 0 in an instance */
#define JOIN_SCRIPT_NAME CUE_PATH_SCRIPT_NAME /* the MD script's name */
#define JOIN_CUE_PARENT CUE_PATH_PARENT
#define JOIN_CUE_DEF CUE_PATH_DEF
#define JOIN_CUE_CREATOR 0x168u
#define JOIN_CUE_ROOT 0x170u
#define JOIN_CUE_STATE 0x180u
#define JOIN_CUE_CHILDREN CUE_PATH_SLOTS
#define JOIN_CUE_INSTANCES 0x1a8u /* the root instances this cue created, in saved order */
#define JOIN_CUE_ACTIVATION 0x1f8u
/* Parents from a nested cue up to its root instance, from a static cue up to its root. */
#define JOIN_CUE_DEPTH 64u
#define JOIN_CUE_CREATORS 8u /* creators from a root instance up to a static cue */
#define JOIN_CUE_LIST_MAX 1000000u
#define JOIN_MAX_RECORDS 4000000u
#define JOIN_IDMAP_BITS 21u

/* ---- Section kinds and package versions ---- */

enum {
    JOIN_SEC_GATE = 1,
    JOIN_SEC_IDS,
    JOIN_SEC_WAKE,
    JOIN_SEC_WAKEVEC,
    JOIN_SEC_MDHEAP,
    JOIN_SEC_MODULES,
    JOIN_SEC_CTX,
    JOIN_SEC_LUA,
    JOIN_SEC_HEALTH,
    JOIN_SEC_POSE,
    JOIN_SEC_SHIELD,
    JOIN_SEC_NAV,
    JOIN_SEC_ATTN,
    JOIN_SEC_KEYS,
    JOIN_SEC_PATH,
    JOIN_SEC_REGION,
    JOIN_SEC_FLIGHT,
    JOIN_SEC_SPLINE,
    JOIN_SEC_AGENT,
    JOIN_SEC_ROUTE,
    JOIN_SEC_PARAM,
    JOIN_SEC_DOCK,
    JOIN_SEC_STEER,
    JOIN_SEC_STEERPT,
    JOIN_SEC_SOLVER,
    JOIN_SEC_BULLET,
    JOIN_SEC_GRAV,
    JOIN_SEC_GRAVC,
    JOIN_SEC_GRAVS,
    JOIN_SEC_SPLM,
    JOIN_SEC_SPLME,
    JOIN_SEC_SPLMSEG,
    JOIN_SEC_GRAVN,
    JOIN_SEC_GRAVP,
    JOIN_SEC_GRAVQ,
    JOIN_SEC_JOBE,
    JOIN_SEC_EVQT,
    JOIN_SEC_GRAVD,
    JOIN_SEC_VIEWK,
    JOIN_SEC_VIEWKC,
    JOIN_SEC_VIEWF,
    JOIN_SEC_VIEWP,
    JOIN_SEC_SHOOT,
    JOIN_SEC_ATTK,
    JOIN_SEC_LIVEF,
    JOIN_SEC_SPEC,
    JOIN_SEC_NAVC,
    JOIN_SEC_JOBS,
    JOIN_SEC_GONE,
    JOIN_SEC_BODY,
    JOIN_SEC_BUPD,
    JOIN_SEC_LDC,
    JOIN_SEC_NAVT,
    JOIN_SEC_NMESH,
    JOIN_SEC_NOCT,
    JOIN_SEC_AGTT,
    JOIN_SEC_AGCB,
    JOIN_SEC_PBNK,
    JOIN_SEC_PEND,
    JOIN_SEC_GRAVB,
    JOIN_SEC_VIEWL,
    JOIN_SEC_IKV,
    JOIN_SEC_RCNT,
    JOIN_SEC_ECOS,
    JOIN_SEC_SHPW,
    JOIN_SEC_TRDN,
    JOIN_SEC_NPCA,
    JOIN_SEC_JOBG,
    JOIN_SEC_CODE,
    JOIN_SEC_ENGR,
    JOIN_SEC_SHGR,
    JOIN_SEC_BNDS,
    JOIN_SEC_OMGS,
    JOIN_SEC_RESV,
    JOIN_SEC_PCSV,
    JOIN_SEC_CONN,
    JOIN_SEC_WARP,
    JOIN_SEC_ARES,
    JOIN_SEC_LSTN,
    JOIN_SEC_UNDK,
    JOIN_SEC_SRCS,
    JOIN_SEC_FOBJ,
    JOIN_SEC_CUEI,
    JOIN_SEC_ANIS,
    JOIN_SEC_ANIL,
    JOIN_SEC_ZREF,
    JOIN_SEC_SREF,
    JOIN_SEC_PMOD,
    JOIN_SEC_NEED,
    JOIN_SEC_ACCT,
    JOIN_SEC_KIDS,
    JOIN_SEC_DOOR,
    JOIN_SEC_DRON,
    JOIN_SEC_REFP,
    JOIN_SEC_SPWN,
    JOIN_SEC_DKEY,
    JOIN_SEC_DEFR,
    JOIN_SEC_BCLK,
    JOIN_SEC_HWCF,
    JOIN_SEC_TURT,
    JOIN_SEC_SMOV,
    JOIN_SEC_BAYF
};
/* Package versions: each version added sections (docs/native/history/join.md). An older package is still
 * read; a strict joiner refuses it (package_v1 .. package_v11). */
#define JOIN_PACKAGE_VERSION 13u
#define JOIN_SECTIONS(version) \
    ((version) >= 13   ? 102u  \
     : (version) >= 12 ? 35u   \
     : (version) >= 11 ? 29u   \
     : (version) >= 10 ? 26u   \
     : (version) >= 9  ? 24u   \
     : (version) >= 8  ? 22u   \
     : (version) >= 7  ? 20u   \
     : (version) >= 6  ? 19u   \
     : (version) >= 5  ? 18u   \
     : (version) >= 4  ? 16u   \
     : (version) >= 3  ? 14u   \
     : (version) >= 2  ? 10u   \
                       : 8u)

/* ---- Refusal reasons, states, modes ---- */

/* FAILED and ABORT reasons, shared with native_gate_join.py REASONS and native_gate_join_core.lua. */
enum {
    JOIN_WHY_NONE,
    JOIN_WHY_NOT_ARMED,
    JOIN_WHY_NOT_POSSIBLE,
    JOIN_WHY_SAVE_FAILED,
    JOIN_WHY_FILE_MISSING,
    JOIN_WHY_CAPTURE,
    JOIN_WHY_UNSUPPORTED,
    JOIN_WHY_PACKAGE_WRITE,
    JOIN_WHY_BUSY,
    JOIN_WHY_TIMEOUT,
    JOIN_WHY_MISMATCH
};
/* JOIN_WRITING: saved and captured; the package is written and hashed on a worker thread while the session
 * steps on. join_writer_poll turns it into DONE or FAILED at a later step boundary. */
enum {
    JOIN_IDLE,
    JOIN_ARMED,
    JOIN_DONE,
    JOIN_FAILED,
    JOIN_WRITING
};
enum {
    JOIN_STRICT = 0,
    JOIN_REPORT = 1
};

/* ---- Version 1: contexts, timed wakes, wake vectors, MD heap, identities ---- */

typedef struct {
    uint64_t owner, script;
    uint32_t klass, version;
} join_ctx_rec;
typedef struct {
    uint64_t owner, script, due;
    uint32_t klass, version, reason, flags;
} join_wake_rec;
typedef struct {
    uint64_t owner, script;
    uint32_t klass, version, vector, position, mask, pad;
} join_vec_rec;
typedef struct {
    uint64_t name, root, time, activation;
    uint32_t seq, kind, ordinal, state;
} join_md_rec;
typedef struct {
    uint64_t runtime, portable;
    uint32_t klass, pad;
} join_id_rec;

/* ---- Version 2: HEALTH, POSE (session/join/join_world.h) ---- */

/* A destructible's hull and its shield group's value and changed time; a pure-transform controller's pose
 * lanes. Sorted by portable ID. */
typedef struct {
    uint64_t portable, hull, value, changed, maximum;
    uint32_t flags, count;
} join_health_rec;
typedef struct {
    uint64_t portable;
    uint32_t kind, form;
    uint32_t xyz[12];
} join_pose_rec;
enum {
    JOIN_HEALTH_SHIELD = 1u,
    JOIN_HEALTH_FULL = 2u
};

/* ---- Version 3: SHIELD, NAV, ATTN, KEYS ---- */

/* Sorted by portable ID; KEYS by table, then key.
 *   SHIELD  a shield group's other census fields
 *   NAV     a navigation controller's dues and cursor, and both pathing state banks by role
 *   ATTN    every present object's attention level, and an Object's attention due
 *   KEYS    the gate's first-call tables, so that the joiner's first calls are the session's */
typedef struct {
    uint64_t portable, delay;
    uint32_t rate, factor, mods[3], flags;
} join_shield_rec;
enum {
    JOIN_SHIELD_MODS_PRESENT = 1u
};
typedef struct {
    uint32_t xyz[18];
    uint64_t ref[2], eta, pending_ref, pending_count;
    uint32_t mode;
    uint8_t arrived, notified, layer, pending_state;
} join_nav_bank;
typedef struct {
    uint64_t portable, refresh, params_due, probe_due;
    uint32_t relation;
    uint8_t params_on, probe_on, flags, pad;
    join_nav_bank bank[2];
} join_nav_rec;
typedef struct {
    uint64_t portable, due;
    uint32_t level, flags;
} join_attn_rec;
enum {
    JOIN_ATTN_DUE = 1u,
    JOIN_ATTN_SETTLED = 2u
}; /* SETTLED: the session's per-level state agrees with its level (attn_states) */
typedef struct {
    uint64_t key;
    uint32_t table, actor;
} join_key_rec;
enum {
    JOIN_KEYS_ATTENTION_ALL = 1u,
    JOIN_KEYS_NAV_PROBE,
    JOIN_KEYS_NAV_PARAMS,
    JOIN_KEYS_ATTENTION_ACTOR,
    JOIN_KEYS_NAV_ACTOR,
    JOIN_KEYS_TABLES
};
_Static_assert(sizeof(join_shield_rec) == 40 && sizeof(join_nav_bank) == 120 && sizeof(join_nav_rec) == 280 &&
                       sizeof(join_attn_rec) == 24 && sizeof(join_key_rec) == 16,
               "join v3 record layout (native_gate_join.py)");

/* ---- Version 4: PATH, REGION ---- */

/*   PATH    the pathing manager as its next pass finds it: batch vectors, batches, members, new Agents
 *   REGION  every hazard region's damage field timers, sorted by (region, field) */
typedef struct {
    uint64_t portable;
    uint32_t kind, vector, batch, position, value, flags;
} join_path_rec;
enum {
    JOIN_PATH_KIND_MANAGER = 0u,
    JOIN_PATH_KIND_BATCH = 1u,
    JOIN_PATH_KIND_MEMBER = 2u,
    JOIN_PATH_KIND_PENDING = 3u
};
enum {
    JOIN_PATH_LOCAL = 1u
};
typedef struct {
    uint64_t region, last, due;
    uint32_t field, flags;
} join_region_rec;
_Static_assert(sizeof(join_path_rec) == 32 && sizeof(join_region_rec) == 32,
               "join v4 record layout (native_gate_join.py)");

/* ---- Version 5: FLIGHT, SPLINE ---- */

/*   FLIGHT  every navigation Agent's flight control model; a linear one with what its step reads
 *   SPLINE  the linear models' leg splines: Bezier segments and parameter pairs */
#define JOIN_FLIGHT_STATE 204u
#define JOIN_FLIGHT_SEGMENTS 64u
#define JOIN_FLIGHT_PAIRS 128u
#define JOIN_FLIGHT_SEGMENT 0xa0u
#define JOIN_FLIGHT_PAIRS_PER 20u
enum {
    JOIN_FLIGHT_OTHER = 1u,
    JOIN_FLIGHT_WORD = 2u,
    JOIN_FLIGHT_UNCARRIED = 4u
};
typedef struct {
    uint64_t portable;
    uint32_t kind, flags, segments, pairs;
    unsigned char state[JOIN_FLIGHT_STATE];
    uint32_t reserved;
} join_flight_rec;
typedef struct {
    uint64_t portable;
    uint32_t part, index;
    unsigned char data[JOIN_FLIGHT_SEGMENT];
} join_spline_rec;
_Static_assert(sizeof(join_flight_rec) == 232 && sizeof(join_spline_rec) == 176,
               "join v5 record layout (native_gate_join.py)");

/* ---- Version 6: AGENT ---- */

/* One record per FLIGHT record: the Agent inputs that the linear step and the Agent update read. */
#define JOIN_AGENT_VALUES 18u
#define JOIN_AGENT_FLAGS 12u
typedef struct {
    uint64_t portable;
    uint32_t value[JOIN_AGENT_VALUES];
    unsigned char flag[JOIN_AGENT_FLAGS];
    uint16_t waypoints, pending, members, formation;
    uint32_t reserved;
} join_agent_rec;
_Static_assert(sizeof(join_agent_rec) == 104, "join v6 record layout (native_gate_join.py)");

/* ---- Version 7: ROUTE ---- */

/* Per AGENT record a head, then the Agent's waypoint and pending waypoint entries, in (portable, kind, list,
 * index) order. A reference is a portable ID; a flags bit marks one that had none. */
#define JOIN_ROUTE_REFS 5u
#define JOIN_ROUTE_DATA 168u
/* Waypoints per vector: a late join's ship on a highway route held 68, more than the 64 of before. */
#define JOIN_ROUTE_POINTS 256u
enum {
    JOIN_ROUTE_HEAD = 0u,
    JOIN_ROUTE_POINT = 1u
};
enum {
    JOIN_ROUTE_UNMAPPED = 0x1fu,
    JOIN_ROUTE_SUB = 0x20u,
    JOIN_ROUTE_CONN = 0x40u,
    JOIN_ROUTE_SUB_CONN = 0x80u,
    JOIN_ROUTE_OTHER = 0x100u,
    JOIN_ROUTE_LINEAR = 0x200u
};
typedef struct {
    uint64_t portable;
    uint32_t kind;
    uint16_t list, index;
    uint32_t flags, reserved;
    uint64_t ref[JOIN_ROUTE_REFS];
    unsigned char data[JOIN_ROUTE_DATA];
} join_route_rec;
_Static_assert(sizeof(join_route_rec) == 232, "join v7 record layout (native_gate_join.py)");

/* ---- Version 8: PARAM, DOCK ---- */

/*   PARAM  per AGENT record: the Agent's three flight parameter slots, read, write and its own copy
 *   DOCK   every dock and undock movement controller's state, as the census hashes it */
#define JOIN_PARAM_ROLES 3u
#define JOIN_PARAM_SLOT 0x180u
#define JOIN_DOCK_VECTORS 14u
typedef struct {
    uint64_t portable;
    uint32_t flags, reserved;
    unsigned char slot[JOIN_PARAM_ROLES][JOIN_PARAM_SLOT];
} join_param_rec;
typedef struct {
    uint64_t portable;
    uint32_t kind, flags;
    uint64_t time;
    uint32_t animation;
    unsigned char option[2];
    uint16_t reserved;
    uint32_t xyz[JOIN_DOCK_VECTORS * 3];
} join_dock_rec;
_Static_assert(sizeof(join_param_rec) == 1168 && sizeof(join_dock_rec) == 200,
               "join v8 record layout (native_gate_join.py)");

/* ---- Version 9: STEER, STEERPT ---- */

/*   STEER    every steering flight control model's state and its two behaviours
 *   STEERPT  their path points, as ROUTE's points */
#define JOIN_STEER_MODEL 592u
#define JOIN_STEER_STATE 96u
enum {
    JOIN_STEER_UNMAPPED = 3u,
    JOIN_STEER_UNCARRIED0 = 4u,
    JOIN_STEER_UNCARRIED1 = 8u,
    JOIN_STEER_POINTS = 16u,
    JOIN_STEER_JOB = 32u
};
typedef struct {
    uint64_t portable;
    uint32_t flags, kind;
    uint64_t ref[2];
    uint32_t behaviour[2];
    uint16_t points, contacts;
    uint32_t reserved;
    unsigned char model[JOIN_STEER_MODEL];
    unsigned char state[2][JOIN_STEER_STATE];
} join_steer_rec;
_Static_assert(sizeof(join_steer_rec) == 832, "join v9 record layout (native_gate_join.py)");

/* ---- Version 10: SOLVER, BULLET ---- */

/*   SOLVER  every navigation Agent's motion solver, its pointers into itself and the image normalized
 *   BULLET  a census of the projectiles in flight at T; the joiner writes nothing
 * Only SOLVER's (portable, kind) enter the portable digest: the constructor leaves bytes unset. */
#define JOIN_SOLVER_BYTES 0x18f60u
#define JOIN_SOLVER_POINTERS 256u
#define JOIN_SOLVER_DORMANT 256u
#define JOIN_BULLET_BYTES 0x330u
#define JOIN_BULLET_MOTION 0xb0u
#define JOIN_BULLET_MACRO 64u
enum {
    JOIN_SOLVER_ACTIVE = 1u,
    JOIN_SOLVER_OVERFLOW = 2u
};
enum {
    JOIN_BULLET_NO_SHOOTER = 1u,
    JOIN_BULLET_NO_MACRO = 2u,
    JOIN_BULLET_NO_MOTION = 4u
};
/* BULLET: a zone without a portable ID, keyed by its runtime ID. */
#define JOIN_BULLET_ZONE_RUNTIME (1ull << 63)
typedef struct {
    uint64_t portable;
    uint32_t flags, kind, pointers, reserved;
    uint32_t pointer[JOIN_SOLVER_POINTERS];
    unsigned char data[JOIN_SOLVER_BYTES];
} join_solver_rec;
typedef struct {
    uint64_t zone, shooter;
    uint32_t position, index, flags, motion_kind;
    char macro[JOIN_BULLET_MACRO];
    unsigned char bullet[JOIN_BULLET_BYTES];
    unsigned char motion[JOIN_BULLET_MOTION];
} join_bullet_rec;
_Static_assert(sizeof(join_solver_rec) == 103288 && sizeof(join_bullet_rec) == 1088,
               "join v10 record layout (native_gate_join.py)");

/* ---- Version 11: GRAV, GRAVC, GRAVS ---- */

/* The save writes every radar unit empty, so a loaded unit's first scans post events the session never posts.
 *   GRAV   every Gravidar unit's state, sorted by its owner's portable ID
 *   GRAVC  their contacts in the session's order; a dead contact by its runtime ID
 *   GRAVS  the worker's active sources, the sectors' factor-pass deadlines, the round-robin sector cursor */
#define JOIN_GRAV_BYTES 0xc8u
#define JOIN_GRAV_LISTS 4u
enum {
    JOIN_GRAV_ACTIVE = 1u,
    JOIN_GRAV_UNCARRIED = 2u
};
enum {
    JOIN_GRAVC_UNMAPPED = 1u,
    JOIN_GRAVC_DEAD = 2u
};
enum {
    JOIN_GRAVS_PENDING = 0u,
    JOIN_GRAVS_CURRENT = 1u,
    JOIN_GRAVS_SECTOR = 2u,
    JOIN_GRAVS_CURSOR = 3u
};
enum {
    JOIN_GRAVS_UNMAPPED = 1u,
    JOIN_GRAVS_SEEN = 2u
};
typedef struct {
    uint64_t portable;
    uint32_t kind, flags;
    uint32_t count[JOIN_GRAV_LISTS];
    unsigned char unit[JOIN_GRAV_BYTES];
} join_grav_rec;
typedef struct {
    uint64_t portable;
    uint32_t list, index;
    uint64_t contact;
    uint32_t flags, reserved;
} join_gravc_rec;
typedef struct {
    uint64_t portable, value;
    uint32_t kind, index, flags, reserved;
} join_gravs_rec;
_Static_assert(sizeof(join_grav_rec) == 232 && sizeof(join_gravc_rec) == 32 && sizeof(join_gravs_rec) == 32,
               "join v11 record layout (native_gate_join.py)");

/* ---- Version 12: SPLM, SPLME, SPLMSEG, GRAVN, GRAVP, GRAVQ ---- */

/* The save keeps no spline model's route, so a joiner's model brakes.
 *   SPLM     one record per spline model: its bytes and the lengths of its deques and splines
 *   SPLME    one record per deque entry, with the spline it owns
 *   SPLMSEG  the splines' segments and pairs, as SPLINE's records */
#define JOIN_SPLM_BYTES 0x4c0u
#define JOIN_SPLM_ENTRIES 64u
enum {
    JOIN_SPLM_REQUESTS = 1u,
    JOIN_SPLM_UNCARRIED = 2u
};
enum {
    JOIN_SPLME_SPLINE = 1u
};
typedef struct {
    uint64_t portable;
    uint32_t flags, entries[2], requests, segments[2], pairs[2], reserved[2];
    unsigned char model[JOIN_SPLM_BYTES];
} join_splm_rec;
typedef struct {
    uint64_t portable;
    uint32_t list, index, flags, segments, pairs, reserved;
    unsigned char entry[0x50], spline[0x50];
} join_splme_rec;
/* GRAVN: the Gravidar zone groups' neighbour lists, which X4 builds as zones are added. One record per
 * (sector, zone, neighbour), sorted; a group without neighbours has one record with neighbour 0 and flag
 * 4. */
enum {
    JOIN_GRAVN_ZONE_UNMAPPED = 1u,
    JOIN_GRAVN_NEIGHBOUR_UNMAPPED = 2u,
    JOIN_GRAVN_NONE = 4u
};
typedef struct {
    uint64_t sector, zone, neighbour;
    uint32_t flags, reserved;
} join_gravn_rec;
/* GRAVP: the published view cache poses the radar reads, for every Gravidar unit's owner and its ancestors
 * below the sector, both views. Sorted by (portable, rel). */
enum {
    JOIN_GRAVP_PRESENT = 1u
};
typedef struct {
    uint64_t portable;
    uint32_t rel, flags;
    unsigned char pose[0x40];
} join_gravp_rec;
/* GRAVQ: the Gravidar worker's private command list at T, in list order: the has-scanned posts of the pass of
 * T. */
enum {
    JOIN_GRAVQ_UNMAPPED = 1u,
    JOIN_GRAVQ_OTHER = 2u
};
typedef struct {
    uint64_t portable;
    uint32_t index, kind, flags, event;
    uint64_t time, q[2];
} join_gravq_rec;
