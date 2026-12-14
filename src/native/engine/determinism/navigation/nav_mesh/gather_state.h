/* Nav meshes, part. The worker, the join and the tests share this handover. */

/* 'sim' poses: the gather hand-over (the cache's thread posts it, the join's thread runs it) and its
 * counters. */
enum {
    NMESH_GQ_NONE,
    NMESH_GQ_PENDING,
    NMESH_GQ_RUNNING,
    NMESH_GQ_DONE
};
typedef struct {
    void *object, *list, *bounds, *obstacles, *config;
    volatile LONG state;
} nmesh_gq_t;
static int nmesh_pose_sim; /* native_gate_nav_mesh_pose 'sim' (set before arming) */
static nmesh_gq_t nmesh_gq;
static HANDLE nmesh_gq_wake, nmesh_gq_done; /* auto reset: a gather posted; a gather done */
static volatile DWORD nmesh_gq_thread; /* the join's thread while it runs a handed-over gather */
static DWORD nmesh_join_thread; /* the thread of the last join (the gate's) */
static uint64_t nmesh_gathers, nmesh_gathers_native, nmesh_pose_links, nmesh_pose_parts, nmesh_pose_failed;
/* Site 10's answer: the gather reads it at once, and one gather runs at a time. */
static __declspec(align(16)) float nmesh_pose_out[16];
