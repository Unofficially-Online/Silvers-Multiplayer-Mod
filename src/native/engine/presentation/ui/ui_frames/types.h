/* UI frames, types: X4's facts, the modes and frame kinds, X4's function types and their table, shared by
 * the C module and its Rust shell (presentation/ui/ui_frames.h).
 * History: docs/native/history/ui_frames.md */

#ifndef LOCKSTEP_UI_FRAMES_TYPES_H
#define LOCKSTEP_UI_FRAMES_TYPES_H

/* ---- X4's facts ---- */

#define UIF_STOP_REASON 244u
/* is any fullscreen menu displayed (a leaf: the menus' tree at 0x2f611c0, +0x40) */
#define UIF_MENU_SHOWN 0x8cd710u
#define UIF_MENU_SHOWN_SIZE 0x6au
#define UIF_MENU_SHOWN_SHA "16fc44abcc941c971102c8a4ca5d4a36025f763a099bcf3071bd26d27b19a1da"
#define UIF_HOLOMAP_MOVE 0xe18f30u /* U::HoloMap slot 674 (its Move) */
#define UIF_HOLOMAP_MOVE_SIZE 0x23fu
#define UIF_HOLOMAP_MOVE_SHA "7503a0910b75c84aa18b85fb49257e8a212805205b6907050a90e95c21492fc3"
#define UIF_REFILL 0x9799f0u /* a camera's view bank refill (camera, bank block) */
#define UIF_REFILL_SIZE 0x2e6u
#define UIF_REFILL_SHA "5f15d5c3f7ab81f3f044910eade398bf4aec1a6acd019490797f985bcb1fd46f"
#define UIF_HOLOMAP_VT 0x2c2cee0u /* U::HoloMap */
#define UIF_HOLOMAP_SLOT 674u
#define UIF_MAP_CONTROLLER_VT 0x2c3fba0u /* U::HoloMapCameraMovementController */
#define UIF_UI_VT 0x2bc07d0u /* UI::CUIController's XVbiHandler vtable (g_VbiTable[6] = CUIController+8) */
#define UIF_UI_SLOT 6u
#define UIF_CONTROLLER 0x20u /* camera+0x20: its movement controller */
#define UIF_HOLOMAP 0x90u /* controller+0x90: the holomap */
#define UIF_BEHAVIOR 0x2c0u /* holomap+0x2c0: its behaviour (the Move does nothing without one) */
#define UIF_LAST 0x2c8u /* holomap+0x2c8: the real time its Move last ran at (double) */
#define UIF_UNIVERSE 0x3d198f8u
#define UIF_CAMERAS 0x2c0u /* Universe+0x2c0: the cameras (inline pointers), count +0x3c0 */
#define UIF_CAMERA_COUNT 0x3c0u
#define UIF_CAMERAS_MAX 32u
#define UIF_BANK 0x30u /* camera+0x30+bank*0x2b0: its view bank */
#define UIF_BANK_STRIDE 0x2b0u
/* the entries: inline while the capacity (+0x290) is 8, else +0x10 holds them */
#define UIF_BANK_ENTRIES 0x10u
#define UIF_BANK_CAPACITY 0x290u
#define UIF_BANK_COUNT 0x2a0u
#define UIF_BANK_INLINE 8u
#define UIF_ENTRY 0x50u /* an entry: key, pad, translation row, three rotation rows */
#define UIF_VIEW_INDEX 0x38f4ee0u /* the MoveWorker's read bank */
#define UIF_DT_MIN 1e-4 /* the holomap's own floor: a smaller step does nothing */
#define UIF_DT_MAX 0.5 /* more than half a second to catch up (a pause, the first frame): the step's own */
#define UIF_IMAGE_SIZE 0x6fa9000u
#define UIF_UI_MARGIN_US 1000u /* the budget's margin for a UI pass in a midstep */
enum {
    UIF_OFF,
    UIF_ON,
    UIF_OBSERVE
};
enum {
    UIF_STEP,
    UIF_RENDER,
    UIF_MID,
    UIF_KINDS
};
typedef unsigned char (*uif_menu_fn)(void);
typedef void (*uif_obj_fn)(void *);
typedef uint64_t (*uif_refill_fn)(void *, void *);
/* X4's functions (resolved at the first frame; the tests put their own in). */
typedef struct {
    uif_menu_fn menu_shown;
    uif_obj_fn holomap_move;
    uif_refill_fn refill;
} uif_functions;

#endif
