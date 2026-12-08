/* Render radar, part: the state, the pins and vtable slots checked, the failure, and an
 * object's vtable as an image offset. */

/* ---- State ---- */

/* The mode and the checks: the main thread at arming and at the gate tick. */
static int rradar_mode, rradar_armed, rradar_pending, rradar_pins_checked, rradar_restored = 1,
                                                                           rradar_lag_on = 1;
static volatile LONG rradar_active;
static volatile LONG64 rradar_failures;
static volatile int rradar_open;
static volatile DWORD rradar_open_thread;
static const char *rradar_stage = "off", *rradar_why = "-";
/* The banks written in this call: the MoveWorker inside slot 10. */
static rradar_camera rradar_cameras[RRADAR_CAMERAS];
static unsigned rradar_camera_count;
/* The last radar camera seen (the status names it). */
static struct {
    unsigned index, count, zone_at, chain_n;
    int model;
    unsigned char *camera, *anchor, *holomap, *zone, *ship;
    uint32_t anchor_vt, chain_vt[RRADAR_CHAIN_SHOWN];
    uint64_t focus;
} rradar_seen;
/* Counters, maxima and residuals: the MoveWorker; the status reads them unlocked (diagnostic). */
static uint64_t rradar_calls, rradar_idle, rradar_found, rradar_no_focus, rradar_table, rradar_frame_miss,
        rradar_level, rradar_identity;
static uint64_t rradar_yaw, rradar_full_model, rradar_miss, rradar_rehung, rradar_written, rradar_restores,
        rradar_eye, rradar_foreign;
static uint64_t rradar_cached, rradar_full, rradar_nested, rradar_lag, rradar_refill, rradar_other,
        rradar_big, rradar_hung, rradar_hung_whole;
static int rradar_whole = 1; /* a hung radar last turned by the whole rotation, not the heading alone */
static double rradar_lag_max, rradar_other_max, rradar_big_max;
static double rradar_residual_last, rradar_residual_max, rradar_centre_err_max, rradar_d_last, rradar_d_max;
static rdisp_stat rradar_d;

/* ---- Pins ---- */

static const struct {
    unsigned rva, size;
    const char *sha;
} rradar_pin_table[] = {
        {0xda1f50u, 0x458u,
         "a5a4e7394af3fbacec95c3273e9e8c93a0e3f2937362a50a79edb4e2280c4057"}, /* the controller's transform */
        {0x97a300u, 0x3dcu,
         "f494c5a2d068a5be0bdf2897a6def0ad99b378c609919e47a7fdc8452374950d"}, /* Camera::GetOffset */
        {0xdf9f10u, 0x106u,
         "2238f53ae3c3c181eb5ac455e289b3048a13f90e68dc9cf29c53bc5fcfb1f614"}, /* RadarBehavior vfunc13: the reference */
        {0xdfa040u, 0x33u,
         "7a9592c97fd7bca17e1cd828cdaea79b590849611202d1f979cf7123097921e4"}}; /* RadarBehavior vfunc24: the axis test */
/* Vtable slots (relocated pointers: compared with image + the target). */
static const struct {
    unsigned slot, target;
} rradar_slot_table[] = {{RRADAR_CONTROLLER_VT + 49u * 8u, 0xda1f50u},
                         {RRADAR_BEHAVIOR_VT + 13u * 8u, 0xdf9f10u},
                         {RRADAR_BEHAVIOR_VT + 24u * 8u, 0xdfa040u},
                         {RRADAR_HOLOMAP_VT + 674u * 8u, 0xe18f30u}};
static int rradar_pins(void) {
    if (!rradar_pins_checked) {
        int ok = image != NULL;
        for (unsigned i = 0; ok && i < sizeof(rradar_pin_table) / sizeof(*rradar_pin_table); i++) {
            ok = hash_ok(X4P(rradar_pin_table[i].rva), rradar_pin_table[i].size, rradar_pin_table[i].sha);
        }
        for (unsigned i = 0; ok && i < sizeof(rradar_slot_table) / sizeof(*rradar_slot_table); i++) {
            unsigned char *at = NULL;
            ok = sample_read(X4P(rradar_slot_table[i].slot), &at, 8) &&
                 at == X4P(rradar_slot_table[i].target);
        }
        rradar_pins_checked = ok ? 1 : -1;
    }
    return rradar_pins_checked == 1;
}
static int rradar_fail(const char *why) {
    if (!strcmp(rradar_why, "-")) {
        rradar_why = why;
    }
    rradar_stage = "failed";
    InterlockedIncrement64(&rradar_failures);
    return 0;
}
/* An object's vtable as an image offset (0 when it is not in the image). */
static uint32_t rradar_vt(const unsigned char *object) {
    uintptr_t vt = 0;
    if (!object || !image || !sample_read(object, &vt, 8) || vt < (uintptr_t)image ||
        X4R(vt) >= RRADAR_IMAGE_SIZE) {
        return 0;
    }
    return (uint32_t)(X4R(vt));
}
