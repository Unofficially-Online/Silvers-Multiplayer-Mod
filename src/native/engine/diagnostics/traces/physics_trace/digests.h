/* Physics trace, part: a body's identity, state, shape and mass, and their digests. */

/* ---- A body's identity, state, shape and mass ---- */

/* The component owning a Jolt body, through the body's user data record; which = the component's main (0) or
 * second (1) record, 2 another, 3 unreadable. The key is portable (saved or created) or 0. */
static void ptrace_identity(const unsigned char *body, ptrace_id *out) {
    unsigned char *record = NULL, *component = NULL, *records[2] = {NULL, NULL};
    unsigned klass = WORLD_KEY_NONE;
    out->runtime = out->key = 0;
    out->klass = WORLD_KEY_NONE;
    out->which = 3;
    if (!created_read(body + 0x50, &record, 8) || !record || !created_read(record, &component, 8) ||
        !component || !created_read(component + 8, &out->runtime, 8)) {
        return;
    }
    out->which = created_read(component + 0x260, records, 16) ? (record == records[0]   ? 0
                                                                 : record == records[1] ? 1
                                                                                        : 2)
                                                              : 3;
    out->key = out->runtime ? world_identity_key(out->runtime, &klass) : 0;
    out->klass = (uint8_t)klass;
}
/* A body's ID, layer, motion type and flags; its pose, velocities and active index; a digest of its mass. */
static int ptrace_state(const unsigned char *body, ptrace_body *b) {
    unsigned char head[0x80], motion[0x80], *mp = NULL;
    if (!created_read(body, head, sizeof(head))) {
        return 0;
    }
    memcpy(&b->body_id, head + 0x70, 4);
    memcpy(&b->layer, head + 0x74, 2);
    b->motion = head[0x78];
    b->flags = head[0x79];
    memcpy(b->words, head, 12);
    memcpy(b->words + 3, head + 0x10, 16);
    memcpy(&mp, head + 0x48, 8);
    b->active = UINT32_MAX;
    memset(b->words + 7, 0, 24);
    if (mp) {
        if (!created_read(mp, motion, sizeof(motion))) {
            return 0;
        }
        memcpy(b->words + 7, motion, 12);
        memcpy(b->words + 10, motion + 0x10, 12);
        memcpy(&b->active, motion + 0x70, 4);
        /* The mass properties: inverse inertia diagonal, inertia rotation, inverse mass. */
        uint64_t m[5];
        memcpy(m, motion + 0x20, 32);
        m[4] = 0;
        memcpy(&m[4], motion + 0x58, 4);
        b->mass = ptrace_fold(0x50545241434d4153ULL, m, 5);
    } else {
        b->mass = 0;
    }
    return 1;
}
/* Jolt's body flag 0x08 (InvalidateContactCache) is set by a shape change and cleared by the step: it is
 * digested in flags, not in ids. */
static uint64_t ptrace_id_hash(const ptrace_body *b, unsigned scene) {
    uint64_t w[3] = {(uint64_t)scene | (uint64_t)b->id.klass << 8 | (uint64_t)b->id.which << 16 |
                             (uint64_t)(b->flags & ~8u) << 24 | (uint64_t)b->layer << 32,
                     b->id.key, b->body_id};
    return lockstep_mix(ptrace_fold(0x5054524143454944ULL, w, 3));
}
static uint64_t ptrace_flags_hash(const ptrace_body *b, unsigned scene) {
    uint64_t w[3] = {(uint64_t)scene | (uint64_t)b->id.klass << 8 | (uint64_t)b->id.which << 16, b->id.key,
                     b->flags};
    return lockstep_mix(ptrace_fold(0x5054524143464c47ULL, w, 3));
}
/* The body's top-level compound: its child order is the SubShapeID that Jolt sorts contacts by
 * (determinism/physics/shape_order.h). Digest: per child in index order its class, sub-type, position and
 * rotation; a leaf gives its class and 0 children. */
