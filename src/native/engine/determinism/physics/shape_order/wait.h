/* Shape order, part: the pre-pass repeated until no request waits, so every request made before a step
 * is applied in that step on every client ('wait' and 'sync'). The session's first step also syncs every
 * body to its owner's pose. */

/* Requests still waiting for a file in the system's two maps (root, count). */
static int sorder_pending(const unsigned char *system, uint64_t *count) {
    void *roots[2] = {NULL, NULL};
    uint64_t counts[2] = {0, 0};
    if (!created_read(system + 0x6c8, &roots[0], 8) || !created_read(system + 0x708, &roots[1], 8) ||
        !created_read(system + 0x6e8, &counts[0], 8) || !created_read(system + 0x728, &counts[1], 8)) {
        return -1;
    }
    *count = counts[0] + counts[1];
    return roots[0] || roots[1];
}
/* The session's first admitted step: each scene's write-back syncs every body to its owner. Not a hot
 * joiner's first step: its present clients made theirs at their own first tick. 1 when set now. */
static int sorder_scene_first(unsigned char *scene) {
    if (!sorder_sync_tick_set) {
        sorder_sync_tick_set = 1;
        sorder_sync_tick = stats.issued;
    }
    if (stats.issued != sorder_sync_tick || join_tick_base()) {
        return 0;
    }
    for (unsigned i = 0; i < sorder_scenes_count; i++) {
        if (sorder_scenes_seen[i] == scene) {
            return 0;
        }
    }
    if (sorder_scenes_count >= SORDER_SCENES) {
        return 0;
    }
    sorder_scenes_seen[sorder_scenes_count++] = scene;
    *(volatile unsigned char *)(scene + SORDER_SCENE_SYNC) = 1;
    ++sorder_scene_syncs;
    return 1;
}
/* The pre-pass of a step, repeated until no request waits (wait mode). */
static void sorder_prepass_with(sorder_pass_fn original, unsigned char *scene, unsigned timeout_ms) {
    original(scene);
    if (sorder_mode < SORDER_WAIT || !sorder_live()) {
        return;
    }
    if (scene) {
        sorder_scene_first(scene);
    }
    unsigned char *system = NULL;
    uint64_t count = 0;
    if (!created_read(scene + 0x20, &system, 8) || !system) {
        sorder_fail("scene");
        return;
    }
    int pending = sorder_pending(system, &count);
    if (pending < 0) {
        sorder_fail("request_maps");
        return;
    }
    if (!pending) {
        return;
    }
    LARGE_INTEGER start, now, frequency;
    QueryPerformanceCounter(&start);
    QueryPerformanceFrequency(&frequency);
    uint64_t passes = 0, us = 0;
    sorder_last_pending = count;
    while (pending > 0) {
        QueryPerformanceCounter(&now);
        us = frequency.QuadPart ? (uint64_t)((now.QuadPart - start.QuadPart) * 1000000 / frequency.QuadPart)
                                : 0;
        if (us > (uint64_t)timeout_ms * 1000) {
            sorder_fail("load_timeout");
            break;
        }
        Sleep(passes < 64 ? 0 : 1);
        original(scene);
        ++passes;
        pending = sorder_pending(system, &count);
    }
    if (pending < 0) {
        sorder_fail("request_maps");
    }
    ++sorder_waits;
    sorder_wait_passes += passes;
    sorder_wait_us += us;
    if (us > sorder_wait_max_us) {
        sorder_wait_max_us = us;
    }
}
