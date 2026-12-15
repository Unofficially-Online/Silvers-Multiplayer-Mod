/* Shared display wide state. Keep one instance for C and Rust. */

/* 0 samples the camera zone, 1 also samples its chain and nearby zones, 2 only adds nearby zones. */
static int rdisp_wide_on = 2;
static struct {
    unsigned char *zone;
    rdisp_xf xf;
} rdisp_far_list[RDISP_FAR_ZONES]; /* rdisp_far_count, rdisp_far_items: sample.h, with the reset */
static double rdisp_far_eye[3]; /* the camera in the sector at the step */
static uint64_t rdisp_far_samples, rdisp_far_zones_max, rdisp_far_items_max, rdisp_far_walked,
        rdisp_far_capped, rdisp_far_beyond, rdisp_far_no_sector, rdisp_far_shots;
static unsigned rdisp_near_items;
static uint64_t rdisp_near_items_max, rdisp_near_capped;
