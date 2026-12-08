/* Pilot predict, part: X4's pose of a slot ship and the render walk's pose block.
 * MoveWorker, slot 6; guarded reads only. */

static int predict_sample(const pilot_slot *s, predict_pose *pose, uint64_t *frame, float limits[8],
                          float native[8], float sim[12]) {
    unsigned char *controller = NULL, *slots = NULL, *parent = NULL;
    unsigned index = 2;
    float bank[24];
    if (!s->resolved || !s->object || !s->agent) {
        return 0;
    }
    if (!read_local(s->object + 0x70, &parent, 8) || !read_local(s->object + 0x200, &controller, 8) ||
        !controller || !read_local(controller + 0x30, &slots, 8) || !slots ||
        !read_local(X4P(0x38f4ee4), &index, 4) || index > 1 ||
        !read_local(slots + index * 0x1a0, bank, sizeof(bank)) || !predict_pose_from_bank(bank, pose) ||
        !read_local(s->agent + PILOT_LIMITS, limits, 8 * sizeof(float)) || !pilot_limits_valid(limits)) {
        return 0;
    }
    memcpy(native, bank + 16, 8 * sizeof(float));
    *frame = (uint64_t)(uintptr_t)parent;
    for (unsigned i = 0; i < 4; i++) {
        memcpy(sim + 3 * i, bank + 4 * i, 3 * sizeof(float));
    }
    return 1;
}
static int predict_write(void *destination, const void *source, size_t bytes) {
    SIZE_T done = 0;
    return destination && WriteProcessMemory(GetCurrentProcess(), destination, source, bytes, &done) &&
           done == bytes;
}
/* The render walk's view cache [A] of a component (MoveWorker index). */
static int predict_view_block(unsigned char *object, unsigned char **block, unsigned char **other,
                              uint64_t *parent) {
    unsigned index = 2;
    unsigned char *cached = NULL;
    if (!object || !read_local(X4P(PREDICT_VIEW_INDEX), &index, 4) || index > 1) {
        return 0;
    }
    unsigned char *vc = object + PREDICT_VIEW_CACHE + index * PREDICT_VIEW_STRIDE,
                  *vo = object + PREDICT_VIEW_CACHE + (1 - index) * PREDICT_VIEW_STRIDE;
    if (!read_local(vc, &cached, 8) || !read_local(vc + PREDICT_VIEW_BLOCK, block, 8) ||
        !read_local(vo + PREDICT_VIEW_BLOCK, other, 8)) {
        return 0;
    }
    *parent = (uint64_t)(uintptr_t)cached;
    return 1;
}
/* Largest difference between a pose block's xyz and the given floats:
 * [0] position, [1] rotation rows. */
static void predict_view_deviation(const float block[16], const float xyz[12], double deviation[2]) {
    deviation[0] = deviation[1] = 0;
    for (unsigned i = 0; i < 4; i++) {
        for (unsigned j = 0; j < 3; j++) {
            double d = fabs((double)block[4 * i + j] - (double)xyz[3 * i + j]);
            if (!(d <= 1e30)) {
                d = 1e30; /* NaN */
            }
            if (d > deviation[i ? 1 : 0]) {
                deviation[i ? 1 : 0] = d;
            }
        }
    }
}
static int predict_view_check(predict_slot *p, const pilot_slot *s, const float sim[12], uint64_t frame) {
    unsigned char *block = NULL, *other = NULL;
    uint64_t parent = 0;
    float b[16];
    double deviation[2];
    if (!predict_view_block(s->object, &block, &other, &parent) || !block ||
        !read_local(block, b, sizeof(b))) {
        ++p->view_missing;
        return 0;
    }
    if (parent != frame) {
        ++p->view_parent;
        return 0;
    }
    if (block == other) {
        ++p->view_shared;
        return 0;
    }
    predict_view_deviation(b, sim, deviation);
    if (deviation[0] > p->view_deviation) {
        p->view_deviation = deviation[0];
    }
    if (deviation[0] > PREDICT_VIEW_POSITION || deviation[1] > PREDICT_VIEW_ROTATION) {
        ++p->view_mismatch;
        return 0;
    }
    ++p->view_ok;
    return 1;
}
static void predict_floats(const predict_pose *pose, float out[12]) {
    for (unsigned i = 0; i < 3; i++) {
        out[i] = (float)pose->p[i];
        for (unsigned j = 0; j < 3; j++) {
            out[3 * (i + 1) + j] = (float)pose->r[3 * i + j];
        }
    }
}
