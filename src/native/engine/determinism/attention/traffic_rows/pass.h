/* Traffic rows, part: the pass over every view point, with its join watch. */

/* ---- The pass ---- */

/* The camera 0x82f1e0 compares a view's +0x90 with: its two loads (cutscene manager +0xb0, else universe
 * +0x3d0), as installed. */
static void *tp_camera(void) {
    const int routed = rc_page && (rc_installed_groups & (1u << RC_TRAFFIC_VIEWS));
    unsigned char *manager = routed ? rc_page + RC_MANAGER : *(unsigned char *volatile *)(X4P(RC_CUTSCENE)),
                  *universe;
    void *camera = NULL;
    if (manager) {
        x4_cutscene_manager_read_camera_at(manager, &camera, 8);
    }
    if (!camera) {
        universe = routed ? rc_page + RC_SHADOW : *(unsigned char *volatile *)(X4P(RC_UNIVERSE));
        if (universe) {
            read_local(universe + 0x3d0, &camera, 8);
        }
    }
    return camera;
}
/* Diagnostic: the first network whose objects a joiner's restart switched, its objects, and from then on its
 * checks, ready checks, passes and passes cut for no player point in its sector (status
 * watch=checks/ready/passes/nopoint:bytes, bytes = +0x28c and +0x1d0 per switched object: '10' = marked and
 * still off, '01' = on, '00' = rebuilt and off again). */
#define TP_WATCH_OBJECTS 4u
static void *volatile tp_watch_network;
static unsigned char *tp_watch_objects[TP_WATCH_OBJECTS];
static unsigned tp_watch_nobjects;
static volatile LONG64 tp_watch_checks, tp_watch_ready, tp_watch_passes, tp_watch_nopoint;
/* Its first object's bytes at points of the first ticks (status ev=tick.stage.on.marked.ready.thread):
 * stage 1 after the joiner's switch-on, 2 before the ready check, 3 after it, 4 at a pass, 5 at the gate's
 * mass traffic join (before it). */
#define TP_WATCH_EVENTS 48u
typedef struct {
    uint64_t tick;
    uint32_t thread;
    uint8_t stage, on, marked, ready;
} tp_watch_event;
static tp_watch_event tp_watch_events[TP_WATCH_EVENTS];
static volatile LONG tp_watch_nevents;
static void tp_watch_note(uint8_t stage, uint8_t ready) {
    if (!tp_watch_nobjects) {
        return;
    }
    const LONG at = InterlockedIncrement(&tp_watch_nevents) - 1;
    if (at >= (LONG)TP_WATCH_EVENTS) {
        return;
    }
    unsigned char on = 9, marked = 9;
    read_local(tp_watch_objects[0] + 0x1d0, &on, 1);
    read_local(tp_watch_objects[0] + 0x28c, &marked, 1);
    tp_watch_events[at] = (tp_watch_event){stats.issued, GetCurrentThreadId(), stage, on, marked, ready};
}
static void tp_watch_join(uint64_t tick) {
    (void)tick;
    if (tp_watch_network) {
        tp_watch_note(5, 0);
    }
}
/* The render pass's traffic update of one zone for every view point in its sector. */
static void tp_pass(void *network, void *zone) {
    if (tp_mode == TP_OFF || !network || !zone || tp_thread) {
        return;
    }
    void *const sector = rc_ancestor(zone, 0x58);
    const LONG count = InterlockedCompareExchange(&rc_shape_count, 0, 0);
    const int watched = tp_watch_network && network == tp_watch_network;
    if (!sector || count <= 0) {
        if (watched) {
            InterlockedIncrement64(&tp_watch_nopoint);
        }
        return;
    }
    int any = 0;
    void *const camera = tp_camera();
    for (LONG i = 0; i < count && i < (LONG)VIEW_MAX; i++) {
        void *const point = rc_shape_points[i];
        if (!point || rc_shape_sectors[i] != sector) {
            continue;
        }
        if (watched) {
            InterlockedIncrement64(&tp_watch_passes);
            tp_watch_note(4, 0);
        }
        if (!any++) {
            InterlockedIncrement64(&tp_zones);
        }
        tp_view_t *const view = &tp_views[i];
        memset(view, 0, sizeof(*view));
        memset(tp_eyes[i], 0, sizeof(tp_eyes[i]));
        view->slot[0] = tp_eyes[i];
        view->slot[1] = point;
        view->slot[0x12] = camera;
        /* 'observe': the objects' last update times are put back, so the render pass runs as natively. */
        unsigned char *objects[128];
        double times[128];
        unsigned n = 0;
        if (tp_mode == TP_OBSERVE) {
            n = tq_objects(network, objects, 128);
            for (unsigned k = 0; k < n; k++) {
                read_local(objects[k] + 0xe8, &times[k], 8);
            }
        }
        tp_thread = GetCurrentThreadId();
        if (tp_mode == TP_OBSERVE) {
            tp_hook_thread = tp_thread;
        }
        (tp_traffic_native ? tp_traffic_native : (tp_traffic_fn)(void *)(X4P(TP_TRAFFIC)))(network, zone,
                                                                                           view);
        tp_thread = tp_hook_thread = 0;
        InterlockedIncrement64(&tp_calls);
        for (unsigned k = 0; k < n; k++) {
            memcpy(objects[k] + 0xe8, &times[k], 8);
        }
    }
    if (watched && !any) {
        InterlockedIncrement64(&tp_watch_nopoint);
    }
    if (any) {
        tq_note(network, 0x10eu, &tp_grown);
    }
}
