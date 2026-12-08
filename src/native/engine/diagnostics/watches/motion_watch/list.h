/* Motion watch, part: the row, the watched ships and their portable references. */

#define MOTION_WATCH_MAX 96u /* a wharf's zone held 48 S..XL ships at once (and 71 XS) */
#define MOTION_WATCH_RING 16384u
#define MOTION_WATCH_NAV_VTABLE 0x2c51158u /* U::NavigationController */
#define MOTION_WATCH_INDEX 0x38f4ee4u /* g_PathingStateBufferIndex */
#define MOTION_PATH_STRIDE 0x90u /* sizeof(U::Path::FlightPoint) */
#define MOTION_PATH_MAX 4096u
#define MOTION_REF_DEPTH 8u
#define MOTION_REF_UNRESOLVED 0xffu
/* A reference: the portable key of the component or its nearest keyed ancestor, the depth, the type. */
typedef struct {
    uint64_t key;
    unsigned klass, depth;
    uint32_t type;
} motion_ref_t;
#define MOTION_AGENT_EXT 47u
#define MOTION_MODEL_RAW 0x340u
#define MOTION_BEHAVIOUR_RAW 0x100u
/* One MOTION_WATCH row: raw bytes of X4's state, references as portable keys (the row's keys name them). */
typedef struct {
    uint64_t tick, saved;
    int attention;
    uint32_t ctrl_vt, model_vt, index, flags, path_count, path_conn, formation;
    unsigned char slot[2][0x60], cache[0x40], target[0x50], path0[0x50], model_ext[0x70],
            agent_ext[MOTION_AGENT_EXT], leader_ext[MOTION_AGENT_EXT], ship_ext[5];
    uint32_t wingmen;
    unsigned char fp[48];
    motion_ref_t target_ref, path_ref, leader, wingman0, parent;
    char dock[512];
    uint64_t wings[8];
    uint32_t spline_count[2], spline_segments, spline_core, spline_requests, spline_obstacles;
    uint64_t spline_obstacle_time;
    unsigned char spline_progress[16];
    uint32_t flight_obstacles;
    uint64_t flight_avoid_time;
    unsigned char flight_angles[8];
    uint32_t flight_contacts_n;
    unsigned char flight_contacts[4][0x80];
    uint32_t flight_contact_fnv_n, flight_contact_fnv[64];
    /* slotx: each pathing slot's +0x60..+0x19f hashed (the digest's slotx=, of the current one) */
    uint32_t slotx[2];
    uint32_t pt_depth;
    uint64_t pt_owner;
    /* model_raw: the Steering model's first bytes, raw (pointers too) */
    unsigned char model_raw[MOTION_MODEL_RAW];
    /* the Steering model's two behaviours (+0x70/+0x78): class and first bytes */
    uint32_t beh_vt[2];
    unsigned char beh_raw[2][MOTION_BEHAVIOUR_RAW];
} motion_watch_row_t;
#define MOTION_PATHING_INDEX2 0x2f4b6f4u /* g_PathingStateBufferIndex2 */
/* Flight parameter fields of one 0x1a0 slot: +0x24, +0x190..+0x193, +0x194, +0x198. */
static int motion_fp_fields(const unsigned char *slot, unsigned char out[16]) {
    return read_local(slot + 0x24, out, 4) && read_local(slot + 0x190, out + 4, 4) &&
           read_local(slot + 0x194, out + 8, 4) && read_local(slot + 0x198, out + 12, 4);
}
/* Agent fields the Linear step reads (offset, size), packed in this order. */
static const struct {
    unsigned short at, size;
} motion_agent_fields[] = {{0x364, 4}, {0x4d0, 1}, {0x4d2, 1}, {0x4d8, 4}, {0x518, 12}, {0xf33, 1},
                           {0xf5c, 1}, {0xf5d, 1}, {0xf74, 1}, {0xf75, 1}, {0xf77, 1},  {0xf7a, 1},
                           {0xf38, 8}, {0xf40, 8}, {0x4d1, 1}, {0x4d3, 1}};
