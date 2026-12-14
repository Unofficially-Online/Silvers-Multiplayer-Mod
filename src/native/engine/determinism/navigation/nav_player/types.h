/* Player navigation upkeep, types part (included first by nav_player.h and by rust.h): X4 facts, the
 * branches, the function types and the pinned bytes of the authority test. */

/* ---- X4's authority test ---- */

/* PlayerController vtable 0x2c39488 slot 33 */
#define NAV_PLAYER_ENTRY X4_RVA_PLAYER_CONTROLLER_VTABLE_FRAME_UPDATE
#define NAV_PLAYER_MOVE X4_RVA_PLAYER_CONTROLLER_FRAME_UPDATE /* PlayerController::vfunc33 */
#define NAV_PLAYER_HEAD 0x52u        /* prologue through movaps xmm7,xmm1 (0xd97ecf) */
#define NAV_PLAYER_HEAD_SHA "d64ba241e787c25c58da91288c68312ae3104604244d7d454bae839172e0f4e6"
#define NAV_PLAYER_BRANCH 0xd981bbu  /* cmp [0x2f4b7d8],r15; jne 0xd98470 */
#define NAV_PLAYER_CALL 0xd98470u    /* movaps xmm1,xmm7; mov rcx,rsi; call 0xea77f0 */
/* qword, nonzero: vfunc33 takes the Agent branch */
#define NAV_PLAYER_AUTOPILOT X4_RVA_PLAYER_AUTOPILOT_SHIP_ID
/* the rest of the authority test, through 0xd98201 */
#define NAV_PLAYER_TESTS X4_RVA_PLAYER_CONTROLLER_UPDATE_NAVIGATION_AUTHORITY_TEST
/* byte: flight control (0 while the controls are parked) */
#define NAV_PLAYER_FLIGHT X4_RVA_PLAYER_CONTROLLER_INPUT_FLIGHT_CONTROL
#define NAV_PLAYER_HIGHWAY X4_RVA_PLAYER_ON_HIGHWAY /* byte: on a highway */
#define NAV_PLAYER_ASSIST_SLOT 49u /* vtable +0x188: PlayerController vfunc49 0xd9bf70 (assist), argument 0 */
#define NAV_PLAYER_OWN X4_OFF_COMPONENT_IN_UNIVERSE /* ship byte: clear = the Agent moves it */
enum {
    NAV_PLAYER_MANUAL,
    NAV_PLAYER_PARKED,
    NAV_PLAYER_AUTOPILOTED
};
typedef void (*nav_player_fn)(void *, double);
typedef unsigned char (*nav_player_assist_fn)(void *, unsigned char);
static const unsigned char nav_player_branch[13] = {0x4c, 0x39, 0x3d, 0x16, 0x36, 0x1b, 0x02,
                                                    0x0f, 0x85, 0xa8, 0x02, 0x00, 0x00};
/* cmp [0x2f4b828],r15b; jne 0xd981f0; call [rax+0x188] (rcx this, edx 0); test al,al; je 0xd981f0;
 * cmp [0x6b661d0],r15b; je 0xd98470; mov rax,[rsi+0x28]; cmp [rax+0xd1],r15b; je 0xd98470 */
static const unsigned char nav_player_tests[57] = {
        0x44, 0x38, 0x3d, 0x59, 0x36, 0x1b, 0x02, 0x75, 0x1f, 0x48, 0x8b, 0x06, 0x33, 0xd2, 0x48,
        0x8b, 0xce, 0xff, 0x90, 0x88, 0x01, 0x00, 0x00, 0x84, 0xc0, 0x74, 0x0d, 0x44, 0x38, 0x3d,
        0xe6, 0xdf, 0xdc, 0x05, 0x0f, 0x84, 0x80, 0x02, 0x00, 0x00, 0x48, 0x8b, 0x46, 0x28, 0x44,
        0x38, 0xb8, 0xd1, 0x00, 0x00, 0x00, 0x0f, 0x84, 0x6f, 0x02, 0x00, 0x00};
static const unsigned char nav_player_call[11] = {0x0f, 0x28, 0xcf, 0x48, 0x8b, 0xce,
                                                  0xe8, 0x75, 0xf3, 0x10, 0x00};
