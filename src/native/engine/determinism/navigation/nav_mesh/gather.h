/* Nav meshes, part: the gather and simulation poses. */

/* ---- The gather and simulation poses ---- */

/* Sites 9 and 10 answer with simulation poses only inside a handed-over gather, on the join's thread. */
static int nmesh_pose_here(void) {
    return nmesh_pose_sim && nmesh_gq_thread && nmesh_gq_thread == GetCurrentThreadId();
}
/* The largest difference of n floats. */
static float nmesh_max_diff(const float *a, const float *b, unsigned n) {
    float m = 0;
    for (unsigned i = 0; i < n; i++) {
        const float d = fabsf(a[i] - b[i]);
        if (!(d <= m)) {
            m = d;
        }
    } /* a NaN counts as the largest */
    return m;
}
/* The cache's thread, sites 3 and 4: a build taken inside the open join hands its gather to the join's thread
 * and waits for it. 0: run it here (not gated, no join, 'stock', or the join gone at a stop). */
static int nmesh_gather_delegate(void *object, void *list, void *bounds, void *obstacles, void *config) {
    if (!nmesh_pose_sim || !nmesh_lock_ready || !nmesh_gq_wake || !nmesh_gq_done) {
        return 0;
    }
    EnterCriticalSection(&nmesh_lock);
    const int ok = nmesh_b.active && nmesh_gated_mode() && nmesh_joining && nmesh_b.take == nmesh_join_tick &&
                   !InterlockedCompareExchange64(&nmesh_failures, 0, 0) && nmesh_gq.state == NMESH_GQ_NONE;
    if (ok) {
        nmesh_gq.object = object;
        nmesh_gq.list = list;
        nmesh_gq.bounds = bounds;
        nmesh_gq.obstacles = obstacles;
        nmesh_gq.config = config;
        InterlockedExchange(&nmesh_gq.state, NMESH_GQ_PENDING);
    }
    LeaveCriticalSection(&nmesh_lock);
    if (!ok) {
        return 0;
    }
    SetEvent(nmesh_gq_wake);
    for (;;) {
        if (WaitForSingleObject(nmesh_gq_done, NMESH_POLL_MS) == WAIT_OBJECT_0 &&
            nmesh_gq.state == NMESH_GQ_DONE) {
            break;
        }
        /* Not taken and the join gone or failed (a stop opened the builds): take it back, run it here. */
        EnterCriticalSection(&nmesh_lock);
        const int back = (!nmesh_joining || InterlockedCompareExchange64(&nmesh_failures, 0, 0) ||
                          nmesh_stopping(nmesh_b.cache)) &&
                         InterlockedCompareExchange(&nmesh_gq.state, NMESH_GQ_NONE, NMESH_GQ_PENDING) ==
                                 NMESH_GQ_PENDING;
        LeaveCriticalSection(&nmesh_lock);
        if (back) {
            return 0;
        }
    }
    InterlockedExchange(&nmesh_gq.state, NMESH_GQ_NONE);
    return 1;
}
/* The join's thread, every pass of its wait: runs a posted gather (X4's, with sites 9 and 10 answering
 * simulation poses). */
static int nmesh_gq_serve(void) {
    if (!nmesh_gq_done ||
        InterlockedCompareExchange(&nmesh_gq.state, NMESH_GQ_RUNNING, NMESH_GQ_PENDING) != NMESH_GQ_PENDING) {
        return 0;
    }
    nmesh_gq_thread = GetCurrentThreadId();
    if (nmesh_watch_thread == NMESH_WATCH_JOIN) {
        nmesh_watch_thread = GetCurrentThreadId();
    }
    nmesh_gather_call(nmesh_gq.object, nmesh_gq.list, nmesh_gq.bounds, nmesh_gq.obstacles, nmesh_gq.config);
    nmesh_gq_thread = 0;
    ++nmesh_gathers;
    InterlockedExchange(&nmesh_gq.state, NMESH_GQ_DONE);
    SetEvent(nmesh_gq_done);
    return 1;
}
/* Site 9: a component's transform to the object. */
static void *nmesh_hier(void *component, float *out, void *space, uint64_t flag) {
    const int watch = nmesh_watch_here();
    if (!nmesh_pose_here() || (flag & 0xff) || !out) {
        void *r = nmesh_hier_call(component, out, space, flag);
        if (watch && nmesh_nowners) {
            nmesh_owners[nmesh_nowners - 1].link_diff = -1.0f; /* stock (no comparison) */
        }
        return r;
    }
    __declspec(align(16)) float stock[16];
    if (watch) {
        memcpy(stock, out, sizeof(stock));
        nmesh_hier_call(component, stock, space, flag);
    }
    nmesh_gtr_call(component, out, nmesh_time, space, 0);
    ++nmesh_pose_links;
    if (watch && nmesh_nowners) {
        nmesh_owners[nmesh_nowners - 1].link_diff = nmesh_max_diff(stock, out, 16);
    }
    return out;
}
/* Site 10: an animated component's part, in the component's frame (the published layout: three axis rows,
 * then the translation). */
