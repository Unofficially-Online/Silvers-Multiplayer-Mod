/* Shared display follow storage. */

static unsigned char rfol_saved[RDISP_CHAIN_MAX][64], rfol_written[RDISP_CHAIN_MAX][64],
        rfol_eye[RDISP_EYE_BYTES];
static unsigned char *rfol_entries, *rfol_camera;
static rdisp_mark rfol_mark;
static unsigned rfol_first, rfol_count;
static int rfol_open, rfol_eye_open;
