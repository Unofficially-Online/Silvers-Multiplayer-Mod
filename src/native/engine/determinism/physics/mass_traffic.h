/* Mass traffic: X4's two background passes, mass traffic and regions, run between the same two steps.
 * X4 kicks both at the end of each frame and never waits for them, so their results landed in frames that
 * depended on thread timing. The gate tick waits for each pass to end and keys its thread's RNG word for the
 * next pass. It holds the passes on the ticks off the stride, starts the region pass itself, and gives held
 * passes back when X4 tears the world down. Stop 100 (MT_STOP_REASON).
 * On in every session: the four switches below. History: docs/native/history/mass_traffic.md */

/* Entry points (callers in core/gate.c unless named; X4 calls the hooks through the page's slots).
 *   mt_arm, mt_region_arm(mode)     Lua gate.mass_traffic / gate.region_pass, UI thread, before frame 1
 *   mt_stride_arm(n)                Lua gate.pass_stride(n); mt_region_own_arm(): gate.region_pass_start()
 *   mt_join(tick, timeout)          every gate tick (main thread, before FrameTick), else stop 100; also
 *                                   session/join/join_passes.h at a joiner's admission
 *   mt_check(), mt_owned()          the gate tick's check, else stop 100; mt_restore(): at the stop
 *   mt_try_enter, mt_wait           X4: Zone::Move's TryEnter of the traffic lock; the frame-start wait
 *   mt_pose_release                 X4: the MoveWorker's release at its frame's end, before the kicks
 *   mt_quit_wait                    X4: the shutdown's wait for the MoveWorker (main thread)
 *   mt_teardown_watch()             presentation/render/render_midstep.h's frame wait, and mt_quit_wait
 *   mt_hold, mt_unhold, mt_ready    presentation/render/render_frames.h, session/join/
 *   mt_quiet_at(T, now), mt_quiet   session/join/join.h, join_lua.h: the hot join's quiet traffic
 *   mt_region_synced_now()          determinism/navigation/tempzone_order.h, on the region thread
 *   mt_pass_idle, mt_world_going    determinism/attention/region_camera.h and others
 *   mt_status, mt_region_status     Lua gate.mass_traffic_status, gate.region_pass_status
 * The Lua methods are in determinism/physics/mass_traffic/mass_traffic_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_mass_traffic        'sync' (default) | 'observe': the traffic pass joined, or only counted
 *   native_gate_region_pass         'sync' (default) | 'observe': the same for the region pass
 *   native_gate_pass_stride         2 (default; 1 when absent, at most 16): the passes run every Nth frame
 *   native_gate_region_pass_start   default on: the join starts the region pass itself
 *   native_gate_region_pass_start_test   test only: one slot keeps X4's own start */

/* Parts, in include order (each needs only the ones above it):
 *   determinism/physics/mass_traffic/sites.h         the two shared calls: pins, CAS, page, their hooks
 *   determinism/physics/mass_traffic/passes.h        one pass at the gate tick: ready, RNG point, stalls
 *   determinism/physics/mass_traffic/hold.h          held passes and their give-back at a world teardown
 *   determinism/physics/mass_traffic/record.h        the region thread's wait for the park (tempzone record)
 *   determinism/physics/mass_traffic/region_start.h  the region pass started by the join
 *   determinism/physics/mass_traffic/quit.h          the shutdown's wait, so a quit in a held frame ends
 *   determinism/physics/mass_traffic/join.h          the gate tick's join, the quiet window, the stride
 *   determinism/physics/mass_traffic/patches.h       install and removal of the shared calls, the quit site
 *   determinism/physics/mass_traffic/pose.h          the view points' poses latched for the pass threads
 *   determinism/physics/mass_traffic/install.h       arming, the tick check, restore
 *   determinism/physics/mass_traffic/rows.h          the camera hash and the two status rows */

/* ---- X4 sites and pins ---- */

#define MT_TASK X4_RVA_MASS_TRAFFIC_UPDATE_TASK_INSTANCE        /* U::MT::MassTrafficUpdateTask* */
#define MT_REGION_TASK X4_RVA_REGION_MANAGER_INSTANCE /* U::Regions::RegionManager* */
#define MT_LOCK X4_RVA_MASS_TRAFFIC_LOCK        /* g_MassTrafficLock */
#define MT_SEM_START X4_RVA_MOVE_WORKER_SEM_SIM_START   /* g_semSimStart */
#define MT_TRY_SITE 0x834c6eu     /* U::Zone::Move: call [TryEnterCriticalSection] */
#define MT_WAIT_SITE 0xef45eau    /* MoveWorker::Run frame start: call [WaitForSingleObject] */
#define MT_TRY_IAT X4_RVA_IMPORT_TRY_ENTER_CRITICAL_SECTION
#define MT_WAIT_IAT X4_RVA_IMPORT_WAIT_FOR_SINGLE_OBJECT
#define MT_SITES 2u
#define MT_PINS 7u
#define MT_PAGE_SIZE 0x1000u
#define MT_DOMAIN 0x58344c4d41535354ULL        /* "X4LMASST" */
#define MT_REGION_DOMAIN 0x58344c5245475053ULL /* "X4LREGPS" */
#define MT_STOP_REASON 100u
#define MT_STRIDE_MAX 16u
#define MT_TIMEOUT_MS 5000u
#define MT_REGION_TIMEOUT_MS 120000u
#define MT_STALL_MS 1000u
#define MT_STALL_FRAMES 6u
#define MT_READY X4_OFF_MASS_TRAFFIC_UPDATE_TASK_READY /* traffic task: pass done, ready for the next kick */
#define MT_TASK_LOCK X4_OFF_MASS_TRAFFIC_UPDATE_TASK_WAKE_LOCK
#define MT_REGION_READY X4_OFF_REGION_MANAGER_READY
#define MT_REGION_LOCK 0x118u

