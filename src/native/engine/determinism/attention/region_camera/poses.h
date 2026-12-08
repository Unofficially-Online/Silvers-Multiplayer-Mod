/* Region camera, part: transforms: GetTransformRelativeTo and the view points' pose copy for the pass threads. */

/* The calling thread's game time (TLS+0x300; the sync mass traffic pass's own). */
static double rc_thread_time(void) {
    void **tls = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    double now = 0;
    if (tls && tls[0]) {
        memcpy(&now, (unsigned char *)tls[0] + 0x300, 8);
    }
    return now;
}
typedef void (*rc_gtr_fn)(void *, float *, double, void *, unsigned char);
static rc_gtr_fn rc_gtr_native; /* tests only: replaces U::Component::GetTransformRelativeTo 0x3db8a0 */
/* GetTransformRelativeTo composes each object's local transform (slot 0x1440) into the matrix it is given, up
 * the +0x70 chain to the ancestor, so the matrix starts as the identity PosRot its callers set. */
static const float rc_identity[16] = {0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
static void rc_gtr_x4(void *self, float out[16], double time, void *ancestor) {
    memcpy(out, rc_identity, sizeof(rc_identity));
    (rc_gtr_native ? rc_gtr_native : (rc_gtr_fn)(void *)(X4P(0x3db8a0u)))(self, out, time, ancestor, 0);
}
/* The view points' poses for the pass threads (determinism/physics/mass_traffic.h mt_pose_release says why).
 * At its frame's end the MoveWorker copies each latched view point's transform in every object of its +0x70
 * chain. On another thread rc_gtr answers from that copy where a view point is on the asked chain, composed
 * as determinism/navigation/path_transforms.h does. Two copies: the latch writes the one not published. */
#define RC_POSE_DEPTH 17u
typedef struct {
    unsigned char *object;
    uint64_t id;
    unsigned n;
    unsigned char *chain[RC_POSE_DEPTH];
    float m[RC_POSE_DEPTH][16];
} rc_pose_entry;
typedef struct {
    double time;
    uint64_t tick;
    unsigned count;
    rc_pose_entry e[VIEW_MAX];
} rc_pose_copy;
static rc_pose_copy rc_poses[2];
static volatile LONG rc_pose_side = -1; /* the published copy; -1 none: every ask goes to X4 */
static volatile DWORD rc_pose_thread; /* the MoveWorker (the latch's thread) */
/* worker 1: the MoveWorker at its frame's end; 0: another thread with the MoveWorker parked and no pass
 * running (session/join/join_passes.h before its kicks). running: a pass runs (no copy, the one published
 * stays). */
static int rc_pose_latch(int worker, int running) {
    if (!rc_installed || rc_world_gone()) {
        return 0; /* the world went: its view points too */
    }
    if (running) {
        InterlockedIncrement64(&mt_pose_skips);
        return 0;
    }
    if (worker) {
        rc_pose_thread = GetCurrentThreadId();
    }
    const LONG published = rc_pose_side, side = published < 0 ? 0 : published ^ 1;
    rc_pose_copy *c = &rc_poses[side];
    c->time = rc_thread_time();
    c->tick = stats.issued;
    c->count = 0;
    for (unsigned i = 0; view_latched && i < view_count && i < VIEW_MAX; i++) {
        unsigned char *p = x4_component_pointer(view_points[i]);
        uint64_t id = 0;
        int seen = 0;
        if (!p || !read_local(p + 8, &id, 8) || id != view_ids[i]) {
            continue;
        }
        for (unsigned j = 0; j < c->count && !seen; j++) {
            seen = c->e[j].object == p;
        }
        if (seen) {
            continue;
        }
        rc_pose_entry *e = &c->e[c->count++];
        e->object = p;
        e->id = id;
        e->n = 0;
        for (unsigned char *link = p; link && e->n < RC_POSE_DEPTH;) {
            __declspec(align(16)) float m[16];
            if (link == p) {
                memcpy(m, rc_identity, sizeof(m));
            } else {
                rc_gtr_x4(p, m, c->time, link);
            }
            e->chain[e->n] = link;
            memcpy(e->m[e->n], m, sizeof(m));
            ++e->n;
            unsigned char *parent = NULL;
            if (!read_local(link + 0x70, &parent, 8)) {
                break;
            }
            link = parent;
        }
    }
    MemoryBarrier();
    InterlockedExchange(&rc_pose_side, side);
    InterlockedIncrement64(&mt_pose_latches);
    return 1;
}
static void rc_pose_reset(void) {
    InterlockedExchange(&rc_pose_side, -1);
    rc_pose_thread = 0;
    memset(rc_poses, 0, sizeof(rc_poses));
}
static const rc_pose_entry *rc_pose_of(const rc_pose_copy *c, const unsigned char *object) {
    for (unsigned i = 0; i < c->count; i++) {
        if (c->e[i].object == object) {
            uint64_t id = 0;
            return read_local(object + 8, &id, 8) && id == c->e[i].id ? &c->e[i] : NULL;
        }
    }
    return NULL;
}
/* lower: an object in V; upper: V in a frame: the object in that frame. */
static void rc_pose_forward(float out[16], const float lower[16], const float upper[16]) {
    float r[16];
    for (unsigned j = 0; j < 3; j++) {
        r[j] = upper[j] + lower[0] * upper[4 + j] + lower[1] * upper[8 + j] + lower[2] * upper[12 + j];
    }
    r[3] = lower[3];
    for (unsigned i = 0; i < 3; i++) {
        for (unsigned j = 0; j < 3; j++) {
            r[4 + 4 * i + j] = lower[4 + 4 * i] * upper[4 + j] + lower[5 + 4 * i] * upper[8 + j] +
                               lower[6 + 4 * i] * upper[12 + j];
        }
        r[7 + 4 * i] = lower[7 + 4 * i];
    }
    memcpy(out, r, sizeof(r));
}
/* ta: a in c; tb: b in c: a in b (determinism/navigation/path_transforms.h: the difference turned by b's
 * rows, a's rows times b's transposed). */
static void rc_pose_relative(float out[16], const float ta[16], const float tb[16]) {
    float r[16];
    const float d[3] = {ta[0] - tb[0], ta[1] - tb[1], ta[2] - tb[2]};
    for (unsigned j = 0; j < 3; j++) {
        r[j] = d[0] * tb[4 + 4 * j] + d[1] * tb[5 + 4 * j] + d[2] * tb[6 + 4 * j];
    }
    r[3] = ta[3];
    for (unsigned i = 0; i < 3; i++) {
        for (unsigned j = 0; j < 3; j++) {
            r[4 + 4 * i + j] = ta[4 + 4 * i] * tb[4 + 4 * j] + ta[5 + 4 * i] * tb[5 + 4 * j] +
                               ta[6 + 4 * i] * tb[6 + 4 * j];
        }
        r[7 + 4 * i] = ta[7 + 4 * i];
    }
    memcpy(out, r, sizeof(r));
}
/* object in top (top on its chain): through the first view point above object, if one is below top. 0: the
 * copy does not hold top on that view point's chain (it changed parents since the latch). */
static int rc_pose_up(const rc_pose_copy *c, unsigned char *object, float out[16], double time,
                      unsigned char *top) {
    if (object == top) {
        memcpy(out, rc_identity, sizeof(rc_identity));
        return 1;
    }
    const rc_pose_entry *e = NULL;
    unsigned char *v = object;
    for (unsigned depth = 0; v && v != top && depth < RC_POSE_DEPTH && !(e = rc_pose_of(c, v)); depth++) {
        unsigned char *parent = NULL;
        if (!read_local(v + 0x70, &parent, 8)) {
            return 0;
        }
        v = parent;
    }
    if (!e) {
        if (v != top) {
            return 0;
        }
        rc_gtr_x4(object, out, time, top);
        return 1;
    }
    unsigned j = 0;
    while (j < e->n && e->chain[j] != top) {
        ++j;
    }
    if (j == e->n) {
        return 0;
    }
    if (v == object) {
        memcpy(out, e->m[j], sizeof(e->m[j]));
        return 1;
    }
    __declspec(align(16)) float lower[16];
    rc_gtr_x4(object, lower, time, v);
    rc_pose_forward(out, lower, e->m[j]);
    return 1;
}
/* 1: answered from the copy (see above); 0: ask X4. */
static int rc_pose_answer(void *self, float out[16], double time, void *ancestor) {
    const LONG side = rc_pose_side;
    if (side < 0 || !self || !ancestor || self == ancestor) {
        return 0;
    }
    const DWORD thread = GetCurrentThreadId();
    if (thread == rc_pose_thread || thread == ui_thread) {
        return 0;
    }
    const rc_pose_copy *c = &rc_poses[side];
    if (!c->count) {
        return 0;
    }
    unsigned char *mine[RC_POSE_DEPTH], *common = NULL;
    unsigned n = 0, below = 0;
    int view = 0;
    for (unsigned char *link = self; link && n < RC_POSE_DEPTH;) {
        mine[n++] = link;
        unsigned char *parent = NULL;
        if (!read_local(link + 0x70, &parent, 8)) {
            break;
        }
        link = parent;
    }
    unsigned char *link = ancestor;
    for (unsigned depth = 0; link && depth < RC_POSE_DEPTH && !common; depth++) {
        for (unsigned i = 0; i < n; i++) {
            if (mine[i] == link) {
                common = link;
                below = i;
                break;
            }
        }
        if (common) {
            break;
        }
        view |= rc_pose_of(c, link) != NULL;
        unsigned char *parent = NULL;
        if (!read_local(link + 0x70, &parent, 8)) {
            break;
        }
        link = parent;
    }
    if (!common) {
        for (unsigned i = 0; i < n && !view; i++) {
            view = rc_pose_of(c, mine[i]) != NULL;
        }
        if (view) {
            InterlockedIncrement64(&mt_pose_native); /* no common frame on the chains read: X4's answer */
        }
        return 0;
    }
    for (unsigned i = 0; i < below && !view; i++) {
        view = rc_pose_of(c, mine[i]) != NULL;
    }
    if (!view) {
        return 0;
    }
    __declspec(align(16)) float ta[16], tb[16];
    if (!rc_pose_up(c, self, ta, time, common) ||
        (common != ancestor && !rc_pose_up(c, ancestor, tb, time, common))) {
        InterlockedIncrement64(&mt_pose_stale);
        return 0;
    }
    if (time != c->time) {
        InterlockedIncrement64(&mt_pose_other_time);
    }
    if (common == ancestor) {
        memcpy(out, ta, sizeof(ta));
        InterlockedIncrement64(&mt_pose_hits);
        return 1;
    }
    rc_pose_relative(out, ta, tb);
    InterlockedIncrement64(&mt_pose_composed);
    return 1;
}
/* GetTransformRelativeTo for the hooks below; a view point's from the MoveWorker's copy off its threads
 * (above). */
static void rc_gtr(void *self, float out[16], double time, void *ancestor) {
    if (!rc_pose_answer(self, out, time, ancestor)) {
        rc_gtr_x4(self, out, time, ancestor);
    }
}