static float *nmesh_part_pose(void *component, unsigned char *part) {
    const int watch = nmesh_watch_here();
    const uint32_t at = watch ? nmesh_watch_count() : 0;
    if (!nmesh_pose_here()) {
        float *r = nmesh_part_pose_call(component, part);
        if (watch && at < NMESH_WATCH_PARTS) {
            nmesh_parts[at].source = (unsigned char *)r == part + 0xf0 ? NMESH_SRC_OWN : NMESH_SRC_BANK;
            nmesh_parts[at].diff = -1.0f;
        }
        return r;
    }
    __declspec(align(16)) float node[16];
    if (!nmesh_node_call(component, node, part, nmesh_time, 1, 1, NULL)) {
        ++nmesh_pose_failed;
        return nmesh_part_pose_call(component, part);
    }
    memcpy(nmesh_pose_out, node + 4, 12 * sizeof(float));
    memcpy(nmesh_pose_out + 12, node, 4 * sizeof(float));
    ++nmesh_pose_parts;
    if (watch && at < NMESH_WATCH_PARTS) {
        const float *stock = nmesh_part_pose_call(component, part);
        nmesh_parts[at].source = (const unsigned char *)stock == part + 0xf0 ? NMESH_SRC_OWN : NMESH_SRC_BANK;
        nmesh_parts[at].diff = stock ? nmesh_max_diff(stock, nmesh_pose_out, 16) : -1.0f;
    }
    return nmesh_pose_out;
}
/* Sites 3 and 4: the gather. In 'async' the build is past its snapshot when it returns; the rest runs in the
 * background. */
static void nmesh_gather(void *object, void *list, void *bounds, void *obstacles, void *config) {
    LARGE_INTEGER g0;
    QueryPerformanceCounter(&g0);
    const int watch = nmesh_watch_on && nmesh_lock_ready && nmesh_b.active && nmesh_geom_ring;
    if (watch) {
        nmesh_nowners = 0;
        memset(nmesh_parts, 0, sizeof(nmesh_parts));
        nmesh_watch_list = list;
    }
    if (nmesh_pose_sim && nmesh_lock_ready && nmesh_b.active) {
        if (watch) {
            nmesh_watch_thread =
                    NMESH_WATCH_JOIN; /* the join's thread notes it (nmesh_gq_serve puts its own ID) */
        }
        if (!nmesh_gather_delegate(object, list, bounds, obstacles, config)) {
            ++nmesh_gathers_native;
            if (watch) {
                nmesh_watch_thread = GetCurrentThreadId();
            }
            nmesh_gather_call(object, list, bounds, obstacles, config);
        }
    } else {
        if (watch) {
            nmesh_watch_thread = GetCurrentThreadId();
        }
        nmesh_gather_call(object, list, bounds, obstacles, config);
    }
    if (watch) {
        nmesh_watch_thread = 0;
        nmesh_watch_rows(list);
        nmesh_watch_list = NULL;
    }
    if (!nmesh_lock_ready || !nmesh_b.active) {
        return;
    }
    nmesh_b.gather_us = nmesh_us_since(g0);
    QueryPerformanceCounter(&nmesh_b.gather_end);
    if (list && bounds && config) {
        nmesh_estimate(list, bounds, config);
        nmesh_b.snap = nmesh_snap_hash(list, bounds, obstacles);
    }
    EnterCriticalSection(&nmesh_lock);
    nmesh_gather_total_us += nmesh_b.gather_us;
    if (nmesh_b.gather_us > nmesh_max_gather_us) {
        nmesh_max_gather_us = nmesh_b.gather_us;
    }
    if (nmesh_b.async && nmesh_tstate == NS_SNAPSHOT) {
        nmesh_b.k = nmesh_k_locked();
        nmesh_b.release = nmesh_b.take + nmesh_b.k;
        nmesh_b.snapped = 1;
        if (nmesh_b.k > nmesh_max_k) {
            nmesh_max_k = nmesh_b.k;
        }
        /* 'agreed': released when every playing client reported it done, at the latest at the cap. */
        if (nmesh_agreed && nmesh_b.k) {
            nmesh_b.release = nmesh_b.take + (nmesh_b.k > NMESH_AGREE_CAP ? nmesh_b.k : NMESH_AGREE_CAP);
            nmesh_ag_take = nmesh_b.take;
        }
        if (!nmesh_b.k) {
            ++nmesh_async_inline;
        }
        nmesh_tstate = NS_BACKGROUND;
    }
    LeaveCriticalSection(&nmesh_lock);
}