/* Those fields of an agent, packed (agent_ext=, leader_ext=); 0 and zeroes when one does not read. */
static int motion_watch_agent_ext(const unsigned char *agent, unsigned char out[MOTION_AGENT_EXT]) {
    unsigned at = 0;
    for (unsigned i = 0; i < sizeof(motion_agent_fields) / sizeof(motion_agent_fields[0]); i++) {
        if (!read_local(agent + motion_agent_fields[i].at, out + at, motion_agent_fields[i].size)) {
            memset(out, 0, MOTION_AGENT_EXT);
            return 0;
        }
        at += motion_agent_fields[i].size;
    }
    return at == MOTION_AGENT_EXT;
}

/* ---- The watched ships ---- */

/* The list: saved and runtime IDs, the last agent read per ship (pointer compare only). The UI step thread
 * writes at arming and each frame; zone members join on the MoveWorker in the capture. */
static uint64_t motion_watch_saved[MOTION_WATCH_MAX], motion_watch_runtime[MOTION_WATCH_MAX];
static void *volatile motion_watch_agent[MOTION_WATCH_MAX];
/* For the spline request rows: per ship the front request last seen (pointer compare) and its ordinal. */
static void *volatile motion_spline_front[MOTION_WATCH_MAX];
static uint32_t motion_spline_ordinal[MOTION_WATCH_MAX];
static unsigned motion_watch_count, motion_watch_armed;
static uint64_t motion_watch_misses;
/* The rows' ring (VirtualAlloc at arming): the frame writes, the Lua row functions read. */
static motion_watch_row_t *motion_watch_ring;
static volatile LONG64 motion_watch_rows;

/* ---- Portable references and the list ---- */

/* A runtime reference as the portable key of itself or its nearest keyed
 * ancestor (parent +0x70), the depth walked (MOTION_REF_UNRESOLVED: none within
 * MOTION_REF_DEPTH) and its own type; 0 is no reference. */
static motion_ref_t motion_watch_ref(uint64_t runtime) {
    motion_ref_t r = {0, WORLD_KEY_NONE, 0, 0};
    if (!runtime) {
        return r;
    }
    unsigned char *object = motion_watch_lookup(runtime);
    void *vt = NULL;
    uint64_t id = runtime;
    r.type = object && read_local(object, &vt, 8) ? motion_watch_rva(vt) : 0xffffffffu;
    for (unsigned depth = 0; depth <= MOTION_REF_DEPTH; depth++) {
        unsigned klass;
        uint64_t key = world_identity_key(id, &klass);
        if (key) {
            r.key = key;
            r.klass = klass;
            r.depth = depth;
            return r;
        }
        unsigned char *parent = NULL;
        if (!object || !read_local(object + 0x70, &parent, 8) || !parent || !read_local(parent + 8, &id, 8) ||
            !id) {
            break;
        }
        object = parent;
    }
    r.depth = MOTION_REF_UNRESOLVED;
    return r;
}
/* A reference as key/class/depth/type text. */
static void motion_ref_text(char out[48], motion_ref_t r) {
    snprintf(out, 48, "%016llx/%u/%u/%x", (unsigned long long)r.key, r.klass, r.depth, r.type);
}
/* gate.motion_watch(saved): one more ship, before the first admitted step on the UI step thread. */
static int motion_watch_add(uint64_t saved) {
    if (!saved || motion_watch_count >= MOTION_WATCH_MAX || stats.issued ||
        GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    /* The engine's component lookup, as the pilot module pins it. */
    if (!hash_ok(X4P(0xced70), 184, "3209f7be0616de6d0ecc20ce3cfd82fd16d0524c09635d86995210598b0a5f36")) {
        return 0;
    }
    for (unsigned i = 0; i < motion_watch_count; i++) {
        if (motion_watch_saved[i] == saved) {
            return 1;
        }
    }
    if (!motion_watch_ring) {
        motion_watch_ring = VirtualAlloc(NULL, sizeof(motion_watch_row_t) * MOTION_WATCH_RING,
                                         MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!motion_watch_ring) {
            return 0;
        }
    }
    motion_watch_saved[motion_watch_count] = saved;
    motion_watch_runtime[motion_watch_count] = 0;
    motion_watch_agent[motion_watch_count] = NULL;
    ++motion_watch_count;
    motion_watch_armed = 1;
    return 1;
}
