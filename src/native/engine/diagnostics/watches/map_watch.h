/* Map watch: what this client's map and player camera show, one MAP_WATCH row a step (diagnostic).
 * It tells whether a client's map or view moved in a step where only another player flew.
 * Use it with the mapslew and mapsway action tests: one player sits still while the other steers hard.
 * Turn on: native_gate_map_watch = true, off by default. The probe arms it at its first row.
 * Limits: client local and read only. Nothing of it enters the digest.
 * History: docs/native/history/map_watch.md */

/* How it works.
 * Each step the row reads the map's focus, centre, rotation and distance with their targets, the map's input
 * globals, the player camera and its chain of movement links, and the first head link's pose. In slot 10 of
 * each drawn frame the render side counts how often the map camera's and the player camera's drawn banks
 * changed, and the largest head pose; the row reports and resets those counts. */

/* Entry points (callers named).
 * The gate.* methods are in diagnostics/watches/lua/map_watch_lua.h.
 *   lua_map_watch_arm(on)   the probe arms it at its first row
 *   mwatch_render()         presentation/render/render_rng.h, slot 10 of each drawn frame: banks, head
 *   mwatch_row(out, size)   lua_map_watch, every step from the probe: one row */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_map_watch   diagnostic, off: true logs a MAP_WATCH row every step, with ship headings
 *   Stop reason: none.
 *   Status: mwatch_row, the MAP_WATCH row; the mapslew and mapsway action tests parse its keys. */

/* ---- The head's pose ---- */

#define MWATCH_HMI 0x2f4b9c8u /* float: the option Head Movement Intensity (config cockpitcamerascale) */
#define MWATCH_HEAD_POSE 0x20u /* a CockpitHead link: its own pose (position, then three rotation rows) */
/* The head in drawn frames since the last row: render thread writes, mwatch_row reads and resets. */
static uint64_t mwatch_head_moved;
static double mwatch_head_um, mwatch_head_urad;
static float mwatch_head_prev[16];
/* A head link's pose: its move (um) and turn (urad) from the identity. */
static void mwatch_head_pose(const unsigned char *head, float pose[16], double *um, double *urad) {
    *um = *urad = 0;
    memset(pose, 0, 64);
    if (!sample_read(head + MWATCH_HEAD_POSE, pose, 64)) {
        return;
    }
    *um = sqrt((double)pose[0] * pose[0] + (double)pose[1] * pose[1] + (double)pose[2] * pose[2]) * 1e6;
    double c = ((double)pose[4] + pose[9] + pose[14] - 1.0) / 2.0;
    if (c > 1) {
        c = 1;
    }
    if (c < -1) {
        c = -1;
    }
    *urad = acos(c) * 1e6;
}

/* ---- The universe's cameras and the map: X4 facts and state ---- */

#define MWATCH_UNIVERSE 0x3d198f8u
#define MWATCH_CAMERA 0x3d0u
#define MWATCH_LIST 0x2c0u
#define MWATCH_LIST_COUNT 0x3c0u
#define MWATCH_LIST_MAX 32u
#define MWATCH_CONTROLLER 0x20u
#define MWATCH_MAP_CONTROLLER_VT 0x2c3fba0u /* U::HoloMapCameraMovementController */
#define MWATCH_HOLOMAP 0x90u
#define MWATCH_READ_BANK 0x38f4ee0u /* the MoveWorker's read bank (presentation/render/render_display.h) */
static int mwatch_armed; /* the probe's arming (UI thread) */
static uint64_t mwatch_rows, mwatch_none; /* rows made; rows without a map (UI thread) */
static uint32_t mwatch_vt(const unsigned char *object);

/* ---- Drawn frames (slot 10) ---- */

/* The map camera's drawn bank (r10=): frames, changed, written by a display layer, by the radar, the largest
 * change. Render thread writes; mwatch_row reads and resets the largest change. No lock. */
