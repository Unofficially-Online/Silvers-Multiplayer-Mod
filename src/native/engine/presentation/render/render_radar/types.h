/* Render radar, part: the X4 facts, the modes and camera models, and the record of a camera
 * written in a call; it defines no variable and no function. */

/* ---- X4 facts ---- */

#define RRADAR_STOP_REASON 230u
#define RRADAR_CONTROLLER 0x20u          /* camera+0x20: its movement controller */
#define RRADAR_CONTROLLER_VT 0x2c2fb80u  /* U::FixedOffsetHoloMapCameraMovementController */
#define RRADAR_HOLOMAP 0x90u             /* controller+0x90 */
#define RRADAR_OFFSET 0xa0u              /* controller+0xa0: O (translation, x, y, z rows; 16 floats) */
#define RRADAR_HOLOMAP_VT 0x2c2cee0u     /* U::HoloMap */
#define RRADAR_BEHAVIOR 0x2c0u           /* holomap+0x2c0 */
#define RRADAR_BEHAVIOR_VT 0x2c2eca0u    /* U::RadarBehavior */
#define RRADAR_FOCUS 0x2e0u              /* holomap+0x2e0: the focus's runtime ID */
#define RRADAR_CENTRE 0x320u             /* holomap+0x320: the map centre (x, y, z, w floats) */
#define RRADAR_CAMERAS 2u
#define RRADAR_CHAIN_SHOWN 6u
#define RRADAR_MODEL_TOL 2e-3
#define RRADAR_TURN_MAX 0.5 /* rad per call: more is never written (as rdisp's snap angle per step) */
#define RRADAR_IMAGE_SIZE 0x6fa9000u
enum {
    RRADAR_OFF,
    RRADAR_ROTATE,
    RRADAR_OBSERVE,
    RRADAR_ROTATE_SIM
}; /* rotate_sim: 0.25.1's model (S only), A/B */
enum {
    RRADAR_MODEL_NONE,
    RRADAR_MODEL_YAW,
    RRADAR_MODEL_FULL,
    RRADAR_MODEL_HUNG
};
typedef struct {
    unsigned char *camera, *entries;
    unsigned count;
    int eye;
    rdisp_mark mark;
    unsigned char saved[RDISP_CHAIN_MAX][64], written[RDISP_CHAIN_MAX][64], eye_bytes[RDISP_EYE_BYTES];
} rradar_camera;
