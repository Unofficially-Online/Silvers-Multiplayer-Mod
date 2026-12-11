/* Pilot eye, part: X4's numbers it relies on, its own limits, the function types and the neighbours'
 * functions it calls (players/on_foot/pilot_foot_slots.h); C and Rust builds alike. */

/* ---- X4 facts and limits ---- */

#define PEYE_SEAT 0x75d110u /* (component, out PosRot, relative to, &control position) -> found */
#define PEYE_SEAT_SIZE 0x142u
#define PEYE_FPC_VTABLE 0x2c3eec0u /* U::FirstPersonController */
#define PEYE_FPC_SLOTS 49u
/* its slot 6: (this, out PosRot, time, overwrite); else out = out in its frame */
#define PEYE_FPC_POSE 0xd81ec0u
#define PEYE_FPC_POSE_SIZE 0x46fu
#define PEYE_POSE_SLOT 6u
#define PEYE_MOVEMENT 0x200u /* Component: movement controller */
#define PEYE_VIEW_BLOCK 0x28u /* view cache [A]: the published local PosRot, NULL = identity */
#define PEYE_POSITION 0x6ab8u /* Player: control position */
#define PEYE_POSITION_NONE 0x6d113d0u /* the control position of a player that stands (716e20) */
#define PEYE_SAME_TRANSLATION 1e-4 /* m: a smaller D is the same seat */
#define PEYE_SAME_ROTATION 1e-5
#define PEYE_RIGID 1e-3 /* a seat's rows must be orthonormal to this */
typedef void (*peye_pose_fn)(void *, float *, double, unsigned char);
typedef unsigned char (*peye_seat_fn)(void *, float *, void *, const int *);
#define PEYE_UI_ANCHOR_VTABLE 0x2ad0c20u /* U::UIAnchorController */
#define PEYE_CAMERA_ANCHOR 0x778u /* camera: the component its anchor is on */

/* ---- Neighbours ---- */

static unsigned char *pfslot_walking_fpc(unsigned k); /* players/on_foot/pilot_foot_slots.h */
static unsigned char *pfslot_seat_lookup(pslot_slot *s,
                                         void *out[2]); /* players/on_foot/pilot_foot_slots.h */