static uint64_t mwatch_r10_frames, mwatch_r10_changed, mwatch_r10_others, mwatch_r10_radar;
/* The player camera's drawn bank, the cockpit view (p10=): frames, changed, the largest change. */
static uint64_t mwatch_p10_frames, mwatch_p10_changed;
static double mwatch_p10_max;
static unsigned char mwatch_p10_prev[RDISP_CHAIN_MAX * RDISP_ENTRY];
static unsigned mwatch_p10_prev_count;
/* The largest change of an entry between two banks, translations in km; 1e9 when an entry's key differs. */
static double mwatch_bank_change(const unsigned char *a, const unsigned char *b, unsigned count) {
    double most = 0;
    for (unsigned i = 0; i < count; i++) {
        float x[16], y[16];
        rdisp_entry_pose(a, i, x);
        rdisp_entry_pose(b, i, y);
        if (rdisp_entry_key(a, i) != rdisp_entry_key(b, i)) {
            return 1e9;
        }
        for (unsigned j = 0; j < 16; j++) {
            double d = fabs((double)x[j] - (double)y[j]);
            if (j < 3) {
                d /= 1000.0; /* translations in km */
            }
            if (d > most) {
                most = d;
            }
        }
    }
    return most;
}
/* The map camera's bank in the frame before, and its largest change since the last row. */
static double mwatch_r10_max;
static unsigned char mwatch_r10_prev[RDISP_CHAIN_MAX * RDISP_ENTRY];
static unsigned mwatch_r10_prev_count;
static unsigned char *mwatch_r10_prev_camera;
/* Slot 10 of each drawn frame, every display swap in place, before X4's render. */
static void mwatch_render(void) {
    if (!mwatch_armed || !image) {
        return;
    }
    unsigned char *universe = NULL, *player = NULL;
    uint64_t cameras = 0;
    unsigned bank = 2;
    if (!sample_read(X4P(MWATCH_UNIVERSE), &universe, 8) || !universe ||
        !sample_read(universe + MWATCH_LIST_COUNT, &cameras, 8) || cameras > MWATCH_LIST_MAX ||
        !sample_read(X4P(MWATCH_READ_BANK), &bank, 4) || bank > 1) {
        return;
    }
    sample_read(universe + MWATCH_CAMERA, &player, 8);
    if (player) {
        unsigned char *entries = NULL, *anchor = NULL;
        uint64_t count = 0;
        unsigned char bytes[RDISP_CHAIN_MAX * RDISP_ENTRY];
        if (rdisp_table_of(player, bank, &entries, &count, &anchor) &&
            sample_read(entries, bytes, (size_t)count * RDISP_ENTRY)) {
            ++mwatch_p10_frames;
            if (count == mwatch_p10_prev_count) {
                const double most = mwatch_bank_change(bytes, mwatch_p10_prev, (unsigned)count);
                if (most > 1e-5) {
                    ++mwatch_p10_changed;
                }
                if (most < 1e8 && most > mwatch_p10_max) {
                    mwatch_p10_max = most;
                }
            }
            memcpy(mwatch_p10_prev, bytes, (size_t)count * RDISP_ENTRY);
            mwatch_p10_prev_count = (unsigned)count;
        }
        unsigned char *link = NULL;
        sample_read(player + 0x20, &link, 8);
        for (unsigned n = 0; link && n < 64; n++) {
            if (mwatch_vt(link) == PWCAM_HEAD_VTABLE) {
                float pose[16];
                double um, urad;
                mwatch_head_pose(link, pose, &um, &urad);
                if (um > mwatch_head_um) {
                    mwatch_head_um = um;
                }
                if (urad > mwatch_head_urad) {
                    mwatch_head_urad = urad;
                }
                if (memcmp(pose, mwatch_head_prev, 64)) {
                    ++mwatch_head_moved;
                    memcpy(mwatch_head_prev, pose, 64);
                }
                break;
            }
            if (!sample_read(link + 0x80, &link, 8)) {
                break;
            }
        }
    }
    for (uint64_t c = 0; c < cameras; c++) {
        unsigned char *camera = NULL, *controller = NULL, *entries = NULL, *anchor = NULL;
        uint64_t count = 0;
        unsigned char bytes[RDISP_CHAIN_MAX * RDISP_ENTRY];
        if (!sample_read(universe + MWATCH_LIST + 8 * c, &camera, 8) || !camera || camera == player) {
            continue;
        }
        if (!sample_read(camera + MWATCH_CONTROLLER, &controller, 8) ||
            mwatch_vt(controller) != MWATCH_MAP_CONTROLLER_VT) {
            continue;
        }
        if (!rdisp_table_of(camera, bank, &entries, &count, &anchor) ||
            !sample_read(entries, bytes, (size_t)count * RDISP_ENTRY)) {
            return;
        }
        ++mwatch_r10_frames;
        for (unsigned n = 0; n < rdisp_other_open; n++) {
            if (rdisp_others[n].camera == camera) {
                ++mwatch_r10_others;
            }
        }
        for (unsigned n = 0; n < rradar_camera_count; n++) {
            if (rradar_cameras[n].camera == camera) {
                ++mwatch_r10_radar;
            }
        }
        if (camera == mwatch_r10_prev_camera && count == mwatch_r10_prev_count) {
            double most = 0;
            for (unsigned i = 0; i < count; i++) {
                float a[16], b[16];
                rdisp_entry_pose(bytes, i, a);
                rdisp_entry_pose(mwatch_r10_prev, i, b);
                for (unsigned j = 0; j < 16; j++) {
                    double d = fabs((double)a[j] - (double)b[j]);
                    if (j < 3) {
                        d /= 1000.0; /* translations in km */
                    }
                    if (d > most) {
                        most = d;
                    }
                }
            }
            if (most > 1e-5) {
                ++mwatch_r10_changed;
            }
            if (most > mwatch_r10_max) {
                mwatch_r10_max = most;
            }
        }
        memcpy(mwatch_r10_prev, bytes, (size_t)count * RDISP_ENTRY);
        mwatch_r10_prev_count = (unsigned)count;
        mwatch_r10_prev_camera = camera;
        return;
    }
}

