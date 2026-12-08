/* Render display, part: the other cameras (cutscene, comm monitor) follow what they hang from. */

/* ---- The other cameras follow what they hang from (every slot 10 call that draws a component displaced)
 * ---- */

/* A cutscene or comm-monitor camera mounted in a displaced object hangs under the drawn object as the player
 * camera does (G = (M_k S'_k) M_(k+1)^-1), after every swap is in place; put back after the original, X4's
 * bank kept when it replaced ours. */
static rdisp_other rdisp_others[RDISP_OTHERS];
static unsigned rdisp_other_open;
static uint64_t rdisp_oth_cameras, rdisp_oth_written, rdisp_oth_restored, rdisp_oth_eye, rdisp_oth_foreign,
        rdisp_oth_table, rdisp_oth_parent, rdisp_oth_full;
/* A camera's view bank for the bank (rdisp_table's reading for any camera). */
static int rdisp_table_of(unsigned char *camera, unsigned bank, unsigned char **entries, uint64_t *count,
                          unsigned char **anchor) {
    unsigned char *table = camera + RDISP_TABLE + bank * RDISP_TABLE_STRIDE;
    uint64_t capacity = 0;
    if (!sample_read(table + RDISP_TABLE_CAPACITY, &capacity, 8) ||
        !sample_read(table + RDISP_TABLE_COUNT, count, 8) || !sample_read(table, anchor, 8)) {
        return 0;
    }
    if (capacity == RDISP_TABLE_INLINE) {
        *entries = table + RDISP_TABLE_ENTRIES;
    } else if (!sample_read(table + RDISP_TABLE_ENTRIES, entries, 8)) {
        return 0;
    }
    return *entries && *anchor && *count >= 2 && *count <= RDISP_CHAIN_MAX && *count <= capacity;
}
/* The pose this slot 10 call draws for a component that is displaced in it (stage 3 or an override: one of
 * the swaps; the own-ship predictor's): 1 and its first 64 bytes; 0 when it is drawn as simulated. */
