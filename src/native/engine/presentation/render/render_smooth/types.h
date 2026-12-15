/* ---- Limits and categories ---- */

#define RSM_ITEMS 4096u
#define RSM_HASH_BITS 13u
#define RSM_HASH (1u << RSM_HASH_BITS)
#define RSM_ZONES 4096u
#define RSM_NEAR_PER 256u
/* the display layers' reach (RDISP_FAR_M): farther objects are not moved between the steps, by design */
#define RSM_FAR_M 30000.0
#define RSM_FAR_ZONE_M 400000.0 /* a zone whose origin is farther than this is not walked */
#define RSM_TRACK 384u
#define RSM_BINS 33u
#define RSM_GAP_MS 250u
#define RSM_MOVE_M 0.001
#define RSM_MOVE_RAD 0.0001
enum {
    RSM_CAMT,
    RSM_CAMR,
    RSM_ZONE,
    RSM_FAR,
    RSM_NEAR,
    RSM_SHOT,
    RSM_CATS
};
static const char *const rsm_names[RSM_CATS] = {"cam_move", "cam_turn", "zone", "far", "near", "shot"};
typedef struct {
    uint64_t frames, still_frames, n, still, back, hist[RSM_BINS + 1];
    double err2, share_max, m_max, mrad_max;
} rsm_cat;
typedef struct {
    unsigned char *object, *parent;
    uint64_t id, drawn_seq;
    float sim[16], drawn[16];
    double dp[3], step_m, step_rad, dist;
    unsigned char cat, moving, turning, tracked, drawn_valid;
} rsm_obj;

/* ---- State (the MoveWorker; rsm_arm and rsm_status on the UI thread) ---- */

static int rsm_armed, rsm_valid;
static rsm_obj rsm_objs[2][RSM_ITEMS];
static uint32_t rsm_hash[2][RSM_HASH];
static unsigned rsm_count[2], rsm_gen, rsm_bank, rsm_tracked[RSM_CATS], rsm_objs_max;
static rsm_cat rsm_cats[RSM_CATS];
static unsigned char rsm_bytes[RDISP_CHAIN_MAX * RDISP_ENTRY];
/* the camera */
typedef struct {
    int valid, moving, turning, drawn_valid;
    unsigned char *camera, *zone;
    unsigned zi;
    rdisp_xf sim;
    double dp[3], step_m, step_rad, sector[3];
    float drawn[16];
    uint64_t drawn_seq;
} rsm_camera;
static rsm_camera rsm_cam;
/* the frames */
static uint64_t rsm_seq, rsm_frames[3], rsm_measured, rsm_clock_stalls, rsm_tick = UINT64_MAX;
static int rsm_have_last;
static double rsm_last_d, rsm_adv_sum;
static int64_t rsm_last_qpc;
static uint64_t rsm_samples, rsm_sample_fail, rsm_no_zone, rsm_capped, rsm_reparented, rsm_bank_changed,
        rsm_zones_seen, rsm_zones_far, rsm_shots_out;
static uint64_t rsm_sample_us, rsm_sample_us_sum, rsm_sample_us_max, rsm_frame_us, rsm_frame_us_sum,
        rsm_frame_us_max, rsm_frame_calls;
