/* World queue, part: who queued an order (the current script ExecState), and which watch it is for. */

/* ---- The ExecState's owner ---- */

/* The tag and Value; for an AI script (0x66) or an MD cue (0x5d) also the context and its lifetime. */
static int world_queue_guard_read(uintptr_t exec, world_queue_guard *g) {
    memset(g, 0, sizeof(*g));
    g->exec = exec;
    if (!exec || !read_local((void *)(exec + 0x38), &g->tag, 4) ||
        !read_local((void *)(exec + 0x40), &g->value, 8)) {
        return 0;
    }
    unsigned offset = g->tag == 0x66 ? 0xa8 : g->tag == 0x5d ? 0xb0 : 0;
    if (!offset) {
        return 1;
    }
    if (g->value < offset) {
        return 0;
    }
    g->context = g->value - offset;
    return read_local((void *)(g->context + 8), &g->lifetime, 8) && g->lifetime;
}
static int world_queue_guard_same(const world_queue_guard *g) {
    world_queue_guard again;
    return world_queue_guard_read(g->exec, &again) && !memcmp(g, &again, sizeof(again));
}

/* ---- The source of an order ---- */

/* source_status: 0 no ExecState, 1 stable, 2 bracketed by NPC provenance, 3 another Value, 4 unreadable,
 * 5 changed. Only AI scripts are named; MD cues are not. */
static void world_queue_source(world_queue_event *e) {
    uintptr_t current = 0, again = 0;
    uint64_t pc_again = 0;
    if (!read_local(X4P(0x38f4c60), &current, 8)) {
        e->source_status = 4;
        return;
    }
    if (!current) {
        return;
    }
    if (!world_queue_guard_read(current, &e->source) ||
        !read_local((void *)(current + 0x18), &e->source_pc, 8)) {
        e->source_status = 4;
        return;
    }
    e->source_tag = e->source.tag;
    if (!e->source.context) {
        e->source_status = 3;
        return;
    }
    e->source_status = 1;
    if (e->source.tag == 0x66) {
        uintptr_t entity = 0, entity_again = 0;
        uint64_t runtime = 0, runtime_again = 0;
        if (ai_script((void *)e->source.context, e->name) &&
            read_local((void *)(e->source.context + 0x120), &entity, 8) && entity &&
            read_local((void *)(entity + 8), &runtime, 8) && runtime &&
            read_local((void *)(e->source.context + 0x120), &entity_again, 8) && entity_again == entity &&
            read_local((void *)(entity + 8), &runtime_again, 8) && runtime_again == runtime) {
            e->source_saved = world_identity_lookup(runtime);
            e->name_status = e->source_saved ? 1 : 2;
        } else {
            e->name_status = 3;
        }
    }
    if (world_queue_owner_matches && world_queue_owner_matches(current)) {
        e->source_status = 2;
    }
    char name_again[96] = {0};
    if (!read_local(X4P(0x38f4c60), &again, 8) || again != current || !world_queue_guard_same(&e->source) ||
        !read_local((void *)(current + 0x18), &pc_again, 8) || pc_again != e->source_pc ||
        (e->source.tag == 0x66 && e->name_status && e->name_status != 3 &&
         (!ai_script((void *)e->source.context, name_again) || strcmp(name_again, e->name))) ||
        (e->source_status == 2 && !world_queue_owner_matches(current))) {
        e->source_status = 5;
    }
}

/* ---- The watch ---- */

/* The watch with this runtime ID, or -1; counts calls made before every watch was imported. */
static int world_queue_watch(uint64_t runtime) {
    int index = -1;
    unsigned imports = 0;
    AcquireSRWLockShared(&world_trace_import_lock);
    for (unsigned i = 0; i < world_trace_watch_count; i++) {
        imports += world_trace_imports[i];
        if (runtime && runtime == world_trace_watches[i].runtime) {
            index = (int)i;
        }
    }
    ReleaseSRWLockShared(&world_trace_import_lock);
    if (imports < world_trace_watch_count) {
        InterlockedIncrement64(&world_queue_preimport_calls);
    }
    return index;
}
