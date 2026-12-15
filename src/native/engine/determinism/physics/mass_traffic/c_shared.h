/* Mass traffic, part: shared pass records, worker counters and test callbacks. */

static mt_pass mt_traffic = {.name = "traffic",
                             .thread = L"MassTrafficUpdateTask",
                             .global = MT_TASK,
                             .lock = MT_TASK_LOCK,
                             .ready = MT_READY,
                             .timeout_ms = MT_TIMEOUT_MS,
                             .domain = MT_DOMAIN};
static mt_pass mt_region = {.name = "region",
                            .thread = L"RegionManager",
                            .global = MT_REGION_TASK,
                            .lock = MT_REGION_LOCK,
                            .ready = MT_REGION_READY,
                            .timeout_ms = MT_REGION_TIMEOUT_MS,
                            .domain = MT_REGION_DOMAIN};
static int mt_installed, mt_restored, mt_patched;
static volatile LONG mt_active;
static unsigned char *mt_page;
static unsigned char mt_site_done[MT_SITES];
static volatile LONG64 mt_failures, mt_worker_waits, mt_worker_wakes, mt_try_total, mt_try_failed;
static volatile LONG64 mt_frame_try, mt_frame_failed;
static uint64_t mt_frame = UINT64_MAX;
static uint64_t mt_first_skip;
static const char *mt_stage = "idle";
static unsigned mt_stride = 1;
static uint64_t mt_stride_skips;

/* region_pass_start: the region byte is held although the stride would have left it set this frame. */
static int mt_region_own_only;
static uint64_t mt_teardown_gives;
/* this thread is the RegionManager (by its X4 name); -1 not asked */
static _Thread_local int mt_region_self = -1;
static volatile LONG64 mt_record_waits, mt_record_wait_max_us;
static int mt_region_own;
static uint64_t mt_region_starts, mt_region_outside, mt_region_outside_tick;
/* tests only: after the wake, in place of the region thread */
static void (*mt_region_start_test)(unsigned char *task);
static const unsigned char mt_quit_shape[24] = {0x81, 0xbc, 0x24, 0x80, 0,    0,    0,    0x03,
                                                0x01, 0,    0,    0x75, 0x0f, 0xba, 0xff, 0xff,
                                                0xff, 0xff, 0x48, 0x8b, 0x4b, 0x20, 0xff, 0x15};
static int mt_quit_done; /* the site holds our displacement */
static uint64_t mt_quit_waits, mt_quit_gives;
/* diagnostic (determinism/attention/traffic_rows.h): a watched traffic object after the join */
static void (*mt_join_watch)(uint64_t tick);
static uint64_t mt_quiet_from, mt_quiet_to, mt_quiet_holds;
static int mt_pose_done;
static volatile LONG64 mt_pose_latches, mt_pose_skips, mt_pose_hits, mt_pose_composed, mt_pose_native,
        mt_pose_other_time, mt_pose_stale;
/* X4MP_TRAFFIC_NOWAIT (test switch, default off; the perf branch's mass_traffic/overlap.rs, release
 * 1e842f988, 9ba4c85d2). Read once when the shared patches go in. 1: both synced passes run at the end of
 * EVERY frame (the stride counts as 1) and the gate's frame join no longer waits for the traffic pass: with
 * the region pass started by the join (mt_region_own) and the MoveWorker parked, the join starts the region
 * pass, gives the held bytes back, joins the region pass (it makes tempzones: never across the next frame)
 * and only notes the tick; the end of the next step's path release collects that tick's traffic pass as the
 * join would have (then the next frame's holds), before that frame's tail can kick it again. 2: every frame
 * with the original wait. 0 (or unset): the gate's behaviour unchanged. A pending collection at the next
 * frame join, or a collection in another frame than the next one, fails closed ("traffic_boundary", stop
 * 100). Not proven lockstep-safe: a performance switch for the bug-fix line's tests. */
static unsigned mt_nowait;            /* 0 off, 1 late collection, 2 every frame with the wait */
static volatile LONG64 mt_late_tick;  /* the tick a deferred join collects, 0 none */
static volatile LONG mt_late_running; /* from the deferred join until its collection has finished */
static unsigned mt_late_timeout;
static int mt_late_frame; /* set only around the gate's own frame join (mt_join_frame) */
static uint64_t mt_late_defers, mt_late_joins, mt_late_bad;