static int rdisp_drawn_pose(unsigned char *object, unsigned bank, float out[16]) {
    if (rdisp_open && bank == rdisp_bank) {
        unsigned char *const slot = rdisp_vc(object, bank) + RDISP_VC_BLOCK;
        for (unsigned i = 0; i < rdisp_swap_count; i++) {
            if (rdisp_swaps[i].slot == slot) {
                unsigned char *block = NULL;
                if (!sample_read(slot, &block, 8) || block != rdisp_swaps[i].mine) {
                    return 0;
                }
                memcpy(out, rdisp_swaps[i].mine, 64);
                return rdisp_finite(out);
            }
        }
    }
    for (unsigned j = 0; opred_open && j < PILOT_SLOTS; j++) {
        if (opred_open_at[j] && opred_open_object[j] == object) {
            memcpy(out, opred_blocks[j], 64);
            return rdisp_finite(out);
        }
    }
    return 0;
}
static int rdisp_others_enter(void) {
    rdisp_other_open = 0;
    if (!image || (!(rdisp_open && rdisp_swap_count) && !opred_open)) {
        return 0; /* nothing is drawn displaced in this call */
    }
    unsigned bank = 2;
    unsigned char *universe = NULL, *player = NULL;
    uint64_t cameras = 0;
    if (!sample_read(X4P(RDISP_VIEW_INDEX), &bank, 4) || bank > 1 ||
        !sample_read(X4P(RDISP_UNIVERSE), &universe, 8) || !universe ||
        !sample_read(universe + RDISP_CAMERA, &player, 8) ||
        !sample_read(universe + RDISP_CAMERA_LIST_COUNT, &cameras, 8) || cameras > RDISP_CAMERA_LIST_MAX) {
        ++rdisp_oth_table;
        return 0;
    }
    const int render = InterlockedCompareExchange(&rf_frame_open, 0, 0) != 0;
    for (uint64_t c = 0; c < cameras; c++) {
        unsigned char *camera = NULL, *entries = NULL, *anchor = NULL;
        uint64_t count = 0;
        unsigned char bytes[RDISP_CHAIN_MAX * RDISP_ENTRY];
        if (!sample_read(universe + RDISP_CAMERA_LIST + 8 * c, &camera, 8) || !camera || camera == player) {
            continue;
        }
        ++rdisp_oth_cameras;
        if (!rdisp_table_of(camera, bank, &entries, &count, &anchor) ||
            !sample_read(entries, bytes, (size_t)count * RDISP_ENTRY) || rdisp_entry_key(bytes, 0) ||
            rdisp_entry_key(bytes, 1) != anchor) {
            ++rdisp_oth_table;
            continue;
        }
        unsigned k = 0;
        float shown_f[16];
        for (unsigned i = 1; i + 1 < count && !k; i++) {
            unsigned char *key = rdisp_entry_key(bytes, i), *parent = NULL;
            if (!key || !rdisp_drawn_pose(key, bank, shown_f)) {
                continue;
            }
            if (!sample_read(rdisp_vc(key, bank), &parent, 8) || parent != rdisp_entry_key(bytes, i + 1)) {
                ++rdisp_oth_parent;
                break;
            }
            k = i;
        }
        if (!k) {
            continue;
        }
        if (rdisp_other_open >= RDISP_OTHERS) {
            ++rdisp_oth_full;
            break;
        }
        float f[16];
        int finite = 1;
        for (unsigned i = 0; i < count && finite; i++) {
            rdisp_entry_pose(bytes, i, f);
            finite = rdisp_finite(f);
        }
        rdisp_xf mk, mp, shown, mp_new, mp_inv, g;
        rdisp_xf_from(shown_f, &shown);
        rdisp_entry_pose(bytes, k, f);
        rdisp_xf_from(f, &mk);
        rdisp_entry_pose(bytes, k + 1, f);
        rdisp_xf_from(f, &mp);
        if (!finite || !rdisp_inverse(&mp, &mp_inv)) {
            ++rdisp_oth_table;
            continue;
        }
        rdisp_compose(&mk, &shown, &mp_new);
        rdisp_compose(&mp_new, &mp_inv, &g);
        rdisp_xf above[RDISP_CHAIN_MAX];
        int carried = rdisp_chain_above(bytes, (unsigned)count, k, &mp_new, bank, above);
        if (carried < 0) {
            ++rdisp_oth_table;
            continue;
        }
        rdisp_other *o = &rdisp_others[rdisp_other_open];
        o->camera = camera;
        o->entries = entries;
        o->first = k;
        o->count = (unsigned)count;
        for (unsigned i = 0; i < o->count; i++) {
            if (i && i <= k) {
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
            memcpy(o->saved[i], f, 64);
            rdisp_xf_to(&out, f);
            memcpy(o->written[i], f, 64);
        }
        o->eye = render && sample_read(camera + RDISP_EYE, o->eye_bytes, RDISP_EYE_BYTES);
        rdisp_mark_set(&o->mark, camera, entries, anchor, bank, o->count, bytes);
        for (unsigned i = 0; i < o->count; i++) {
            if (!i || i > k) {
                rdisp_mark_pose(&o->mark, i, o->written[i]);
            }
        }
        for (unsigned i = 0; i < o->count; i++) {
            if (!i || i > k) {
                memcpy(entries + i * RDISP_ENTRY + RDISP_ENTRY_POSE, o->written[i], 64);
            }
        }
        ++rdisp_other_open;
        ++rdisp_oth_written;
    }
    return rdisp_other_open != 0;
}
/* After the original (also on unwind; first of the leaves): the banks back, in a render-only frame the eyes
 * too. */
static void rdisp_others_leave(int entered) {
    if (!entered) {
        return;
    }
    for (unsigned n = rdisp_other_open; n-- > 0;) {
        rdisp_other *o = &rdisp_others[n];
        if (!rdisp_mark_kept(&o->mark)) {
            ++rdisp_oth_foreign;
            continue;
        }
        for (unsigned i = 0; i < o->count; i++) {
            if (!i || i > o->first) {
                memcpy(o->entries + i * RDISP_ENTRY + RDISP_ENTRY_POSE, o->saved[i], 64);
            }
        }
        ++rdisp_oth_restored;
        if (o->eye) {
            memcpy(o->camera + RDISP_EYE, o->eye_bytes, RDISP_EYE_BYTES);
            ++rdisp_oth_eye;
        }
    }
    rdisp_other_open = 0;
}
