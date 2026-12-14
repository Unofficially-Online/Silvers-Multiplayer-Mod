/* Render midstep, part: the X4 facts, the tuning, the handshake's states and the function types; it
 * defines no variable and no function. */

/* ---- X4 facts and tuning ---- */

#define RMID_STOP_REASON 241u
#define RMID_WAIT_SITE 0x12ae895u /* main loop: call [WaitForSingleObject] (ff 15 d32), g_semSimDone, 16 ms */
#define RMID_WAIT_IAT 0x1bc14b0u
#define RMID_SEM_DONE 0x3d79108u
#define RMID_FRAME 0x6cf1578u /* the frame object FrameTick takes */
#define RMID_FRAME_FLAG 0x1e8u
#define RMID_FRAME_RENDER 0x1e4u
#define RMID_FRAME_COUNT 0x238u
#define RMID_FRAME_MS 0x228u
#define RMID_GFX_FLAGS 0x6adfbc0u
#define RMID_GFX_PENDING 0x40000u
#define RMID_LISTS 0x3d7cf10u
#define RMID_LISTS_STRIDE 0x16a9af0u
#define RMID_LIST_INDEX 0x6b66280u
#define RMID_VIDEO 0x6cf2a80u
#define RMID_VIDEO_QUEUE 0x2520u
#define RMID_MOVEWORKER 0x38f4ee8u
/* g_StreamlineHelper: [+0x30] its state, byte 0 on, 3 and 4 Reflex / DLSS-G */
#define RMID_STREAMLINE 0x6cf1908u
#define RMID_SL_NEW_TOKEN 0x6b662e0u /* slGetNewFrameToken (FrameTick 0xfa2db1: state+0x38, NULL) */
#define RMID_SL_TOKEN 0x38u
/* set with each new token; RenderView tags the frame's resources and clears it */
#define RMID_SL_FRAME 0x1060u
#define RMID_FRAMEGEN 0x6cf2bc8u
#define RMID_FRAMEGEN_ON 0x25e71au
#define RMID_THROTTLE 0x2f4b9d2u
#define RMID_APP_ACTIVE 0x38f52edu
#define RMID_SUSPENDED 0x38f52eeu
#define RMID_UNIVERSE 0x3d198f8u
#define RMID_CAMERAS 0x2c0u
#define RMID_CAMERA_COUNT 0x3c0u
#define RMID_SCRATCH 0x391d150u /* zeroed by the MoveWorker frame before the camera pre-pass (5 x 16 bytes) */
#define RMID_SCRATCH_BYTES 0x50u
#define RMID_FLUSH 0x1034530u
#define RMID_RESET 0xf46e20u
#define RMID_DESTROY 0x104cef0u
#define RMID_BEGIN 0xfa23a0u
#define RMID_DRAW 0xf9ff40u
#define RMID_PRESENT 0xfa2ba0u
#define RMID_PREPASS 0x97a160u
#define RMID_FLIP_MS 2000u
#define RMID_CAMERAS_MAX 64u
#define RMID_MARGIN_US 1000u /* adaptive: the room estimate's margin (predict_us; information only) */
#define RMID_BEHIND_PCT 5u /* adaptive: the last second's step rate this much under the tick rate: behind */
/* adaptive: the rate window, gate_tick_hz periods (one second), at most this many */
#define RMID_RATE_MAX 64u
#define RMID_RATE_MIN 8u /* adaptive: periods the window needs before it can say behind */
/* adaptive: a step whose own busy time is over this share of the tick: a stall step */
#define RMID_STALL_PCT 125u
#define RMID_BINS 400u /* present intervals: 0.25 ms bins up to 100 ms */
#define RMID_BIN_US 250u
enum {
    RMID_IDLE,
    RMID_PARKED,
    RMID_RENDER,
    RMID_READY,
    RMID_FLIPPED,
    RMID_DRAWING
};
typedef void (*rmid_void_fn)(void);
typedef void (*rmid_ptr_fn)(void *);
typedef unsigned char (*rmid_draw_fn)(void *, unsigned char);
typedef void (*rmid_present_fn)(void *, unsigned char, int);

/* ---- The pass stride's phases ---- */

#define RMID_PHASES 4u

/* ---- The pacing's shares (rmid_fits_paced) ---- */

#define RMID_SLACK_PCT 85u
#define RMID_FRONT_PCT 8u
#define RMID_COST_US 3000u
