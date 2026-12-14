/* players/input/pilot_predict: the constants, the kinds, the pose, model, offset and statistics records, a
 * slot ring entry and the slot record (both builds: the kept C parts, the tests and own_predict read
 * them). */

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
/* The model fit (model.h): a change near the limit estimate fits the limit, rising fast and settling
 * slowly; any other change fits the gain. */
#define PREDICT_SATURATED 0.9
#define PREDICT_RISE 0.5
#define PREDICT_SETTLE 0.05
#define PREDICT_GAIN_ALPHA 0.05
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
