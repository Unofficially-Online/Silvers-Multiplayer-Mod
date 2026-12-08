/* X4's cameras: the function that posts CameraEnteredEvent / CameraLeftEvent. */

/* 1 when X4_RVA_CAMERA_POST_EVENTS is where the facts say: its entry spills rdx and rcx, its body ends with a
 * ret at X4_RVA_CAMERA_POST_EVENTS_END, and ~Camera calls it. */
static inline int x4_camera_post_events_found(void) {
    unsigned char head[10], last = 0, call[5];
    int32_t rel;
    if (!read_local(X4P(X4_RVA_CAMERA_POST_EVENTS), head, 10) ||
        memcmp(head, x4_camera_post_events_entry_original, 10) ||
        !read_local(X4P(X4_RVA_CAMERA_POST_EVENTS_END) - 1, &last, 1) || last != 0xc3) {
        return 0;
    }
    if (!read_local(X4P(X4_RVA_CAMERA_DESTRUCTOR_POST_CALL), call, 5) || call[0] != 0xe8) {
        return 0;
    }
    memcpy(&rel, call + 1, 4);
    return X4REL(X4_RVA_CAMERA_DESTRUCTOR_POST_CALL + 5u, rel) == X4_RVA_CAMERA_POST_EVENTS;
}
