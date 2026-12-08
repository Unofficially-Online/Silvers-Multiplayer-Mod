/* Physics trace, part: before and after X4's Update: the step row and body rows. */

/* ---- Before and after X4's Update ---- */

static void ptrace_push_step(const ptrace_step_row *r) {
    LONG64 index = InterlockedIncrement64(&ptrace_step_rows) - 1;
    ptrace_step_ring[(uint64_t)index % PTRACE_STEP_RING] = *r;
}
/* Before Update: identities and inputs of every body of the step list. */
static int ptrace_begin(unsigned char *system) {
    ptrace_step_row *r = &ptrace_cur.row;
    uint64_t count = 0, slots = 0;
    uint32_t *list = NULL;
    unsigned char **bodies = NULL;
    memset(r, 0, sizeof(*r));
    r->tick = stats.issued;
    r->step = ++ptrace_tick_steps;
    r->scene = (uint8_t)ptrace_scene_of(system);
    if (!created_read(system + 0x680, &count, 8) || !created_read(system + 0x690, &list, 8) ||
        !created_read(system + 0x10, &slots, 8) || !created_read(system + 0x20, &bodies, 8) ||
        !created_read(system + 0x28, &r->num, 4) || !created_read(system + 0x30, &r->manager, 8) ||
        !created_read(system + 0x2ac, &r->det, 1)) {
        return ptrace_fail("system");
    }
    if (count > PTRACE_BODIES) {
        return ptrace_fail("list_capacity");
    }
    if (count && (!list || !bodies || !created_read(list, ptrace_ids, (size_t)count * 4))) {
        return ptrace_fail("list");
    }
    r->size = slots;
    uint64_t w[4] = {r->scene, slots, r->num, r->manager};
    r->manager = ptrace_fold(0x50545241434d474eULL, w, 4);
    for (unsigned i = 0; i < (unsigned)count; i++) {
        ptrace_body *b = &ptrace_list[i];
        unsigned char *body = NULL;
        uint32_t index = ptrace_ids[i] & 0x7fffffu, actual = 0;
        memset(b, 0, sizeof(*b));
        if (index >= slots || !created_read(bodies + index, &body, 8) || !body || ((uintptr_t)body & 1) ||
            !created_read(body + 0x70, &actual, 4) || actual != ptrace_ids[i]) {
            ++r->missing;
            continue;
        }
        ptrace_identity(body, &b->id);
        bdw_note(body, b->id.key,
                 b->id.which); /* native_gate_body_watch (diagnostics/watches/body_watch_win.h) */
        if (!ptrace_state(body, b)) {
            return ptrace_fail("body");
        }
        b->body = body;
        ++r->bodies;
        if (!b->id.key) {
            ++r->local;
            continue;
        }
        if (!ptrace_shape(body, b)) {
            return ptrace_fail("shape");
        }
        if (ptrace_child_ring && r->tick <= ptrace_child_ticks && r->tick >= ptrace_child_from) {
            ptrace_children_note(r, b);
        }
        uint64_t w2[3] = {(uint64_t)r->scene | (uint64_t)b->id.klass << 8 | (uint64_t)b->id.which << 16 |
                                  (uint64_t)b->children << 24,
                          b->id.key, b->shape};
        uint64_t ids = ptrace_id_hash(b, r->scene),
                 pre = ptrace_state_hash(&b->id, b->motion, b->words, r->scene);
        uint64_t shape = lockstep_mix(ptrace_fold(0x5054524143534844ULL, w2, 3));
        w2[2] = b->mass;
        uint64_t mass = lockstep_mix(ptrace_fold(0x50545241434d4153ULL, w2, 3));
        r->ids += ids;
        r->active += ptrace_active_hash(b, r->scene);
        r->flags += ptrace_flags_hash(b, r->scene);
        r->shape += shape;
        r->mass += mass;
        r->pre += pre;
        ++r->keyed;
        if (b->id.klass == WORLD_KEY_CREATED) {
            r->cids += ids;
            r->cshape += shape;
            r->cmass += mass;
            r->cpre += pre;
            ++r->created;
        }
    }
    r->corder = 0xcbf29ce484222325ULL;
    ptrace_cur.count = (unsigned)count;
    ptrace_cur.foreign = InterlockedCompareExchange64(&ptrace_foreign, 0, 0);
    ptrace_cur.in_step = 1;
    return 1;
}
/* After Update: outputs, rows, the step row. */
static void ptrace_end(uint32_t result) {
    ptrace_step_row *r = &ptrace_cur.row;
    r->result = result;
    ptrace_cur.in_step = 0;
    int rows = r->tick <= ptrace_row_ticks && r->tick >= ptrace_row_from;
    for (unsigned i = 0; i < ptrace_cur.count; i++) {
        ptrace_body *b = &ptrace_list[i];
        ptrace_body after = *b;
        if (!b->body || !b->id.key) {
            continue;
        }
        if (!ptrace_state(b->body, &after)) {
            ptrace_fail("body_after");
            return;
        }
        uint64_t post = ptrace_state_hash(&b->id, after.motion, after.words, r->scene);
        r->post += post;
        const int created = b->id.klass == WORLD_KEY_CREATED;
        if (created) {
            r->cpost += post;
        }
        if (!rows || (!created && !ptrace_saved_rows)) {
            continue;
        }
        LONG64 index = InterlockedIncrement64(&ptrace_body_rows) - 1;
        ptrace_body_row *o = &ptrace_body_ring[(uint64_t)index % PTRACE_BODY_RING];
        o->tick = r->tick;
        o->id = b->id;
        o->step = r->step;
        o->body_id = b->body_id;
        o->active = b->active;
        o->layer = b->layer;
        o->scene = r->scene;
        o->children = b->children;
        o->shape = b->shape;
        o->mass = b->mass;
        o->motion = b->motion;
        o->flags = b->flags;
        memcpy(o->pre, b->words, sizeof(o->pre));
        memcpy(o->post, after.words, sizeof(o->post));
    }
    r->cforeign = (uint32_t)(InterlockedCompareExchange64(&ptrace_foreign, 0, 0) - ptrace_cur.foreign);
    ptrace_push_step(r);
    ++ptrace_steps;
    bdw_step_end(r->tick);
}
/* Scene::Step's Update call, through the stub: the step's rows around X4's original. */
static uint32_t ptrace_update(void *system, float dt, int steps, void *allocator, void *jobs) {
    ptrace_update_fn original = (ptrace_update_fn)(void *)(X4P(PTRACE_UPDATE));
    if (!ptrace_installed || !stats.active || boot_phase != 3) {
        ++ptrace_native;
        return original(system, dt, steps, allocator, jobs);
    }
    if (GetCurrentThreadId() != ui_thread) {
        InterlockedIncrement64(&ptrace_foreign_steps);
        return original(system, dt, steps, allocator, jobs);
    }
    if (ptrace_tick != stats.issued) {
        ptrace_tick = stats.issued;
        ptrace_tick_steps = 0;
    }
    if (InterlockedCompareExchange64(&ptrace_failures, 0, 0) || !ptrace_begin(system)) {
        ptrace_cur.in_step = 0;
        ++ptrace_native;
        return original(system, dt, steps, allocator, jobs);
    }
    uint32_t result = original(system, dt, steps, allocator, jobs);
    ptrace_end(result);
    return result;
}
