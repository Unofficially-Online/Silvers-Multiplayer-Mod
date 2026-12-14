/* Own throttle, part: the constants and types of every part. */

/* ---- Constants of the model ---- */

#define OTHR_ZERO 1e-4
#define OTHR_ZERO_HOLD 0.5 /* s [F: 0x2cbe7e8, the ramp's hold at zero] */
#define OTHR_DIM 4u
#define OTHR_READY 4u
#define OTHR_LAMBDA 0.995
#define OTHR_P0 1e6 /* the step sizes are exact functions of the features: next to no prior */
#define OTHR_P_TRACE 1e9
#define OTHR_FAST 0.3 /* the fits' one-step error and step size: a short memory */
#define OTHR_RING 64u
#define OTHR_WINDOW 48u /* intents looked at: the grace plus the delay */
#define OTHR_GRACE_MIN 3u
#define OTHR_GRACE_MAX 12u
#define OTHR_REFUSE_HOLD 150u
#define OTHR_PATH_MAX 30u /* = OPRED_HORIZON_MAX */
#define OTHR_DV_MIN 0.5 /* m/s */
#define OTHR_ACCEL_MIN 0.2 /* m/s per tick: the simulated ship speeds up or slows down */
/* m/s: the lead's speed only below travel speeds (own_predict draws none above) */
#define OTHR_DV_SPEED_MAX 800.0
#define OTHR_RESP_REACHED 0.005 /* of the max speed: the response has reached the setpoint's speed */
/* ticks after the last pending input before a response that does not speed up ends */
#define OTHR_RESP_GRACE 15u
#define OTHR_RESP_MAX 900u /* ticks (30 s) a response lasts at most after its last pending input */
/* ---- Types ---- */

enum {
    OTHR_FIT_UP,
    OTHR_FIT_DOWN,
    OTHR_FIT_WHEEL,
    OTHR_FIT_AXIS,
    OTHR_FITS
};
enum {
    OTHR_BOOST,
    OTHR_TRAVEL,
    OTHR_CHANNELS
};
enum {
    OTHR_ABSTAIN_READ,
    OTHR_ABSTAIN_FLIGHT,
    OTHR_ABSTAIN_AUTOPILOT,
    OTHR_ABSTAIN_MATCH,
    OTHR_ABSTAIN_HIGHWAY,
    OTHR_ABSTAIN_ASSIST,
    OTHR_ABSTAINS
};
_Static_assert(OTHR_PATH_MAX == OPRED_HORIZON_MAX, "the motion path covers own_predict's horizon");
typedef struct {
    double w[OTHR_DIM], P[OTHR_DIM * OTHR_DIM], err, base;
    uint64_t samples, used;
} othr_fit;
/* The bank fields this reads (slot 1 the canonical bank, slots 2..N their stores: opred_bank_read). */
typedef struct {
    float s, desired, smoothed, lo, hi, step, m, linear_z, up, down;
    double hold_until;
    uint64_t autopilot;
    unsigned char flight, match, stop[2], highway;
} othr_bank;
/* One run of the setpoint through the pending records. */
typedef struct {
    double s, lo, hi, m, step, hold, smoothed, up, down, desired;
    unsigned char acc, dec, full_forward, boost_on, toggle;
    unsigned partial;
} othr_run;
/* What the HUD's own call saw at a tick (the simulation's answers). */
typedef struct {
    uint64_t tick;
    float actual, targeted;
    double mps;
    unsigned char boost, travel, valid;
} othr_obs;
typedef struct {
    uint64_t tick;
    unsigned char state, valid;
} othr_level;

/* ---- X4 facts and the hook's site (sites.h reads them; the tests too) ---- */

/* ---- X4 facts: the bank and the input IDs ---- */

#define OTHR_SETPOINT 0x2f4b75cu
#define OTHR_DESIRED 0x2f4b760u
#define OTHR_SMOOTHED 0x2f4b764u
#define OTHR_MIN 0x2f4b768u
#define OTHR_MAX 0x2f4b76cu
#define OTHR_STEP_LAST 0x2f4b774u
#define OTHR_HOLD_UNTIL 0x2f4b778u /* a double: game time */
#define OTHR_RAMP_BASE 0x2f4b780u
#define OTHR_MATCH 0x2f4b786u
#define OTHR_LINEAR_Z 0x2f4b790u
#define OTHR_FULL_STOP 0x2f4b7d0u
#define OTHR_AUTOPILOT 0x2f4b7d8u
#define OTHR_FLIGHT 0x2f4b828u
#define OTHR_HIGHWAY 0x6b661d0u
#define OTHR_RATE_UP 0x31be67cu
#define OTHR_RATE_DOWN 0x31be680u
#define OTHR_BOOST_TOGGLE 0x38f52d7u
#define OTHR_ID_STOP 0x7bu
#define OTHR_ID_TRAVEL 0x12fu
#define OTHR_ID_ACCELERATE 0xdu
#define OTHR_ID_DECELERATE 0xeu
#define OTHR_ID_FULL_FORWARD 0xfu
#define OTHR_ID_FULL_REVERSE 0x10u
#define OTHR_ID_BOOST 0x11u
#define OTHR_ID_INVERT 0x5au
#define OTHR_ID_MATCH 0x5bu
#define OTHR_ID_AXIS 4u
#define OTHR_ID_WHEEL 0xau

