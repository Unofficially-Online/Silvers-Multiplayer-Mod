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
