/* Join part: version 13's records and the GATE record. Included by session/join/join.h only. */

/* ---- Version 13: the job engine, events, the view cache, weapons ---- */

/* JOBE: the job engine's schedule at T, at most one record. A load runs a full pass at once; the session runs
 * one 5 s after its last. */
enum {
    JOIN_JOBE_ENABLED = 1u,
    JOIN_JOBE_RUNNING = 2u,
    JOIN_JOBE_GATE = 4u
}; /* GATE: the global job switch */
#define JOIN_JOBE_CURSOR 112u
typedef struct {
    uint64_t last;
    uint32_t flags, len;
    char cursor[JOIN_JOBE_CURSOR];
} join_jobe_rec;
/* EVQT: the events waiting in their sources at T, which a load schedules anew. One record per event, sorted
 * by (portable, class, time, place). */
/* RUNTIME: a source without a portable ID by its runtime ID, which the load keeps; UNMAPPED: none at all.
 * PAYLOAD: a second record of an NPC created event, naming its NPC: every such event has the universe as its
 * source. */
enum {
    JOIN_EVQT_UNMAPPED = 1u,
    JOIN_EVQT_RUNTIME = 2u,
    JOIN_EVQT_PAYLOAD = 4u
};
typedef struct {
    uint64_t portable;
    uint32_t cls, type, index, flags;
    uint64_t time;
} join_evqt_rec;
/* GRAVD: every ship's cached parent in both views of the view cache: the radar's gather drops ships docked
 * inside. Sorted by (ship, view). */
enum {
    JOIN_GRAVD_NONE = 1u,
    JOIN_GRAVD_UNMAPPED = 2u
};
typedef struct {
    uint64_t portable, parent;
    uint32_t rel, flags;
} join_gravd_rec;
/* VIEWK, VIEWKC: the view cache's pending flags and published children the session left unpublished. The
 * joiner writes the flags, and the session's children where they are among its own. Not in the portable
 * digest. */
#define JOIN_VIEWK_PENDING 0x7u
#define JOIN_VIEWK_CHILDREN 65536u
#define JOIN_VIEWK_MAX 400000u
enum {
    JOIN_VIEWK_UNMAPPED = 1u,
    JOIN_VIEWK_UNREAD = 2u
};
typedef struct {
    uint64_t portable;
    uint32_t rel, flags, vflags, count;
} join_viewk_rec;
typedef struct {
    uint64_t portable, child;
    uint32_t rel, index;
} join_viewkc_rec;
/* VIEWF: every component's view flags, both views. The joiner keeps its own words on every component the
 * session had in flight and on all its ancestors, and writes the session's everywhere else. Sorted by
 * portable ID; not in the portable digest. */
#define JOIN_VIEWF_INFLIGHT 0x80000000u
#define JOIN_VIEWF_KEEP 3u
typedef struct {
    uint64_t portable;
    uint32_t flags[2], attention[2];
} join_viewf_rec;
/* VIEWP: the settled published pose of every component whose cached parent is a zone, beyond GRAVP's radar
 * owners. Written at the admission, restored after T+1 and T+2. Sorted by portable ID; not in the portable
 * digest. */
typedef struct {
    uint64_t portable;
    unsigned char pose[0x40];
} join_viewp_rec;
/* SHOOT: every weapon's shoot controller and shot state, which the save keeps only as a rounded last shot
 * time. Sorted by portable ID; not in the portable digest. */
/* tol: the controller's aim cone, slightly wider in a controller made at a load than in one made at the
 * boot. */
typedef struct {
    uint64_t portable, lastshot, ctl[5];
    unsigned char aim[0x20];
    uint32_t ctl_vt;
    uint8_t wflags[3], cflags[2], has_ctl, pad[2];
    uint32_t tol;
} join_shoot_rec;
/* ATTK: a destructible's attack throttle times at full precision, which the save keeps to four decimals.
 * Sorted by portable ID; not in the portable digest. */