#define PTRACE_CHILDREN 1024u
static unsigned char ptrace_children_buffer[PTRACE_CHILDREN * 0x28u];
static int ptrace_shape(const unsigned char *body, ptrace_body *b) {
    unsigned char *shape = NULL, head[0x28];
    b->children = 0;
    if (!created_read(body + 0x40, &shape, 8) || !shape) {
        b->shape = 0;
        return 1;
    }
    for (unsigned depth = 0;; depth++) {
        if (depth > 8 || !created_read(shape, head, 0x28)) {
            return 0;
        }
        if (head[0x18] != 2) {
            break;
        }
        memcpy(&shape, head + 0x20, 8);
        if (!shape) {
            return 0;
        }
    }
    uintptr_t vt;
    memcpy(&vt, head, 8);
    uint64_t h = 0x5054524143534850ULL, w[3];
    w[0] = X4R(vt);
    w[1] = (uint64_t)head[0x18] | (uint64_t)head[0x19] << 8;
    h = ptrace_fold(h, w, 2);
    if (head[0x18] == 1) {
        uint32_t count = 0;
        unsigned char *subs = NULL;
        if (!created_read(shape + 0x50, &count, 4) || !created_read(shape + 0x60, &subs, 8) ||
            count > PTRACE_CHILDREN ||
            (count && (!subs || !created_read(subs, ptrace_children_buffer, (size_t)count * 0x28)))) {
            return 0;
        }
        for (unsigned i = 0; i < count; i++) {
            const unsigned char *e = ptrace_children_buffer + i * 0x28;
            unsigned char *child = NULL, ch[0x1a];
            uint64_t pose[3];
            memcpy(&child, e, 8);
            memcpy(pose, e + 8, 24);
            if (!child || !created_read(child, ch, sizeof(ch))) {
                return 0;
            }
            memcpy(&vt, ch, 8);
            w[0] = (uint64_t)i | (uint64_t)ch[0x18] << 32 | (uint64_t)ch[0x19] << 40;
            w[1] = X4R(vt);
            h = ptrace_fold(h, w, 2);
            h = ptrace_fold(h, pose, 3);
        }
        b->children = count;
    }
    b->shape = h;
    return 1;
}
/* PHYSICS_CHILD rows: the children ptrace_shape just read for this body (still in ptrace_children_buffer). */
static void ptrace_children_note(const ptrace_step_row *r, const ptrace_body *b) {
    for (unsigned i = 0; i < b->children && i < PTRACE_CHILDREN; i++) {
        const unsigned char *e = ptrace_children_buffer + i * 0x28;
        unsigned char *child = NULL, ch[0x30];
        ptrace_child_row o;
        memset(&o, 0, sizeof(o));
        memcpy(&child, e, 8);
        if (child && created_read(child, ch, sizeof(ch))) {
            uintptr_t vt;
            memcpy(&vt, ch, 8);
            o.klass = (uint32_t)(X4R(vt));
            o.type = ch[0x18];
            o.subtype = ch[0x19];
            memcpy(&o.part, ch + 0x28, 8);
            o.readable = 1;
        }
        o.tick = r->tick;
        o.step = r->step;
        o.scene = r->scene;
        o.id = b->id;
        o.index = i;
        o.count = b->children;
        memcpy(o.pose, e + 8, 24);
        memcpy(&o.user, e + 0x20, 4);
        LONG64 index = InterlockedIncrement64(&ptrace_child_rows) - 1;
        ptrace_child_ring[(uint64_t)index % PTRACE_CHILD_RING] = o;
    }
}
static uint64_t ptrace_active_hash(const ptrace_body *b, unsigned scene) {
    uint64_t w[3] = {(uint64_t)scene | (uint64_t)b->id.klass << 8 | (uint64_t)b->id.which << 16, b->id.key,
                     b->active};
    return lockstep_mix(ptrace_fold(0x5054524143454143ULL, w, 3));
}
static uint64_t ptrace_state_hash(const ptrace_id *id, uint8_t motion, const uint32_t *words,
                                  unsigned scene) {
    uint64_t w[2 + (PTRACE_WORDS + 1) / 2];
    w[0] = (uint64_t)scene | (uint64_t)id->klass << 8 | (uint64_t)id->which << 16 | (uint64_t)motion << 24;
    w[1] = id->key;
    return lockstep_mix(
            ptrace_fold(0x5054524143455354ULL, w, 2 + (unsigned)ptrace_pack(words, PTRACE_WORDS, w + 2)));
}
static unsigned ptrace_scene_of(const unsigned char *system) {
    for (unsigned i = 0; i < 3; i++) {
        unsigned char *scene = NULL, *owned = NULL;
        if (created_read(X4P(ptrace_scenes[i]), &scene, 8) && scene &&
            created_read(scene + 0x20, &owned, 8) && owned == system) {
            return i;
        }
    }
    /* native_gate_view_scenes: C, D (E..) as 4, 5 (6..); 3 stays "none of the known". */
    for (unsigned i = 0; i < VSC_EXTRA; i++) {
        unsigned char *owned = NULL;
        if (vsc_extra[i] && created_read((unsigned char *)vsc_extra[i] + 0x20, &owned, 8) &&
            owned == system) {
            return 4u + i;
        }
    }
    return 3;
}
