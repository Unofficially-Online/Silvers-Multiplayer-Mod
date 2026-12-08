/* Nav meshes, part: modes, limits, the module's state and small helpers. */

/* ---- Modes, limits and state ---- */

#define NMESH_JOIN_MS 30000u
#define NMESH_RELEASE_MS 600000u /* 'async': how long a join may wait for a background build due at it */
#define NMESH_POLL_MS 50u /* a waiting thread looks at the cache's run flag this often */
/* a hot join: builds from T to T + 10 inside their join (session/join/join.h JOIN_NMESH_CATCHUP) */
#define NMESH_JOIN_WINDOW 10u
#define NMESH_MEMBERS 32u /* 'async': boxes merged into one rebuild */
#define NMESH_RING 4096u
#define NMESH_JOIN_MAX 1024u
#define NMESH_STUB_SIZE 0x1000u
enum {
    NMESH_OFF,
    NMESH_OBSERVE,
    NMESH_SYNC,
    NMESH_ASYNC
};
enum {
    NMESH_K_GENERATE,
    NMESH_K_REGENERATE
};
enum {
    NMESH_GATE_WAIT,
    NMESH_GATE_ARRIVED,
    NMESH_GATE_FORCED
};
/* Where the builder thread is (under the lock): NATIVE before it came round to our code. */
enum {
    NS_NATIVE,
    NS_RUN,
    NS_PARKED,
    NS_TAKE_WAIT,
    NS_BUILD_WAIT,
    NS_DEFERRED,
    NS_SNAPSHOT,
    NS_BACKGROUND,
    NS_RELEASE_WAIT,
    NS_RELEASING
};
/* Installed state: the UI thread writes it at arm and restore. done: a bit per site that is ours. open: the
 * builds may run while it is signaled. nmesh_lock guards the gate, the build and the counters. */
static int nmesh_mode, nmesh_installed, nmesh_restored, nmesh_lock_ready;
static unsigned nmesh_done;
static unsigned char *nmesh_stubs;
static CRITICAL_SECTION nmesh_lock;
static HANDLE nmesh_open; /* manual reset; signaled = builds may run */
/* The gate between the cache's thread and the joins, under nmesh_lock. tstate: where the thread is (NS_*). */
static int nmesh_closed, nmesh_busy_now, nmesh_held, nmesh_deferred, nmesh_joining, nmesh_gate, nmesh_tstate;
/* The held build's ID, the open join's tick and sequence (a new one each join), a deferral's sequence. */
static uint64_t nmesh_held_id, nmesh_join_tick, nmesh_join_seq, nmesh_deferred_seq;
static nmesh_busy_fn nmesh_held_busy; /* the busy test the held build uses (X4's, or a test's) */
static double nmesh_time; /* the join's game time, the builder's TLS time inside it */
/* When the open join opened ('async': a build arriving late at its release stalled it this long). */
static LARGE_INTEGER nmesh_join_opened;
/* The open join's builds (the cache's thread adds them), folded into the receipt when it closes. */
static uint64_t nmesh_join_ids[NMESH_JOIN_MAX];
static uint8_t nmesh_join_kinds[NMESH_JOIN_MAX];
static unsigned nmesh_join_count;
static int nmesh_win_on;
static uint64_t nmesh_win_from, nmesh_win_until; /* 'async': a hot join's window */
/* A tile an 'async' rebuild made, held until its release. */
typedef struct {
    int x, z, size;
    void *data;
} nmesh_tile;
/* The build the cache's thread runs now: one at a time (X4's build lock). That thread writes it; the fields
 * the join and the agreement read (take, release, k, snapped, released, active) are under nmesh_lock. */
typedef struct {
    unsigned char *cache;
    uint64_t id, take, release, k, est_us, geoms, tiles_est, tiles, kept, skipped, merged, gather_us, prep_us,
            work_us, wait_us, stall_us, snap;
    double release_time;
    unsigned kind, members;
    int active, async, snapped, released, tiled;
    LARGE_INTEGER t0, gather_end;
    float lo[NMESH_MEMBERS][2], hi[NMESH_MEMBERS][2]; /* x, z of each merged box */
    nmesh_tile *tiles_held;
    unsigned nheld, held_cap;
} nmesh_build;
static nmesh_build nmesh_b;
/* 'agreed' release (native_gate_nav_mesh_release), under the lock: the take of the build waiting for
 * agreement (0 none; set inside its take's join, cleared at the admission that agrees or at its release),
 * this client's report (the take of the latest build that reached its release wait here) and every slot's
 * latest report. */
#define NMESH_AGREE_BYTES 4u
#define NMESH_AGREE_CAP 900u /* ticks: a build not agreed by T + max(K, cap) is released there */
static int nmesh_agreed; /* set before arming */
static uint64_t nmesh_ag_take, nmesh_ready_take, nmesh_slot_ready[GATE_CLIENTS_MAX];
static uint8_t nmesh_slot_seen[GATE_CLIENTS_MAX];
/* The agreement's status counters. */
static uint64_t nmesh_agreements, nmesh_agree_wait, nmesh_agree_max_wait, nmesh_agree_capped,
        nmesh_agree_unheard, nmesh_agree_admissions, nmesh_agree_reports, nmesh_agree_flushed;
