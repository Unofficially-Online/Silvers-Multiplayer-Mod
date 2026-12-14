/* FPC base, part: X4's numbers (the base copy, the seat anchor, the UI camera's links), the modes, the
 * function types and the entry's first bytes. Included first by the umbrella. */

/* ---- X4 facts ---- */

#define FPCB_FN 0xd83220u
#define FPCB_SIZE 0xfdu
#define FPCB_SHA "53a8b16b72bb867d2eb6a54d59ea18a15bd1c623533de2237c6418a550c10582"
#define FPCB_RESUME 0xd8322bu /* after sub rsp,0x28 and mov rax,[rip+0x2f966cd] (the universe) */
#define FPCB_SEAT 0x75d110u /* (component, out PosRot, relative to, &control position) -> found */
#define FPCB_SEAT_SIZE 0x142u
#define FPCB_SEAT_SHA "5dda1ded31999c6c7984952e2fef76d8d458d3571186e2e78740e8a3f3180c57"
#define FPCB_STOP_REASON 247u
#define FPCB_MOVEMENT 0x200u /* Component: movement controller */
#define FPCB_BASE 0x2a0u /* FPC: base pose, 64 bytes */
#define FPCB_PARENT 0x70u
#define FPCB_POSITION 0x6ab8u /* Player: control position */
#define FPCB_STUB 0x00u /* on this module's own near page */
#define FPCB_TRAMPOLINE 0x40u
#define FPCB_UI_VTABLE 0x2bae138u /* U::Camera::UICameraBridge */
#define FPCB_UI_PLACE 0x9784f0u /* its slot 2: the UI camera's place */
#define FPCB_UI_TURN 0x978750u /* its slot 3: the UI camera's turn */
#define FPCB_UI_PLACE_BACK 0x978699u /* where each comes back to from a link's slot 49 */
#define FPCB_UI_TURN_BACK 0x9789edu
#define FPCB_HEAD_POSE 0x988af0u /* U::CockpitHeadCameraMovementController slot 49 */
#define FPCB_SHAKE_POSE 0x989310u /* U::ShakingCameraMovementController slot 49 */
#define FPCB_POSE_SLOT 49u /* (link, out PosRot, time, replace): the link's own pose onto out */
#define FPCB_UNIVERSE_PLAYER 0x230u
#define FPCB_UNIVERSE_SHOWN 0x3c8u /* the camera of the picture */
#define FPCB_UNIVERSE_CAMERA 0x3d0u /* the player's camera */
#define FPCB_CAMERA_MODE 0x868u /* 0: the cockpit or on foot */
enum {
    FPCB_OFF = 0,
    FPCB_ON = 1,
    FPCB_OBSERVE = 2
};
typedef void (*fpcb_fn)(void *);
typedef unsigned char (*fpcb_seat_fn)(void *, float *, void *, const int *);
static const unsigned char fpcb_head[5] = {0x48, 0x83, 0xec, 0x28,
                                           0x48}; /* sub rsp,0x28; the first byte of the load */