typedef struct {
    uint64_t portable, attacker, times[3];
    uint32_t method, pad;
} join_attk_rec;
/* LIVEF: live publication flags the session holds stale and the joiner's load computes afresh: the bits to
 * set and to clear. Sorted by portable ID; not in the portable digest. */
typedef struct {
    uint64_t portable;
    uint32_t set, clear;
} join_livef_rec;
#define JOIN_LIVEF_BITS 0x20u /* the transform publication's static bit */
/* SPEC: the view cache specification entries, which a load starts at a random phase. Sorted by (portable ID,
 * kind); not in the portable digest. */
typedef struct {
    uint64_t portable;
    uint32_t kind, flags, klass, trunc;
    uint64_t interval, last;
} join_spec_rec;
/* NAVC: a navigation controller's cached transform and velocity, which the load overwrites with the save's
 * pose. Sorted by portable ID; not in the portable digest. */
typedef struct {
    uint64_t portable;
    unsigned char cache[0x60];
} join_navc_rec;

/* ---- Version 13: jobs, gone rows, bodies and the later sections ---- */

/* JOBS: per job with a state object, the state's word +0x48, compared only. The job by the FNV-1a hash of its
 * ID and its place in the tree; sorted by place; not in the portable digest. */
/* JOBS: active and waiting, the lengths of the state's ship vectors, in the former padding. */
typedef struct {
    uint64_t hash, value;
    uint32_t index;
    uint16_t active, waiting;
} join_jobs_rec;
/* GONE: a census row of the session whose object is gone at T (join_capture_gone). */
typedef struct {
    uint64_t portable;
} join_gone_rec;
/* BODY: a destructible's physics body (session/join/join_body.h); pad 1 when the body moves. */
typedef struct {
    uint64_t portable;
    uint32_t which, flags;
    uint32_t pose[8], motion[23], pad, pre[8], delta[8];
} join_body_rec;
/* BUPD: a build object's last build update time. */
typedef struct {
    uint64_t portable, last;
} join_bupd_rec;
/* LDC: a drifting object's linear deceleration controller, zero padding. */
#define JOIN_LDC_STATE 0x71u
typedef struct {
    uint64_t portable;
    unsigned char state[JOIN_LDC_STATE], pad[7];
} join_ldc_rec;
/* NAVT: the five vectors of each pathing state bank beyond NAV's six, by role as NAV. */
#define JOIN_NAVT_VECTORS 5u
typedef struct {
    uint64_t portable;
    uint32_t xyz[2][JOIN_NAVT_VECTORS * 3];
} join_navt_rec;
/* NMESH: the nav mesh receipt (determinism/navigation/nav_mesh.h, 'sync'): the receipt, its build count, then
 * every build term it folded, sorted. None without 'sync'. */
typedef struct {
    uint64_t v;
} join_nmesh_rec;
/* NOCT: the nav octree's 'agreed' index table (determinism/navigation/nav_octree.h): the head, the indices
 * not shown, the hidden keys, the shown octrees. None without 'agreed'. */
enum {
    JOIN_NOCT_HEAD = 0u,
    JOIN_NOCT_ENTRY = 1u,
    JOIN_NOCT_HIDDEN = 2u,
    JOIN_NOCT_SHOWN = 3u
}; /* per octree shown */
typedef struct {
    uint64_t a, b, c, d;
    uint32_t klass;
    uint8_t flag, kind, agreed, shown;
} join_noct_rec;
static int join_noct_shape(const join_noct_rec *r, uint32_t n); /* in admit.h */
/* AGTT: per AGENT record, the Agent's times the loader resets. */
#define JOIN_AGTT_FIELDS 3u
typedef struct {
    uint64_t portable, v[JOIN_AGTT_FIELDS];
} join_agtt_rec;
/* AGCB: a pilot slot ship's Agent's command and probe block, raw, by portable ID. */
#define JOIN_AGCB_AT 0x6e0u
#define JOIN_AGCB_BYTES 0x400u
typedef struct {
    uint64_t portable;
    unsigned char block[JOIN_AGCB_BYTES];
} join_agcb_rec;
/* PBNK: a pilot slot ship's Agent's two pathing state banks by role, NAV's and NAVT's fields. */
typedef struct {
    uint64_t portable;
    uint32_t flags, pad;
    join_nav_bank bank[2];
    uint32_t tail[2][JOIN_NAVT_VECTORS * 3];
} join_pbnk_rec;
/* PEND: a component's pending view cache flags, the nonzero ones by portable ID. */
#define JOIN_PEND_AT 0x1e0u
typedef struct {
    uint64_t portable;
    uint32_t word, pad;
} join_pend_rec;
/* GRAVB: the Gravidar's mapped bounds by role (read buffer, write buffer, base): a sector and its x, y, r. */
#define JOIN_GRAVB_ROLES 3u
typedef struct {
    uint64_t portable;
    uint32_t role, v[3];
} join_gravb_rec;
/* VIEWL: an object's live view and player view flags, the objects with either set. */
typedef struct {
    uint64_t portable;
    unsigned char live, player, pad[6];
} join_viewl_rec;
/* IKV: the state of an object's skeleton IK joints: per joint its group, index, value, time, rate and
 * target. */