static unsigned nmesh_agree_silent;
/* Status counters, under the lock: the build ones by the cache's thread, the join ones by the main thread. */
static uint64_t nmesh_generated, nmesh_regenerated, nmesh_join_builds, nmesh_free_builds, nmesh_waited,
        nmesh_deferrals, nmesh_held_deferred, nmesh_joins, nmesh_join_passes, nmesh_join_us,
        nmesh_max_join_us, nmesh_build_us, nmesh_max_build_us, nmesh_last_pending, nmesh_max_pending,
        nmesh_tls_set, nmesh_tls_inits, nmesh_tls_missing, nmesh_receipt_builds, nmesh_unkeyed, nmesh_gated,
        nmesh_pre_gate, nmesh_released, nmesh_gone;
static uint64_t nmesh_async_builds, nmesh_async_inline, nmesh_stalls, nmesh_stall_us, nmesh_max_stall_us,
        nmesh_gather_total_us, nmesh_max_gather_us, nmesh_merged, nmesh_merges, nmesh_tiles_swapped,
        nmesh_tiles_dropped, nmesh_tiles_skipped, nmesh_tiles_failed, nmesh_max_k, nmesh_flushed,
        nmesh_resets, nmesh_wait_us;
/* NAV_MESH_ROW per finished build: the ring (written under the lock); its count and the failures are
 * interlocked. */
typedef struct {
    uint64_t tick, id, us, time, take, gather_us, prep_us, wait_us, stall_us, tiles, kept, skipped, geoms,
            est_us, k, merged, snap;
    uint8_t kind, joined, async;
} nmesh_row;
static nmesh_row nmesh_ring[NMESH_RING];
static volatile LONG64 nmesh_rows, nmesh_failures;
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
/* Test only (native_gate_nav_mesh_slow_ms with _slot; the UI thread writes it): this client's background
 * builds wait this long before their release wait, as a slow PC's would. Only wall clock changes. */
static volatile LONG nmesh_slow_ms;
static uint64_t nmesh_slowed;
/* What the module did last, or why it failed (status stage=). Any thread. */
static const char *nmesh_stage = "idle";
/* The builder thread's TLS block. */
static unsigned char *nmesh_tls_native(void);
static nmesh_tls_fn nmesh_tls = nmesh_tls_native; /* a test's own block */
/* X4's functions the hooks call (a test's own). */
static nmesh_gather_fn nmesh_gather_call;
static nmesh_publish_fn nmesh_publish_call;
static nmesh_tile_fn nmesh_tile_call;
static nmesh_post_fn nmesh_post_call;
static nmesh_tile_ref_fn nmesh_tile_ref_call;
static nmesh_tile_remove_fn nmesh_tile_remove_call;
static nmesh_tile_add_fn nmesh_tile_add_call;
static nmesh_free_fn nmesh_free_call;
static nmesh_delete_fn nmesh_delete_call;
static nmesh_hier_fn nmesh_hier_call;
static nmesh_gtr_fn nmesh_gtr_call;
static nmesh_part_pose_fn nmesh_part_pose_call;
static nmesh_node_fn nmesh_node_call;
static volatile const unsigned char *nmesh_app_flags;

/* ---- Helpers ---- */

/* The module failed: the next tick check stops the gate (186) with stage= why. Any thread. */
static int nmesh_fail(const char *why) {
    nmesh_stage = why;
    InterlockedIncrement64(&nmesh_failures);
    return 0;
}
/* FNV-1a over a value's eight bytes. */
static uint64_t nmesh_fnv(uint64_t hash, uint64_t value) {
    for (unsigned i = 0; i < 8; i++) {
        hash ^= (value >> (8 * i)) & 0xffu;
        hash *= 0x100000001b3ull;
    }
    return hash;
}
/* Microseconds between two counter readings, or since one. */
static uint64_t nmesh_us(LARGE_INTEGER from, LARGE_INTEGER to, LARGE_INTEGER frequency) {
    return frequency.QuadPart && to.QuadPart >= from.QuadPart
                   ? (uint64_t)((to.QuadPart - from.QuadPart) * 1000000 / frequency.QuadPart)
                   : 0;
}
static uint64_t nmesh_us_since(LARGE_INTEGER from) {
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    return nmesh_us(from, now, frequency);
}
/* 'sync' and 'async' gate the cache's thread; 'observe' only writes rows. */
static int nmesh_gated_mode(void) {
    return nmesh_mode == NMESH_SYNC || nmesh_mode == NMESH_ASYNC;
}
/* The builder thread's TLS block (slot 0), made on demand as X4's own code makes it. */
static unsigned char *nmesh_tls_native(void) {
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    if (!slots || !slots[0]) {
        return NULL;
    }
    unsigned char *block = slots[0];
    if (!block[X4_OFF_THREAD_STATE_INITIALIZED]) {
        ((void (*)(void))(void *)(X4P(NMESH_TLS_INIT)))();
        ++nmesh_tls_inits;
    }
    return block[X4_OFF_THREAD_STATE_INITIALIZED] ? block : NULL;
}
/* IDs waiting in the four sets and the rebuild list (-1 unreadable). */
static int64_t nmesh_pending(const unsigned char *cache) {
    uint64_t total = 0;
    for (unsigned i = 0; i < 5; i++) {
        uint64_t n = 0;
        if (!cache || !read_local(cache + nmesh_count_offsets[i], &n, 8)) {
            return -1;
        }
        total += n;
    }
    return (int64_t)total;
}