/* ---- The row ---- */

/* An object's vtable RVA in X4's image, 0 when unreadable or outside it. */
static uint32_t mwatch_vt(const unsigned char *object) {
    uintptr_t vt = 0;
    if (!object || !image || !sample_read(object, &vt, 8) || vt < (uintptr_t)image || X4R(vt) >= 0x6fa9000u) {
        return 0;
    }
    return (uint32_t)(X4R(vt));
}
/* One MAP_WATCH row: the map, its input, the player camera, the head, the drawn-frame counts. */
static int mwatch_row(char *out, size_t capacity) {
    unsigned char *universe = NULL, *player = NULL;
    uint64_t cameras = 0;
    if (!mwatch_armed || !image || !sample_read(X4P(MWATCH_UNIVERSE), &universe, 8) || !universe ||
        !sample_read(universe + MWATCH_LIST_COUNT, &cameras, 8) || cameras > MWATCH_LIST_MAX) {
        return 0;
    }
    sample_read(universe + MWATCH_CAMERA, &player, 8);
    int n = 0, more;
    unsigned char *map_camera = NULL, *holomap = NULL;
    unsigned index = 0;
    for (uint64_t c = 0; c < cameras && !holomap; c++) {
        unsigned char *camera = NULL, *controller = NULL;
        if (!sample_read(universe + MWATCH_LIST + 8 * c, &camera, 8) || !camera || camera == player) {
            continue;
        }
        if (!sample_read(camera + MWATCH_CONTROLLER, &controller, 8) ||
            mwatch_vt(controller) != MWATCH_MAP_CONTROLLER_VT) {
            continue;
        }
        if (sample_read(controller + MWATCH_HOLOMAP, &holomap, 8) && holomap) {
            map_camera = camera;
            index = (unsigned)c;
        }
    }
    if (holomap) {
        uint64_t focus = 0;
        float centre[4] = {0}, target[4] = {0}, rot[12] = {0}, rot_target[12] = {0}, dist[2] = {0};
        unsigned char flag = 0;
        sample_read(holomap + 0x2e0, &focus, 8);
        sample_read(holomap + 0x320, centre, 16);
        sample_read(holomap + 0x330, target, 16);
        sample_read(holomap + 0x360, rot, 48);
        sample_read(holomap + 0x390, rot_target, 48);
        sample_read(holomap + 0x3dc, dist, 8);
        sample_read(holomap + 0x454, &flag, 1);
        more = snprintf(
                out + n, capacity - (size_t)n,
                "map=%u focus=%llx c=%.1f,%.1f,%.1f ct=%.1f,%.1f,%.1f rz=%.5f,%.5f,%.5f rzt=%.5f,%.5f,%.5f "
                "rx=%.5f,%.5f,%.5f d=%.1f/%.1f f454=%u",
                index, (unsigned long long)focus, centre[0], centre[1], centre[2], target[0], target[1],
                target[2], rot[8], rot[9], rot[10], rot_target[8], rot_target[9], rot_target[10], rot[0],
                rot[1], rot[2], dist[0], dist[1], flag);
        if (more < 0 || (size_t)more >= capacity - (size_t)n) {
            return 0;
        }
        n += more;
        unsigned bank = 2;
        unsigned char *entries = NULL, *anchor = NULL;
        uint64_t count = 0;
        float e1[16];
        if (sample_read(X4P(MWATCH_READ_BANK), &bank, 4) && bank <= 1 &&
            rdisp_table_of(map_camera, bank, &entries, &count, &anchor) &&
            sample_read(entries + RDISP_ENTRY + RDISP_ENTRY_POSE, e1, 64)) {
            more = snprintf(out + n, capacity - (size_t)n, " e1=%.2f,%.2f,%.2f/%.5f,%.5f,%.5f anchor=%x",
                            e1[0], e1[1], e1[2], e1[12], e1[13], e1[14], mwatch_vt(anchor));
            if (more < 0 || (size_t)more >= capacity - (size_t)n) {
                return 0;
            }
            n += more;
        }
    } else {
        more = snprintf(out + n, capacity - (size_t)n, "map=-");
        if (more < 0 || (size_t)more >= capacity - (size_t)n) {
            return 0;
        }
        n += more;
        ++mwatch_none;
    }
    float ranges[6] = {0};
    unsigned char states[8] = {0};
    /* each by its own RVA: the hotfix keeps these globals in another order (docs/X4-BUILDS.md) */
    static const uint32_t range_rva[6] = {0x38f4d80u, 0x38f4d84u, 0x38f4d88u,
                                          0x38f4d8cu, 0x38f4d90u, 0x38f4d94u};
    static const uint32_t state_rva[8] = {0x38f4dacu, 0x38f4dadu, 0x38f4daeu, 0x38f4dafu,
                                          0x38f4db0u, 0x38f4db1u, 0x38f4db2u, 0x38f4db3u};
    for (unsigned i = 0; i < 6; i++) {
        sample_read(X4P(range_rva[i]), &ranges[i], 4);
    }
    for (unsigned i = 0; i < 8; i++) {
        sample_read(X4P(state_rva[i]), &states[i], 1);
    }
    more = snprintf(out + n, capacity - (size_t)n,
                    " in=%g,%g,%g,%g,%g,%g keys=%02x%02x%02x%02x%02x%02x%02x%02x", ranges[0], ranges[1],
                    ranges[2], ranges[3], ranges[4], ranges[5], states[0], states[1], states[2], states[3],
                    states[4], states[5], states[6], states[7]);
    if (more < 0 || (size_t)more >= capacity - (size_t)n) {
        return 0;
    }
    n += more;
    if (player) {
        int mode = -1;
        float zoom = 0, fov = 0;
        float e1[16];
        unsigned bank = 2;
        unsigned char *entries = NULL, *anchor = NULL;
        uint64_t count = 0;
        sample_read(player + 0x868, &mode, 4);
        sample_read(player + 0x878, &zoom, 4);
        sample_read(player + 0x85c, &fov, 4);
        /* the camera's chain of movement links, and how many are effects' shakes */
        unsigned links = 0, shakes = 0;
        unsigned char *link = NULL;
        sample_read(player + 0x20, &link, 8);
        while (link && links < 64) {
            ++links;
            if (mwatch_vt(link) == 0x2bae680u) {
                ++shakes;
            }
            if (!sample_read(link + 0x80, &link, 8)) {
                break;
            }
        }
        more = snprintf(out + n, capacity - (size_t)n, " chain=%u/%u cam=%d/%.5f/%.5f", links, shakes, mode,
                        zoom, fov);
        if (more < 0 || (size_t)more >= capacity - (size_t)n) {
            return 0;
        }
        n += more;
        if (sample_read(X4P(MWATCH_READ_BANK), &bank, 4) && bank <= 1 &&
            rdisp_table_of(player, bank, &entries, &count, &anchor) &&
            sample_read(entries + RDISP_ENTRY + RDISP_ENTRY_POSE, e1, 64)) {
            more = snprintf(out + n, capacity - (size_t)n, " pe1=%.3f,%.3f,%.3f/%.5f,%.5f,%.5f", e1[0], e1[1],
                            e1[2], e1[12], e1[13], e1[14]);
            if (more < 0 || (size_t)more >= capacity - (size_t)n) {
                return 0;
            }
            n += more;
        }
    }
    {
        float hmi = -1;
        char heads[40];
        size_t h = 0;
        double um = 0, urad = 0;
        unsigned char *link = NULL;
        sample_read(X4P(MWATCH_HMI), &hmi, 4);
        heads[0] = 0;
        if (player) {
            sample_read(player + 0x20, &link, 8);
        }
        for (unsigned i = 0; link && i < 64; i++) {
            if (mwatch_vt(link) == PWCAM_HEAD_VTABLE) {
                unsigned char *owner = NULL;
                const unsigned k = sample_read(link + HOWN_OWNER, &owner, 8) ? hown_slot_of(owner) : 0;
                if (!h) {
                    float pose[16];
                    mwatch_head_pose(link, pose, &um, &urad);
                }
                if (h + 4 < sizeof(heads)) {
                    h += (size_t)snprintf(heads + h, sizeof(heads) - h, "%s%c", h ? "+" : "",
                                          k ? (char)('0' + (k % 10)) : '?');
                }
            }
            if (!sample_read(link + 0x80, &link, 8)) {
                break;
            }
        }
        more = snprintf(out + n, capacity - (size_t)n,
                        " hmi=%.2f head=%s hp=%.0f/%.0f hmax=%.0f/%.0f/%llu ui=%lld/%lld/%lld/%lld seat=%ld",
                        hmi, h ? heads : "0", um, urad, mwatch_head_um, mwatch_head_urad,
                        (unsigned long long)mwatch_head_moved,
                        (long long)InterlockedExchange64(&fpcb_uiw_calls, 0),
                        (long long)InterlockedExchange64(&fpcb_uiw_um, 0),
                        (long long)InterlockedExchange64(&fpcb_uiw_urad, 0),
                        (long long)InterlockedExchange64(&fpcb_uiw_kept_um, 0),
                        (long)InterlockedCompareExchange(&fpcb_at_seat, 0, 0));
        if (more < 0 || (size_t)more >= capacity - (size_t)n) {
            return 0;
        }
        n += more;
        mwatch_head_um = mwatch_head_urad = 0;
        mwatch_head_moved = 0;
    }
    more = snprintf(out + n, capacity - (size_t)n, " r10=%llu/%llu/%llu/%llu/%.6f p10=%llu/%llu/%.6f",
                    (unsigned long long)mwatch_r10_frames, (unsigned long long)mwatch_r10_changed,
                    (unsigned long long)mwatch_r10_others, (unsigned long long)mwatch_r10_radar,
                    mwatch_r10_max, (unsigned long long)mwatch_p10_frames,
                    (unsigned long long)mwatch_p10_changed, mwatch_p10_max);
    if (more < 0 || (size_t)more >= capacity - (size_t)n) {
        return 0;
    }
    n += more;
    mwatch_r10_max = 0;
    mwatch_p10_max = 0;
    ++mwatch_rows;
    return n;
}