#define JOIN_IKV_STATE 24u
#define JOIN_IKV_GROUPS 16u
#define JOIN_IKV_JOINTS 64u
typedef struct {
    uint64_t portable;
    uint16_t group, joint;
    uint32_t pad;
    unsigned char state[JOIN_IKV_STATE];
} join_ikv_rec;
/* RCNT: the reference count of every ship and docking bay the session created. */
typedef struct {
    uint64_t portable;
    uint32_t count, pad;
} join_rcnt_rec;
/* ECOS: every economy object's next and last economy run (determinism/random/economy_load.h). */
typedef struct {
    uint64_t portable;
    double next, last;
} join_ecos_rec;
/* SHPW: the words of every ship that a load leaves at their defaults. */
#define JOIN_SHPW_WORDS 6u
typedef struct {
    uint64_t portable;
    uint64_t word[JOIN_SHPW_WORDS];
} join_shpw_rec;
/* TRDN: a container's next trade offer update. */
typedef struct {
    uint64_t portable;
    double next;
} join_trdn_rec;
/* NPCA: an active NPC's activation: its flags, the animation's index and the activation's stamps. */
#define JOIN_NPCA_BYTES 48u
typedef struct {
    uint64_t portable;
    uint32_t flags, index;
    unsigned char stamps[JOIN_NPCA_BYTES];
} join_npca_rec;
/* JOBG: a job's own generator word, which its ship macro choice draws from (determinism/random/spawn_rng.h).
 * By the FNV-1a hash of the job's ID; sorted by hash. */
typedef struct {
    uint64_t hash, word;
} join_jobg_rec;
/* CODE: X4's object code counter and the game's code seed, at most one record. */
typedef struct {
    uint32_t counter, seed;
} join_code_rec;
/* ENGR: every engine's boost ramp and travel ramp: the times they were last integrated and their factors. */
typedef struct {
    uint64_t portable;
    double ramp_time;
    uint64_t ramp_word;
    double travel_time;
    uint32_t travel_factor, pad;
} join_engr_rec;
/* SHGR: the shield recharge groups a container keeps for its docked ships: value and changed time. */
typedef struct {
    uint64_t container, ship;
    uint32_t key, pad;
    double value, changed;
} join_shgr_rec;
/* BNDS: every station's five bounding structs and the six floats after them. */
#define JOIN_BNDS_STRUCTS 5u
#define JOIN_BNDS_TAIL_WORDS 6u
#define JOIN_BNDS_WORDS (JOIN_BNDS_STRUCTS * 9u + JOIN_BNDS_TAIL_WORDS)
typedef struct {
    uint64_t portable;
    uint32_t word[JOIN_BNDS_WORDS], pad;
} join_bnds_rec;
/* RESV: every zone's space reservations: the box and the expiry of each. */
#define JOIN_RESV_BOX_BYTES 0x70u
typedef struct {
    uint64_t zone, owner, index;
    unsigned char box[JOIN_RESV_BOX_BYTES];
    double expiry;
} join_resv_rec;
/* CONN: the NPCs' connections with a partner at T, and those partners' own partners. Sorted by (owner,
 * id). */