/* ---- Records and state, shared by the parts ---- */

enum {
    MT_OFF,
    MT_SYNC,
    MT_OBSERVE
};
static const struct {
    unsigned rva, iat;
} mt_sites[MT_SITES] = {{MT_TRY_SITE, MT_TRY_IAT}, {MT_WAIT_SITE, MT_WAIT_IAT}};
static const struct {
    unsigned rva, size;
    const char *sha;
} mt_pins[MT_PINS] = {
        {0x834c59u, 0x1d0u,
         "c96e35677de50f3d166ce64bd2053c256ada2f13115a0bb5db0f4a06ce6152b7"}, /* Zone::Move traffic part */
        {0xef45deu, 0x17u,
         "3c4f01866599bfb9315b502f298a242a79a97d7a7c7d572146c6ad58f3ab5a26"}, /* MoveWorker frame-start wait */
        {0xef4777u, 0x5du,
         "5fb0b7d0c79256dd31d4b13481a15bf2cdcdd05cd8bef0b26eb87358339e2a8c"}, /* MoveWorker mass traffic kick */
        {0x8c0756u, 0xebu,
         "109b6019fba8b6358e477ced8c563438123c01ebb13db3bd6a6b459a6662e2d2"}, /* traffic Run: ready, park, wake */
        {0x8c0abau, 0xb4u,
         "ccbc04a190bf269c239e665e4801d798b0600c76e00644005dd2bc706e74c528"}, /* traffic Run: per-zone lock and update */
        {0xef47d4u, 0x6au,
         "38dc863d6a3c5aa5c455742b3c47d6cf783ab8bf619076d9ff8637598bd24e5b"}, /* MoveWorker region kick */
        {0xef3133u, 0x152u,
         "0eb22cbcf5ac376de8482a40ffbb211977ccecb4f020acfbcec7022b488a07e4"}}; /* region Run: ready, park, pass */
/* One joined pass: its task object, lock and ready byte, its thread and RNG point. */
typedef struct {
    const char *name;
    const wchar_t *thread;
    unsigned global, lock, ready, timeout_ms;
    uint64_t domain;
    int mode, seeded, sampled, held;
    unsigned char *slot;
    DWORD thread_id;
    uint64_t joins, busy, unknown, absent, wait_us, max_wait_us, total_wait_us, seeds, draws, total_draws,
            draws_unknown, word, seed;
    uint64_t stalls, stall_ms, stall_tick;
    uint32_t stall_rip, stall_stack[MT_STALL_FRAMES];
    unsigned stall_depth;
} mt_pass;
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
static uint64_t mt_frame = UINT64_MAX, mt_first_skip;
static const char *mt_stage = "idle";
static unsigned mt_stride = 1;
static uint64_t mt_stride_skips;

/* ---- Shared helpers ---- */

static int mt_fail(const char *why) {
    mt_stage = why;
    InterlockedIncrement64(&mt_failures);
    return 0;
}
static void mt_pass_reset(mt_pass *p) {
    p->mode = MT_OFF;
    p->seeded = p->sampled = p->held = 0;
    p->joins = p->busy = p->unknown = p->absent = p->wait_us = p->max_wait_us = p->total_wait_us = 0;
    p->seeds = p->draws = p->total_draws = p->draws_unknown = p->word = p->seed = 0;
    p->stalls = p->stall_ms = p->stall_tick = 0;
    p->stall_rip = 0;
    p->stall_depth = 0;
    memset(p->stall_stack, 0, sizeof(p->stall_stack));
}

#include "determinism/physics/mass_traffic/sites.h"
#include "determinism/physics/mass_traffic/passes.h"
#include "determinism/physics/mass_traffic/hold.h"
#include "determinism/physics/mass_traffic/record.h"
#include "determinism/physics/mass_traffic/region_start.h"
#include "determinism/physics/mass_traffic/quit.h"
#include "determinism/physics/mass_traffic/join.h"
#include "determinism/physics/mass_traffic/patches.h"
#include "determinism/physics/mass_traffic/pose.h"
#include "determinism/physics/mass_traffic/install.h"
#include "determinism/physics/mass_traffic/rows.h"
