#include "diagnostics/mem_count/session.h"
/* Render foot, part: the X4 facts, the tuning, the modes and the types of a sampled figure and a trace
 * row; it defines no variable and no function. */

/* ---- X4 facts and tuning ---- */

#define RFOOT_STOP_REASON 234u
#define RFOOT_NPC_VTABLE 0x2b38a48u /* U::NPC */
#define RFOOT_NPC_BODY 0x4e0u /* BodyClass inside a U::NPC (0x6bee87: lea r14,[r15+0x4e0]) */
#define RFOOT_BODY_STATE 0xc0u
#define RFOOT_STATE_MAP 0xe0u /* map<int, asset handle>: key 1 the body's character */
#define RFOOT_STATE_MOTION 0x190u
#define RFOOT_DEFAULT_HANDLE 0x2f53260u
#define RFOOT_ASSETS 0x391bd78u
#define RFOOT_ASSET_COUNTS 0x297b7e0u
#define RFOOT_ASSET_TABLES 0xad68u
#define RFOOT_ASSET_ENTRY 0x58u
#define RFOOT_INSTANCE_CONTROLS 0x110u
#define RFOOT_CONTROLS 0x228u
#define RFOOT_CONTROL_MOTION 0xa8u
#define RFOOT_CONTROL_ELAPSED 0x44u
#define RFOOT_MOTION_DATA 0xc0u
#define RFOOT_FPC_VTABLE 0x2c3eec0u /* U::FirstPersonController */
#define RFOOT_MOVEMENT 0x200u /* Component: movement controller */
#define RFOOT_FPC_POSE 0x20u /* the FPC's pose (d81ec0 copies +0x20..+0x5f) */
#define RFOOT_FPC_GROUND 0x220u /* the FPC's on the ground: its controller's ground state != 3 (0xd80c79) */
#define RFOOT_FPC_VSPEED 0x94u /* the FPC's vertical speed of its last update, m/s (0xd811c9) */
#define RFOOT_FLOOR_SPEED 1.0 /* m/s: a player on the ground and slower than this vertically sets its floor */
/* m: a jump's lift higher than this is not drawn (counted wild); X4's jump is 0.5 m */
#define RFOOT_LIFT_MAX 1.0
#define RFOOT_PART_FAR 30.0 /* A larger correction means the frames no longer agree. */
#define RFOOT_EYE 1.65 /* metres from the floor to the walking camera */
#define RFOOT_SNAP_M 2.0 /* m per step */
#define RFOOT_CYCLE_TICKS 150u /* 'cycle': ticks of each mode in turn */
#define RFOOT_BACK 0.5 /* m: the figure stands this far behind its player (the script's $back) */
#define RFOOT_ROWS 16384u
#define RFOOT_ROW_PEOPLE 3u
#define RFOOT_ANIMS 4u
#define RFOOT_CHAIN 12u

/* ---- Modes, the sampled figure and the trace row ---- */

enum {
    RFOOT_OFF,
    RFOOT_MOVE,
    RFOOT_OBSERVE,
    RFOOT_FOLLOW,
    RFOOT_CYCLE,
    RFOOT_CARRY
};
typedef struct {
    unsigned char *object, *block, *parent;
    uint64_t id, tick;
    float pose[16];
    double dp[3], w[3];
    unsigned char valid, motion, snap;
    unsigned char place_ok, place_motion;
    unsigned char *place_room; /* its player's own place in the figure's room */
    double place[3], place_d[3]; /* x, z, heading at the step; the step's change */
    double place_y, place_dy; /* eye height and the change on this step */
    signed char ground;
    double lift, lift_d; /* its player's ground (-1 unknown); the jump's lift, its change */
} rfoot_item;
typedef struct {
    uint32_t id;
    uint8_t ok, drawn, player_ok, anims, current;
    int8_t ground;
    float local[3], yaw, zone[3], player[3], player_yaw, elapsed[RFOOT_ANIMS], lift;
    uint16_t motion[RFOOT_ANIMS];
} rfoot_person_row;
typedef struct {
    uint64_t seq, tick;
    int64_t us, present_us;
    float s_world, s_camera;
    uint8_t kind, cam_ok, walking, people, mode;
    float cam[3], fwd[3];
    rfoot_person_row p[RFOOT_ROW_PEOPLE];
    uint8_t slot[RFOOT_ROW_PEOPLE];
} rfoot_row;