typedef struct {
    uint64_t owner, id, peer_owner, peer_id;
} join_conn_rec;
/* WARP: every pending warp event of a keyed source: its due time and its destination transform. */
typedef struct {
    uint64_t portable, time;
    uint32_t index, flags;
    unsigned char xform[0x40];
} join_warp_rec;
/* ARES: the Agent result banks of every Agent AGENT carries, by role; a bank's runtime ID as a portable
 * ID. */
typedef struct {
    uint64_t portable, ref[2];
    uint32_t flags, reserved;
    unsigned char bank[2][0x60];
} join_ares_rec;
enum {
    JOIN_ARES_UNMAPPED0 = 1u,
    JOIN_ARES_UNMAPPED1 = 2u
};
/* LSTN: an event source's listeners for one event type, in the session's order. Sorted by (source, type,
 * index). */
typedef struct {
    uint64_t source, owner, script;
    uint32_t type, index, kind, flags;
} join_lstn_rec;
/* UNDK: a steering model's active undock behaviour, its runtime ID and image pointers made portable. */
#define JOIN_UNDK_BYTES 0xc8u
typedef struct {
    uint64_t portable, ref;
    uint32_t flags, reserved;
    unsigned char state[JOIN_UNDK_BYTES];
} join_undk_rec;
/* SRCS: a keyed script context's own list of sources, in its order. Sorted by (kind, owner, script,
 * index). */
typedef struct {
    uint64_t owner, script, source;
    uint32_t kind, index, flags, reserved;
} join_srcs_rec;
/* FOBJ: a region field's spawned-object list, in order. Sorted by (region, field, index). */
typedef struct {
    uint64_t region, object;
    uint32_t field, index, flags, reserved;
} join_fobj_rec;
/* CUEI: every MD cue the saver's save numbered: its save ordinal and its runtime ID. The save writes the
 * ordinal instead of the runtime ID (modules_cues.h); a joiner places each loaded cue at the runtime ID its
 * ordinal maps to (session/join/join_ids.h). Sorted by ordinal. */
typedef struct {
    uint64_t runtime;
    uint32_t ordinal, reserved;
} join_cuei_rec;
/* ANIS: a part animation sequence of an object: its queue, flags, times, the keys of its first stages and its
 * unit's states. Sorted by (portable, part). */
#define JOIN_ANIS_KEYS 8u
typedef struct {
    uint64_t portable;
    uint32_t part;
    uint16_t stages;
    uint8_t flags, pending;
    uint32_t first, sig;
    uint64_t start, w70, w78, w80, keys[JOIN_ANIS_KEYS], state, next;
} join_anis_rec;
/* ANIL: a listener waiting in a sequence's unit. Sorted by (portable, part, place). */
typedef struct {
    uint64_t portable;
    uint32_t part;
    uint16_t place;
    uint8_t flag, reserved;
    uint32_t cls, pad;
    uint64_t target;
} join_anil_rec;
/* ZREF: the zone reference table a temporary zone's kill check asks: count and time per zone. */
typedef struct {
    uint64_t zone;
    int32_t count;
    uint32_t pad;
    double time;
} join_zref_rec;
/* SREF: the script positions and rotations the join save's <ref> writers were given, in save order
 * (session/join/join_sref.h). */
typedef struct {
    uint32_t kind, pad;
    unsigned char value[48];
} join_sref_rec;
/* PMOD: every processing module's next update time and the time of its last state. */
typedef struct {
    uint64_t portable, next, since;
} join_pmod_rec;
/* NEED: the resource needs a container keeps once something asked: per container a head and its maps'
 * entries. */
typedef struct {
    uint64_t portable, ware;
    int32_t amount;
    uint8_t which, flags;
    uint16_t pad;
} join_need_rec;
/* ACCT: the account a container trades on where it is not the default, which a load sets back. */
typedef struct {
    uint64_t portable, account;
} join_acct_rec;
/* KIDS: the order of an object's children of one class bucket where the session made the object or a
 * child. */
