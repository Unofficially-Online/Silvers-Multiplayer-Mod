/* Pilot predict, part: constants, the slot record and the state; the present mode's pins. */

#define PREDICT_RING 64u
#define PREDICT_HORIZON_MAX 30u
#define PREDICT_AXES 6u
#define PREDICT_DT gate_tick_dt()
#define PREDICT_MIN_SAMPLES 20u
#define PREDICT_OVERSHOOT 1.25
#define PREDICT_LINEAR_NOISE 0.5 /* m/s: float32 zone positions make finite differences this noisy far out */
#define PREDICT_ANGULAR_NOISE 1e-3 /* rad/s */
#define PREDICT_SNAP_POSITION 50.0 /* m */
#define PREDICT_SNAP_ANGLE 0.5 /* rad */
#define PREDICT_TAU_MAX_MS 2000u
#define PREDICT_BUCKETS 8u
#define PREDICT_STOP_REASON 101u /* 90-98 and 100 are taken */
#define PREDICT_VIEW_INDEX 0x38f4ee0u /* view-cache index on the MoveWorker (0x3de630, 0x979ef0) */
#define PREDICT_VIEW_CACHE 0xe0u
#define PREDICT_VIEW_STRIDE 0x80u
#define PREDICT_VIEW_BLOCK 0x28u
#define PREDICT_VIEW_POSITION 0.01 /* m: a pose block that differs more is not the simulated pose */
#define PREDICT_VIEW_ROTATION 1e-4
#define PREDICT_PRESENT_POSITION 200.0 /* m: larger offsets (travel drive) are shown simulated */
#define PREDICT_PRESENT_ANGLE 0.5 /* rad */
#define PREDICT_UNIVERSE 0x3d198f8u /* g_Universe; +0x3d0 the player camera */
#define PREDICT_PLAYER_CAMERA 0x3d0u
#define PREDICT_CAMERA_ATTACHED 0x770u /* the component the camera is attached to */
#define PREDICT_CAMERA_BLOCKS 0x8e8u /* view-block cache in use (camera+0x8e0 +8), cleared by 0x97a160 */
enum {
    PREDICT_OFF,
    PREDICT_OBSERVE,
    PREDICT_PRESENT
};
enum {
    PREDICT_MODEL,
    PREDICT_DEAD,
    PREDICT_NONE,
    PREDICT_DISPLAY,
    PREDICT_KINDS
};
typedef struct {
    double p[3], r[9];
} predict_pose; /* r rows: local x, y, z axes in parent coordinates */
typedef struct {
    double gain[PREDICT_AXES], up[PREDICT_AXES], down[PREDICT_AXES], corr[PREDICT_AXES];
    int sign[PREDICT_AXES];
    uint64_t samples[PREDICT_AXES], refused[PREDICT_AXES], flips;
} predict_model;
typedef struct {
    double p[3], r[3];
} predict_offset; /* parent-frame translation, local rotation vector */
typedef struct {
    uint64_t n;
    double sum, sq, max;
    uint64_t bucket[PREDICT_BUCKETS];
} predict_stat;
typedef struct {
    uint64_t tick, frame;
    unsigned valid, rates_valid, driven;
    predict_pose sim;
    double rates[PREDICT_AXES];
    float native[8]; /* the bank's own velocity fields +0x40..+0x5f, frame unknown */
    unsigned predicted;
    uint64_t made, pframe;
    predict_pose made_pose[PREDICT_KINDS];
} predict_entry;
typedef struct {
    unsigned enabled, have_end, applied_known;
    predict_model model;
    predict_entry ring[PREDICT_RING];
    predict_offset correction;
    predict_pose end, display;
    double end_rates[PREDICT_AXES];
    uint64_t end_tick, display_tick;
    LONG64 applied_prev[2];
    predict_stat pos[PREDICT_KINDS], ang[PREDICT_KINDS];
    uint64_t samples, bad_reads, frame_changes, resets, snaps, undriven, predictions, missing_records,
            checked, skipped;
    double last_pos, last_ang;
    /* Present-mode precondition (read only, every tick) and this tick's handover to slot 10. */
    uint64_t view_ok, view_mismatch, view_shared, view_missing, view_parent, present_bounds;
    double view_deviation;
    unsigned present_ready;
    uint64_t present_tick;
    float present_sim[12], present_shown[12];
} predict_slot;
static const double predict_pos_edges[PREDICT_BUCKETS - 1] = {0.01, 0.03, 0.1, 0.3, 1.0, 3.0, 10.0};
static const double predict_ang_edges[PREDICT_BUCKETS - 1] = {1e-4, 3e-4, 1e-3, 3e-3, 1e-2, 3e-2, 1e-1};
static predict_slot predict_slots[PILOT_SLOTS];
static int predict_mode, predict_armed;
static unsigned predict_horizon, predict_tau_ms;
static uint64_t predict_frames, predict_last_tick, predict_raw_rows;
static volatile LONG64 predict_failures;
static const char *predict_stage = "off";
/* The present mode's pins, checked once at arm: the render walk's cached transform, the camera-table reader
 * and the MoveWorker's publish of the view index. The slot-10 entry is the render RNG split's pin. */
static const struct {
    unsigned rva, size;
    const char *sha;
} predict_pin_list[3] = {
        {0x3de630u, 0x7e5u, "c76f237791494750478ffd518026d62295ce3177c1d958b85782b8cd9b08220f"},
        {0x979ef0u, 0x264u, "81de8348fb8fc02d3c34c7a8a35b225a0c29b0a1b2ac668597f57da80ecd88ca"},
        {0xef41e0u, 0x117u, "7447a23fa34bdce6a2c01762d8ad55f4642fcd8445e8cb4c1976899dd4beb70b"}};
static int predict_pins_checked; /* 0 unchecked, 1 verified, -1 refused */
static int predict_pins(void) {
    if (!predict_pins_checked) {
        predict_pins_checked = 1;
        for (unsigned i = 0; i < sizeof(predict_pin_list) / sizeof(*predict_pin_list); i++) {
            if (!hash_ok(X4P(predict_pin_list[i].rva), predict_pin_list[i].size, predict_pin_list[i].sha)) {
                predict_pins_checked = -1;
            }
        }
    }
    return predict_pins_checked == 1;
}
/* Open slot-10 substitution (MoveWorker only). */
static unsigned char *predict_present_block;
static float predict_present_saved[16], predict_present_written[16];
static int predict_present_open;
/* Read-only camera diagnostics in slot 6 (stage 2 and view questions). */
static uint64_t predict_camera_samples, predict_camera_cached, predict_camera_on_ship,
        predict_camera_unreadable;
static uint64_t predict_present_calls, predict_present_applied, predict_present_restored,
        predict_present_foreign, predict_present_stale, predict_present_refused;
static volatile LONG64 predict_present_failures;