/* ---- GetPlayerSpeed's hook: the site and its state ---- */

/* The HUD's GetPlayerSpeed: its entry jumps to othr_speed_hook, which runs it through a trampoline on the
 * near page and replaces its first five answers on the Lua stack. The HUD's scripts see no global of the
 * probe's. */
#define OTHR_SPEED_RVA 0xb0c0a0u
#define OTHR_SPEED_PROLOGUE 6u /* push rbx (REX); push rbp; push rsi; push r15: no rip-relative bytes */
#define OTHR_PAGE 0x1000u
#define OTHR_STUB 0x20u
#define OTHR_MOTION_READY 30u

/* The response to an own throttle change (othr_resp, state.h). */
typedef struct {
    uint64_t last;
    double target;
    int active;
} othr_response;
/* The last call's answer, for the row (othr_last, sites.h). */
typedef struct {
    uint64_t tick;
    double s_sim, s_shown, t_sim, t_shown, actual_sim, actual_shown, mps_sim, mps_shown, dv;
    int b_sim, b_shown, tr_sim, tr_shown, valid;
    unsigned calls;
    double mps_lo, mps_hi, shown_lo, shown_hi;
    int resp;
    double resp_target;
} othr_answer;

/* The code this reads the meaning of (SHA-256 of the 9.00 bytes). */
static const struct {
    unsigned rva, size;
    const char *sha;
} othr_pin_table[] = {
        {0xb0c0a0u, 0x38eu,
         "61b187dcbf063f8453093a013fb57e1a927f95f21e83a8531e8f37088bab2646"}, /* GetPlayerSpeed: its eight answers */
        {0xd8c650u, 0x116u,
         "19362c7be9178685085334818e82a44c390bfeb02b1780a80770897a254fa30d"}, /* vfunc13: targeted */
        {0xd88fe0u, 0x55bu,
         "d30e434ac0bf2d4c61a5a06581240bf18a7560759775b206c42d690d611d8355"}, /* the ramp, the hold at zero */
        {0xd98251u, 0xc5u,
         "2bb54aeeb4c0e252007784343379134caa6e63c38195b146b9a15d879d6b0b77"}, /* vfunc33: the smoothing */
        {0xd872c0u, 0x21cu,
         "068423e11242eb2eba525e54d29e6e55babf25021d44dc3a2caea6053a4787f4"}, /* accelerate / decelerate */
        {0xd874dcu, 0x107u,
         "82ffe006c99a5af220ff2a47a9397284bab0fa98f18423eb60d6bc6c0cbf911c"}, /* full forward */
        {0xd877a7u, 0xc0u,
         "1a5c6f39cfc86f635e006a0a5bb09240197c515049d7b378c1852f83e6b9dfa3"}, /* boost: hold or toggle, the setpoint 1 */
        {0xd88469u, 0x75u, "c914d1350cd1e210ec0b503df24959e8ae45cf1c8ead4badbe77d8161121efa7"}, /* wheel */
        {0xd88314u, 0x155u,
         "0e923c9ab81e5f2c2eb590e9fe6fecc3f6fa73ce4d2060b7133f7ae0c84f4cad"}, /* throttle axis */
        {0xd954e7u, 0xf2u,
         "d9453b582a300ffd3fa992ae6c95555b895689d3df2284f7e0073501c2eebdb4"}, /* the key step */
        {0xea6730u, 0x31au,
         "08866f0485770090f2ba957feb0f01c9066e60997a6ab832c54386dd338648bd"}, /* the actual speed fraction */
        {0x6dd1d0u, 0x180u,
         "e80f1ea6d0bbe6540955185acb02e219e33180a9fde46efac88ade18e767aecc"}}; /* the forward speed */
#define OTHR_PINS (sizeof(othr_pin_table) / sizeof(*othr_pin_table))