typedef struct {
    uint64_t parent, child;
    uint32_t bucket, index;
} join_kids_rec;
/* DOOR: the containers whose dock doors are not set up on the session, or whose doors' map is empty there. */
typedef struct {
    uint64_t portable, flags;
} join_door_rec;
/* DRON: a container's pending drone modes and user transport mode where they are not its current ones. */
typedef struct {
    uint64_t portable;
    uint32_t pending[3], user;
} join_dron_rec;
/* REFP: a container's price entries whose buy or sell price has hundredths, which the save drops. */
typedef struct {
    uint64_t portable, ware;
    int64_t buy, sell;
    uint32_t which, pad;
} join_refp_rec;
/* SPWN: an object spawned from a region's field and where it came from. */
typedef struct {
    uint64_t portable, region, sector;
    uint32_t field, area, flags, pad;
} join_spwn_rec;
/* DKEY: a key of a container's dock door map where the session's map is not empty. */
typedef struct {
    uint64_t portable, key;
} join_dkey_rec;
/* DEFR: a post on the deferred event list at T, in list order. */
typedef struct {
    uint64_t portable;
    uint32_t cls, index;
    uint64_t time, stamp, word, seller, buyer, partner;
    uint32_t amount, flags;
} join_defr_rec;
#define JOIN_DEFR_ARRIVED 0x2baab60u
#define JOIN_DEFR_RETURN 0x2ba7788u
#define JOIN_DEFR_TRADE 1u
#define JOIN_DEFR_UNIT 2u
/* BCLK: a note of the gate's body clock (determinism/random/move_rng.h), in slot order. */
typedef struct {
    uint64_t id, over_tick;
    uint32_t motion, slot;
    uint64_t start, whole;
} join_bclk_rec;
/* HWCF: a highway's access points and their fractions along its spline. */
#define JOIN_HWCF_MAX 256u
typedef struct {
    uint64_t portable;
    uint16_t index, count;
    uint32_t frac;
} join_hwcf_rec;
static int join_hwcf_shape(const join_hwcf_rec *r, uint32_t n); /* in session/join/join_world.h */
/* TURT: every weapon's next weapon-mode update time, which no save keeps. */
typedef struct {
    uint64_t portable;
    double next;
} join_turt_rec;
/* SMOV: the static movement controllers of a drifting wreck's parts, which a load can leave out. */
typedef struct {
    uint64_t portable;
    unsigned char xf[64];
} join_smov_rec;
/* BAYF: a docking bay's flag where it is not 1, which a load sets to 1. */
typedef struct {
    uint64_t portable;
    uint32_t flag, pad;
} join_bayf_rec;
/* PCSV: every PlayerController's own motion solver, in SOLVER's record. */
/* OMGS: each steering ship's two omega-switched controllers, by (portable ID, which). */
#define JOIN_OMGS_FROM 0x10u
#define JOIN_OMGS_SIZE 0x2248u
#define JOIN_OMGS_BYTES (JOIN_OMGS_SIZE - JOIN_OMGS_FROM)
typedef struct {
    uint64_t portable;
    uint32_t which, pad;
    unsigned char data[JOIN_OMGS_BYTES];
} join_omgs_rec;
_Static_assert(
        sizeof(join_splm_rec) == 1264 && sizeof(join_splme_rec) == 192 && sizeof(join_gravn_rec) == 32 &&
                sizeof(join_gravp_rec) == 80 && sizeof(join_gravq_rec) == 48 &&
                sizeof(join_jobe_rec) == 128 && sizeof(join_evqt_rec) == 32 && sizeof(join_gravd_rec) == 24 &&
                sizeof(join_viewk_rec) == 24 && sizeof(join_viewkc_rec) == 24 &&
                sizeof(join_viewf_rec) == 24 && sizeof(join_viewp_rec) == 72 &&
                sizeof(join_shoot_rec) == 104 && sizeof(join_attk_rec) == 48 &&
                sizeof(join_livef_rec) == 16 && sizeof(join_spec_rec) == 40 && sizeof(join_navc_rec) == 104 &&
                sizeof(join_jobs_rec) == 24 && sizeof(join_gone_rec) == 8 && sizeof(join_body_rec) == 208 &&
                sizeof(join_bupd_rec) == 16 && sizeof(join_ldc_rec) == 128 && sizeof(join_navt_rec) == 128 &&
                sizeof(join_nmesh_rec) == 8 && sizeof(join_noct_rec) == 40 && sizeof(join_agtt_rec) == 32 &&
                sizeof(join_agcb_rec) == 1032 && sizeof(join_pbnk_rec) == 376 &&
                sizeof(join_pend_rec) == 16 && sizeof(join_gravb_rec) == 24 && sizeof(join_viewl_rec) == 16 &&
                sizeof(join_ikv_rec) == 40 && sizeof(join_rcnt_rec) == 16 && sizeof(join_ecos_rec) == 24 &&
                sizeof(join_shpw_rec) == 56 && sizeof(join_trdn_rec) == 16 && sizeof(join_npca_rec) == 64 &&
                sizeof(join_jobg_rec) == 16 && sizeof(join_code_rec) == 8 && sizeof(join_engr_rec) == 40 &&
                sizeof(join_shgr_rec) == 40 && sizeof(join_bnds_rec) == 216 &&
                sizeof(join_omgs_rec) == 8776 && sizeof(join_resv_rec) == 144 &&
                sizeof(join_conn_rec) == 32 && sizeof(join_warp_rec) == 88 && sizeof(join_ares_rec) == 224 &&
                sizeof(join_lstn_rec) == 40 && sizeof(join_undk_rec) == 224 && sizeof(join_srcs_rec) == 40 &&
                sizeof(join_fobj_rec) == 32 && sizeof(join_cuei_rec) == 16 && sizeof(join_anis_rec) == 136 &&
                sizeof(join_anil_rec) == 32 && sizeof(join_zref_rec) == 24 && sizeof(join_sref_rec) == 56 &&
                sizeof(join_pmod_rec) == 24 && sizeof(join_need_rec) == 24 && sizeof(join_acct_rec) == 16 &&
                sizeof(join_kids_rec) == 24 && sizeof(join_door_rec) == 16 && sizeof(join_dron_rec) == 24 &&
                sizeof(join_refp_rec) == 40 && sizeof(join_spwn_rec) == 40 && sizeof(join_dkey_rec) == 16 &&
                sizeof(join_defr_rec) == 72 && sizeof(join_bclk_rec) == 40 && sizeof(join_hwcf_rec) == 16 &&
                sizeof(join_turt_rec) == 16 && sizeof(join_bayf_rec) == 16 && sizeof(join_smov_rec) == 72,
        "join v12 record layout (native_gate_join.py)");

