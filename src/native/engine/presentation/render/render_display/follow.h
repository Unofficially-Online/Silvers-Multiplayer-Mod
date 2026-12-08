/* Render display, part: the camera follows the presented own ship (own-ship prediction). */

/* ---- The camera follows the presented own ship (own-ship prediction, every slot 10 call) ---- */

/* When a ship the predictor swapped is in the camera's chain (key k), every entry from k+1 up and the root
 * becomes G M_X, G = (M_k S'_k) M_(k+1)^-1: the camera hangs under the drawn ship, so the pilot and the world
 * are drawn where the cockpit is. Skipped when stage 2 or 3 wrote the bank; put back after the original. */
static unsigned char rfol_saved[RDISP_CHAIN_MAX][64], rfol_written[RDISP_CHAIN_MAX][64],
        rfol_eye[RDISP_EYE_BYTES];
static unsigned char *rfol_entries, *rfol_camera;
static rdisp_mark rfol_mark;
static unsigned rfol_first, rfol_count;
static int rfol_open, rfol_eye_open;
static int rfol_written_entry(unsigned i) {
    return i == 0 || i > rfol_first;
}
static int rdisp_follow_enter(int displayed) {
    if (!opred_open) {
        return 0;
    }
    if (displayed && rdisp_cam_open_count) {
        ++opred_follow_rdisp;
        return 0;
    }
    if (rfol_open) {
        InterlockedIncrement64(&opred_failures);
        opred_stage = "follow_nested";
        return 0;
    }
    unsigned bank = 2;
    unsigned char *camera, *table, *entries, *anchor;
    uint64_t count;
    unsigned char bytes[RDISP_CHAIN_MAX * RDISP_ENTRY];
    if (!image || !sample_read(X4P(RDISP_VIEW_INDEX), &bank, 4) || bank > 1 ||
        !rdisp_table(bank, &camera, &table, &entries, &count, &anchor) ||
        !sample_read(entries, bytes, (size_t)count * RDISP_ENTRY) || rdisp_entry_key(bytes, 0) ||
        rdisp_entry_key(bytes, 1) != anchor) {
        ++opred_follow_table;
        return 0;
    }
    unsigned k = 0, slot = 0;
    for (unsigned i = 1; i + 1 < count && !k; i++) {
        unsigned char *key = rdisp_entry_key(bytes, i);
        for (unsigned j = 0; j < PILOT_SLOTS; j++) {
            if (opred_open_at[j] && opred_open_object[j] == key) {
                k = i;
                slot = j;
                break;
            }
        }
    }
    if (!k) {
        ++opred_follow_outside;
        return 0;
    }
    unsigned char *parent = NULL;
    float f[16];
    rdisp_xf mk, mp, shown, mp_new, mp_inv, g;
    memcpy(f, opred_blocks[slot], 64);
    if (!sample_read(rdisp_vc(rdisp_entry_key(bytes, k), bank), &parent, 8) ||
        parent != rdisp_entry_key(bytes, k + 1) || !rdisp_finite(f)) {
        ++opred_follow_parent;
        return 0;
    }
    rdisp_xf_from(f, &shown);
    rdisp_entry_pose(bytes, k, f);
    rdisp_xf_from(f, &mk);
    rdisp_entry_pose(bytes, k + 1, f);
    rdisp_xf_from(f, &mp);
    for (unsigned i = 0; i < count; i++) {
        rdisp_entry_pose(bytes, i, f);
        if (!rdisp_finite(f)) {
            ++opred_follow_table;
            return 0;
        }
    }
    if (!rdisp_inverse(&mp, &mp_inv)) {
        ++opred_follow_parent;
        return 0;
    }
    rdisp_compose(&mk, &shown, &mp_new);
    rdisp_compose(&mp_new, &mp_inv, &g);
    int render = InterlockedCompareExchange(&rf_frame_open, 0, 0) != 0;
    if (!render) {
        uint64_t blocks = 0;
        if (sample_read(camera + RDISP_CAMERA_BLOCKS, &blocks, 8) && blocks) {
            ++opred_follow_cached;
        }
    }
    rfol_first = k;
    rfol_count = (unsigned)count;
    rdisp_xf above[RDISP_CHAIN_MAX];
    int carried = rdisp_chain_above(bytes, (unsigned)count, k, &mp_new, bank, above);
    if (carried < 0) {
        ++opred_follow_parent;
        return 0;
    }
    for (unsigned i = 0; i < rfol_count; i++) {
        if (!rfol_written_entry(i)) {
            continue;
        }
        rdisp_xf m, out;
        rdisp_entry_pose(bytes, i, f);
        rdisp_xf_from(f, &m);
        if (carried) {
            out = above[i];
        } else {
            rdisp_compose(&g, &m, &out);
        }
        memcpy(rfol_saved[i], f, 64);
        rdisp_xf_to(&out, f);
        memcpy(rfol_written[i], f, 64);
    }
    rfol_eye_open = render && sample_read(camera + RDISP_EYE, rfol_eye, RDISP_EYE_BYTES);
    rdisp_mark_set(&rfol_mark, camera, entries, anchor, bank, rfol_count, bytes);
    for (unsigned i = 0; i < rfol_count; i++) {
        if (rfol_written_entry(i)) {
            rdisp_mark_pose(&rfol_mark, i, rfol_written[i]);
        }
    }
    for (unsigned i = 0; i < rfol_count; i++) {
        if (rfol_written_entry(i)) {
            memcpy(entries + i * RDISP_ENTRY + RDISP_ENTRY_POSE, rfol_written[i], 64);
        }
    }
    rfol_entries = entries;
    rfol_camera = camera;
    rfol_open = 1;
    ++opred_follow_written;
    return 1;
}
/* After the original (also on unwind; before rdisp_leave): the bank back, in a render-only frame the eye too.
 */
static void rdisp_follow_leave(int entered) {
    if (!entered || !rfol_open) {
        return;
    }
    if (!rdisp_mark_kept(&rfol_mark)) {
        ++opred_follow_replaced; /* X4 replaced it in this call (a view change): X4's, whole */
    } else {
        for (unsigned i = 0; i < rfol_count; i++) {
            if (rfol_written_entry(i)) {
                memcpy(rfol_entries + i * RDISP_ENTRY + RDISP_ENTRY_POSE, rfol_saved[i], 64);
            }
        }
        ++opred_follow_restored;
        if (rfol_eye_open) {
            memcpy(rfol_camera + RDISP_EYE, rfol_eye, RDISP_EYE_BYTES);
            ++opred_follow_eye;
        }
    }
    rfol_open = 0;
    rfol_eye_open = 0;
    rfol_count = 0;
}