/* ---- The GATE record ---- */

typedef struct {
    uint64_t tick, game, real;
    uint32_t wire_version, clients, lookahead, tick_hz, slot, md_seq;
    uint64_t rid_next, created_generation;
    uint32_t created_live, identities, ctx_count, wake_count, vec_index, vec0, vec1, md_count, md_void,
            md_release, md_queued, unsupported;
    char digest[64];
    unsigned char portable[16];
    uint64_t save_us, capture_us;
    uint32_t ambiguous, flags;
    unsigned char fixture[12]; /* the session's view of each snapshot fixture actor at T; all 0: none bound */
    unsigned char flight[12]; /* each fixture actor's flight sample init generation at T; 0 before */
    uint64_t cid; /* X4's construction ID counter at T; 0: not carried */
    uint64_t unpaused; /* the unpaused clock's bits at T; 0: not carried */
} join_gate_rec;
_Static_assert(sizeof(join_ctx_rec) == 24 && sizeof(join_wake_rec) == 40 && sizeof(join_vec_rec) == 40 &&
                       sizeof(join_md_rec) == 48 && sizeof(join_id_rec) == 24 &&
                       sizeof(join_gate_rec) == 256 && sizeof(join_health_rec) == 48 &&
                       sizeof(join_pose_rec) == 64,
               "join record layout (native_gate_join.py)");
