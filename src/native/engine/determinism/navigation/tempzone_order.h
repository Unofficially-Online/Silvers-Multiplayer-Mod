/* Tempzone order: X4's new temporary zones made by the same request, at the same place, on every PC.
 * X4 lets one new zone wait at a time. The pathing job that wins the lock makes it, at its own ship.
 * The gate parks that slot during the pass and grants the smallest request after the join, on the MoveWorker.
 * The region pass's cell zones come from the simulation and a record, not from the view this PC last drew.
 * On in every session: native_gate_tempzone_order = 'order' and native_gate_tempzone_record; _live is off.
 * Stop reason 144. Limits: the record needs native_gate_region_pass 'sync'; the Linux gate has no record.
 * History: docs/native/history/tempzone_order.md */

/* How it works.
 * FUN_140785db0's entry jumps to tz_find (thunk slot 3024), which sees every zone request. Before a joined
 * pass the gate does RunPass's slot clear itself and parks the slot, so every job asks with create=0 and the
 * misses are noted. After the join the slot goes back and, if it was free, the smallest request by (sector
 * key, position, site) is granted on the MoveWorker as the winning job would have made it. create=1 requests
 * of other code (the region pass) are answered by the record, or by the pending table without it. */

/* Entry points (callers in core/gate.c unless named).
 *   tz_arm(mode, options)            gate.tempzone_order: UI thread, before the first admitted frame; needs
 *                                    the pathing join (options bit 1) and the world identities
 *   tz_record_arm(), tz_live_arm()   gate.tempzone_record, gate.tempzone_live: right after tz_arm('order')
 *   tz_find(sector, out, pos, create)   X4 through the thunk (x4/thunk_emit.h, slot 3024): every call of
 *                                    FUN_140785db0 while armed, on any thread
 *   tz_before_release()              path_release: MoveWorker, pathing thread idle, before the pass
 *   tz_after_join()                  path_release: MoveWorker after the join and the late splices
 *   tz_check()                       the gate tick check on its turn
 *   tz_owned()                       the gate's checks of every patched site
 *   tz_restore()                     at the stop
 *   tz_status, tz_row                gate.tempzone_order_status, gate.tempzone_order_row
 *   tz_installed, tz_failures        the gate's restore check and stops; session/join/join.h
 *   tz_active_view, tz_live_sector   determinism/attention/region_camera.h
 *   tz_is_class                      presentation/ui/map_fresh.h, presentation/ui/map_specs.h
 * tz_before_release, tz_after_join and tz_check return 0 to stop the gate with reason 144.
 * Declared here, defined in determinism/physics/mass_traffic.h: mt_region_synced_now, mt_record_wait_stats.
 * The Linux gate (linux/gate_tempzone_order.h) includes this file with TZ_OWN_PLATFORM and brings its own
 * sites, hooks, arming, pins, check, restore, thread context and native calls (the #ifndef blocks here).
 * Tests (tests/test_tempzone_order.h): tz_*_override, tz_after_join_with, tz_last_ret.
 * The gate.* methods are in determinism/navigation/lua/tempzone_order_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_tempzone_order    on: 'order' (or true), after the world identities, serial pathing and
 *                                 travel determinism; 'observe' changes nothing and rows create=1 requests
 *   native_gate_tempzone_record   on: the region pass's cell zones from the record; needs 'order' and
 *                                 native_gate_region_pass 'sync'
 *   native_gate_tempzone_live     experiment, off: the slot's clear, the store and the choice read the
 *                                 simulation's zones (Windows only)
 * Stop reason 144 (TZ_STOP_REASON); stage= says why: unjoined, slot_changed, grant_exception, entry_changed,
 * block_changed, live_changed, record_key, record_zone_at, record_create, record_full.
 * Status: the slot (passes, blocks, open, cleared, granted, stored, found, waits, overflow, gone), the
 * requests (finds, misses, creates, other_*), live_*, record and rec_*. Rows TEMPZONE_ROW: kind grant, wait,
 * create, other, covered, unsynced, timeout. */

/* ---- X4 facts (the Linux gate defines its own before it includes this file) ---- */

#ifndef TZ_OWN_PLATFORM
#define TZ_FIND 0x785db0u /* zone at a position; create=1 makes one at it */
#define TZ_FIND_SIZE 0xa8u
#define TZ_FIND_SHA "b9d725f375b615af29bd9141092116e1347b36a943f8d627800eecccf5638c2d"
#define TZ_FIND_TAIL_SHA "0878324228e636043a243681b32762cd149fbe915d63c018821c9e9a05eb41ed" /* +5.. */
#define TZ_LOOKUP X4_RVA_SECTOR_LOOKUP_ZONE_IN_VIEW /* the sector's zones in the thread's component view */
#define TZ_LOOKUP_SIZE 0x21du
#define TZ_LOOKUP_SHA "ed72468a41619d7e554cc8b4aa3635b4404792b2caa5edc8b9ff719f00d7bc1f"
#define TZ_CREATE 0x7877d0u /* allocate the zone, post AddTempZoneEvent with TLS time */
#define TZ_CREATE_SIZE 0xdeu
#define TZ_CREATE_SHA "9831a1d486a8d043311abe4710da53db5af53f18eaac64de0a71b581d15c7f0f"
#define TZ_ACTIVE 0x69ed50u /* zone active in the thread's view */
#define TZ_ACTIVE_SIZE 0x69u
#define TZ_ACTIVE_SHA "f5655dbf71cf8cd3e6934a4d256dcdc2736f4dce4cfa1fe775c14e0783affd90"
#define TZ_RELEASE X4_RVA_COMPONENT_RELEASE_REF /* release a reference held in *ref */
#define TZ_RELEASE_SIZE 0x3bu
#define TZ_RELEASE_SHA "3feb054a27005972334deb6bf6ed8b88fb1f79be0753a317af894752550e82b7"
#define TZ_PATH_BLOCK 0xe91051u /* Agent_UpdatePathing: slot test, create=1, store, create=0 */
#define TZ_PATH_BLOCK_SIZE 0x1f5u
#define TZ_PATH_BLOCK_SHA "96fe36dee49386666a4cf2f104b1d96eb4d0d9cb1c0d6a6718dd3d30e6e1c2a5"
#define TZ_SWITCH_BLOCK 0xe8905cu /* the zone switch 0xe88160: the same request */
#define TZ_SWITCH_BLOCK_SIZE 0xdfu
#define TZ_SWITCH_BLOCK_SHA "22655f00a041afc1d2b51ded17cf86c5138e56e3f6c0d33a26cb8c60b4b7a8bb"
#define TZ_CLEAR_BLOCK 0xeae860u /* RunPass: clear the slot once its zone is active */
#define TZ_CLEAR_BLOCK_SIZE 0x79u
#define TZ_CLEAR_BLOCK_SHA "ea55ccbcb3c5d4dd8220aa48ab07251f29c3646446179d981d39b29fb246aca3"
#define TZ_FLAG X4_RVA_ZONE_TEMP_PENDING_FLAG
#define TZ_ZONE X4_RVA_ZONE_TEMP_PENDING_ZONE
#define TZ_LOCK X4_RVA_ZONE_TEMP_PENDING_LOCK
/* g_ComponentViewCacheIndex: the published view the jobs read */
#define TZ_VIEW X4_RVA_COMPONENT_VIEW_CACHE_INDEX
#define TZ_PATH_CREATE 0xe910a6u /* return addresses of the four request calls */
#define TZ_PATH_FIND 0xe91241u
#define TZ_SWITCH_CREATE 0xe890a6u
#define TZ_SWITCH_FIND 0xe89136u
#define TZ_THUNK 3024u
#endif
/* a component's live parent (Component::ConnectTo compares and sets it) */
#define TZ_PARENT X4_OFF_COMPONENT_PARENT
#define TZ_COMPONENT_FLAGS X4_OFF_COMPONENT_FLAGS
#define TZ_DESTROYED 0x20000u /* the flag the stock lookup and active test skip */
#define TZ_CLASS_ZONE X4_ZONE_CLASS_ZONE /* the classes the stock lookup asks of a zone (vtable 0x11e8) */
#define TZ_CLASS_SKIPPED 0x33u
#define TZ_CLASS_SECTOR 0x58u /* AddZone connects a zone to its sector */

/* ---- Constants, modes and row kinds ---- */

#define TZ_CANDIDATES 256u
#define TZ_RING 4096u
#define TZ_DOMAIN 0x58344c545a4f4e45ULL /* "X4LTZONE" */
#define TZ_STOP_REASON 144u
#define TZ_PENDING 1024u
#define TZ_PENDING_TICKS 600u
#define TZ_RECORD_CAP 4096u /* zones in flight: mine1 made 55 cells in one pass */
#define TZ_RECORD_LIMIT (TZ_RECORD_CAP * 3u / 4u)
#define TZ_UNSYNCED_FRAMES 10u
enum {
    TZ_OFF,
    TZ_ORDER,
    TZ_OBSERVE
};
/* TEMPZONE_ROW kind=. */
enum {
    TZ_ROW_GRANT = 1,
    TZ_ROW_WAIT,
    TZ_ROW_CREATE,
    TZ_ROW_OTHER,
    TZ_ROW_COVERED
};
enum {
    TZ_ROW_UNSYNCED = TZ_ROW_COVERED + 1,
    TZ_ROW_TIMEOUT
};

/* ---- Types ---- */

typedef int64_t *(*tz_find_fn)(void *, int64_t *, const void *, unsigned char);
typedef void (*tz_release_fn)(int64_t *);
typedef int64_t *(*tz_zone_at_fn)(void *sector, int64_t *out, const void *position);
typedef int64_t *(*tz_create_fn)(void *sector, int64_t *out, const void *transform);
/* A noted request: the sector, its runtime ID, the position's bits, the site. */
typedef struct {
    void *sector;
    uint64_t runtime;
    uint32_t position[4], site;
} tz_candidate_t;
/* A TEMPZONE_ROW; klass WORLD_KEY_NONE + 1: sector is a runtime ID, keyed when printed. */
typedef struct {
    uint64_t tick, sector, zone, set;
    uint32_t position[3], site, n, draws;
    uint8_t kind, thread, klass, active;
} tz_row_t;
/* A zone other code made, not active yet (the pending table). */
typedef struct {
    uint64_t sector, tick;
    uint32_t position[3];
    int64_t zone;
} tz_pending_t;
/* A zone of the record: the sector's runtime ID, the cell centre's bits, the zone. */
typedef struct {
    uint64_t sector;
    uint32_t position[3];
    uint32_t pad;
    int64_t zone;
} tz_record_t;
/* A thread's TLS game time and random word, kept around a call made in the jobs' context. */
typedef struct {
    unsigned char *tls;
    uint64_t time, word, seed, exit;
} tz_context_t;

/* ---- State ---- */

/* Set on the UI thread at arm and restore; tz_blocked and tz_open by the MoveWorker from release to join. */
static int tz_mode, tz_installed, tz_restored, tz_blocked, tz_open;
static volatile LONG tz_active;
#ifndef TZ_OWN_PLATFORM
static uint64_t tz_original_word, tz_patched_word, tz_saved_zone;
#else
static uint64_t tz_saved_zone;
#endif
static LONG tz_saved_flag;
/* The last arm step, or why the gate stops (any thread that fails). */
static const char *tz_stage = "idle";
/* Interlocked counters of the requests, on any thread. */
static volatile LONG64 tz_noted, tz_rows, tz_failures, tz_finds, tz_misses, tz_creates, tz_unblocked,
        tz_other_creates, tz_other_made, tz_other_in_pass, tz_outside;
/* The slot's counters (MoveWorker). */
static uint64_t tz_passes, tz_blocks, tz_opens, tz_cleared, tz_granted, tz_stored, tz_found, tz_waits,
        tz_overflow, tz_requests, tz_max, tz_drew, tz_unmapped, tz_gone;
/* The pass's noted requests (job threads, a slot each by tz_noted) and the rows (interlocked append). */
static tz_candidate_t tz_candidates[TZ_CANDIDATES];
static tz_row_t tz_ring[TZ_RING];
/* The pending table, under the spin lock tz_pending_lock. */
static tz_pending_t tz_pending[TZ_PENDING];
static volatile LONG tz_pending_lock;
static volatile LONG64 tz_other_same, tz_pending_evicted;
/* native_gate_tempzone_live: set at its arm; the counters are the MoveWorker's. */
static int tz_live;
static uint64_t tz_live_checks;
static uint64_t tz_live_covered;
static uint64_t tz_live_kinds;
static uint64_t tz_live_early;
/* The record, under the spin lock tz_record_lock (tz_rec_* interlocked); tz_record: set at arm and stop. */
static tz_record_t tz_records[TZ_RECORD_CAP];
static volatile LONG tz_record_lock;
static int tz_record;
static unsigned tz_rec_held, tz_rec_max;
static volatile LONG64 tz_rec_live, tz_rec_kinds, tz_rec_dropped, tz_rec_unsynced, tz_rec_sweeps,
        tz_rec_timeout;
static uint64_t tz_timeout_tick; /* the last request whose park was not seen in time */
/* The first request outside the synced pass (region thread): its image return addresses, count, tick. */
static uint32_t tz_unsynced_stack[TZ_UNSYNCED_FRAMES];
static unsigned tz_unsynced_depth;
static uint64_t tz_unsynced_tick;
/* Tests only. */
static uintptr_t tz_last_ret; /* the latest active call's return address (ABI tests) */
static tz_find_fn tz_original_override; /* tests only; NULL runs FUN_140785db0 through the thunk */
static tz_release_fn tz_release_override; /* tests only; NULL runs 0x96940 */
static tz_zone_at_fn tz_zone_at_override; /* tests only; NULL runs U::Sector::FindZoneAt */
/* In place of the MoveWorker's park: 1 synced, 0 not, 2 timeout. */
static int (*tz_record_synced_override)(void);
static tz_create_fn tz_create_override; /* tests only: in place of the creator 0x7877d0 */

/* ---- X4 sites and calls (Windows; the Linux gate brings its own) ---- */

#ifndef TZ_OWN_PLATFORM
/* U::Sector::FindZoneAt: the zone holding a position, from the live index */
#define TZ_ZONE_AT X4_RVA_SECTOR_FIND_ZONE_AT
#define TZ_ZONE_AT_SIZE 0x1ebu
#define TZ_ZONE_AT_SHA "53cc4c1a65844791e9e04f9fa0f71514601ed48f308fb97d3053141753de17d6"
#define TZ_CLASS_SLOT 0x11e8u /* IsClass, the class test 0x785b90 calls */
static tz_zone_at_fn tz_zone_at(void) {
    if (tz_zone_at_override) {
        return tz_zone_at_override;
    }
    return (tz_zone_at_fn)(X4P(TZ_ZONE_AT));
}
static int tz_is_class(unsigned char *component, unsigned klass) {
    typedef unsigned char (*tz_class_fn)(void *component, unsigned klass);
    void **vtable = *(void ***)component;
    tz_class_fn is_class = (tz_class_fn)vtable[TZ_CLASS_SLOT / sizeof(void *)];
    return is_class(component, klass) != 0;
}
static int tz_live_pins(void) {
    return hash_ok(X4P(TZ_ZONE_AT), TZ_ZONE_AT_SIZE, TZ_ZONE_AT_SHA);
}
static void tz_live_reset(void) {
    tz_live = 0;
    tz_live_checks = 0;
    tz_live_covered = 0;
    tz_live_kinds = 0;
    tz_live_early = 0;
}
#else
/* The Linux gate maps neither FindZoneAt nor IsClass: 'live' stays off there (no gate.tempzone_live). */
static tz_zone_at_fn tz_zone_at(void) {
    return tz_zone_at_override;
}
static int tz_is_class(unsigned char *component, unsigned klass) {
    (void)component;
    (void)klass;
    return 0;
}
#endif
#ifndef TZ_OWN_PLATFORM
static int tz_pins(int whole) {
    return (whole ? hash_ok(X4P(TZ_FIND), TZ_FIND_SIZE, TZ_FIND_SHA)
                  : hash_ok(X4P(TZ_FIND) + 5, TZ_FIND_SIZE - 5, TZ_FIND_TAIL_SHA)) &&
           hash_ok(X4P(TZ_LOOKUP), TZ_LOOKUP_SIZE, TZ_LOOKUP_SHA) &&
           hash_ok(X4P(TZ_CREATE), TZ_CREATE_SIZE, TZ_CREATE_SHA) &&
           hash_ok(X4P(TZ_ACTIVE), TZ_ACTIVE_SIZE, TZ_ACTIVE_SHA) &&
           hash_ok(X4P(TZ_RELEASE), TZ_RELEASE_SIZE, TZ_RELEASE_SHA) &&
           hash_ok(X4P(TZ_PATH_BLOCK), TZ_PATH_BLOCK_SIZE, TZ_PATH_BLOCK_SHA) &&
           hash_ok(X4P(TZ_SWITCH_BLOCK), TZ_SWITCH_BLOCK_SIZE, TZ_SWITCH_BLOCK_SHA) &&
           hash_ok(X4P(TZ_CLEAR_BLOCK), TZ_CLEAR_BLOCK_SIZE, TZ_CLEAR_BLOCK_SHA);
}
static int tz_owned(void) {
    return !tz_installed || *(volatile uint64_t *)(X4P(TZ_FIND)) == tz_patched_word;
}
static tz_find_fn tz_original(void) {
    return tz_original_override ? tz_original_override : (tz_find_fn)(thunk + TZ_THUNK);
}
static void tz_release_ref(int64_t *ref) {
    if (tz_release_override) {
        tz_release_override(ref);
    } else {
        ((tz_release_fn)(X4P(TZ_RELEASE)))(ref);
    }
}
#else
static tz_find_fn tz_original(void);
static void tz_release_ref(int64_t *ref);
#endif
#ifndef TZ_OWN_PLATFORM
static uint32_t tz_site(uintptr_t ret) {
    return ret >= (uintptr_t)image && X4R(ret) < 0x6fa9000u ? (uint32_t)(X4R(ret)) : 0xffffffffu;
}
#else
static uint32_t tz_site(uintptr_t ret);
#endif
#ifndef TZ_OWN_PLATFORM
/* determinism/physics/mass_traffic.h: 1 synced (the MoveWorker parked), 2 timeout. */
static int mt_region_synced_now(void);
static void mt_record_wait_stats(LONG64 *waits, LONG64 *max_us);
static int tz_record_platform_synced(void) {
    return mt_region_synced_now();
}
static void tz_record_platform_waits(LONG64 *waits, LONG64 *max_us) {
    mt_record_wait_stats(waits, max_us);
}
static tz_create_fn tz_record_platform_create(void) {
    return (tz_create_fn)(X4P(TZ_CREATE));
}
/* FindZoneAt pinned (the creator, IsClass's caller and the rest are tz_pins'). */
static int tz_record_platform_ready(void) {
    return tz_live_pins();
}
/* The image return addresses on this thread's stack (who asked outside the synced pass). */
static unsigned tz_record_platform_stack(uint32_t *out, unsigned n) {
    void *frames[48];
    unsigned got = RtlCaptureStackBackTrace(1, 48, frames, NULL), k = 0;
    for (unsigned i = 0; i < got && k < n; i++) {
        const uintptr_t at = (uintptr_t)frames[i];
        if (at >= (uintptr_t)image && X4R(at) < 0x6fa9000u) {
            out[k++] = (uint32_t)X4R(at);
        }
    }
    return k;
}
#else
static int tz_record_platform_synced(void);
static void tz_record_platform_waits(LONG64 *waits, LONG64 *max_us);
static tz_create_fn tz_record_platform_create(void);
static int tz_record_platform_ready(void);
static unsigned tz_record_platform_stack(uint32_t *out, unsigned n);
#endif
#ifndef TZ_OWN_PLATFORM
/* The job context for the call: TLS game time 0, the keyed word; leave restores both. */
static void tz_context_enter(tz_context_t *s, unsigned char *tls, uint64_t seed) {
    const uint64_t zero = 0;
    s->tls = tls;
    s->seed = s->exit = seed;
    s->time = s->word = 0;
    if (tls) {
        memcpy(&s->time, tls + X4_OFF_THREAD_STATE_GAME_TIME, 8);
        memcpy(&s->word, tls + X4_OFF_THREAD_STATE_RNG_STATE, 8);
        memcpy(tls + X4_OFF_THREAD_STATE_GAME_TIME, &zero, 8);
        memcpy(tls + X4_OFF_THREAD_STATE_RNG_STATE, &seed, 8);
    }
}
static void tz_context_leave(tz_context_t *s) {
    if (s->tls) {
        memcpy(&s->exit, s->tls + X4_OFF_THREAD_STATE_RNG_STATE, 8);
        memcpy(s->tls + X4_OFF_THREAD_STATE_GAME_TIME, &s->time, 8);
        memcpy(s->tls + X4_OFF_THREAD_STATE_RNG_STATE, &s->word, 8);
    }
}
#else
static void tz_context_enter(tz_context_t *s, unsigned char *tls, uint64_t seed);
static void tz_context_leave(tz_context_t *s);
#endif

/* ---- Zone tests ---- */

/* The stock lookup's class tests of a zone: a zone (0x6d) and not of the kind it skips (0x33). */
static int tz_zone_kind_ok(unsigned char *zone) {
    return tz_is_class(zone, TZ_CLASS_ZONE) && !tz_is_class(zone, TZ_CLASS_SKIPPED);
}
/* 0x69ed50 with the published view (as the jobs and RunPass read it), whatever thread asks. */
static int tz_active_view(const unsigned char *zone) {
    uint32_t flags = 0, view = 0, index = 0;
    if (!zone || !read_local(zone + 0x1e4, &flags, 4) || (flags & 0x20000) ||
        !read_local(X4P(TZ_VIEW), &index, 4) || index > 3 ||
        !read_local(zone + X4_OFF_COMPONENT_VIEW_BANK_FLAGS + index * 0x80, &view, 4)) {
        return 0;
    }
    return !(view & 0x40000) && (view & 0x10000);
}
/* The simulation's answer (tz_live): the sector a zone is in; NULL before its AddTempZoneEvent connects
 * it, or once it is destroyed. The same on every client at the same step, whatever each one has drawn. */
static unsigned char *tz_live_sector(const unsigned char *zone) {
    uint32_t flags = 0;
    unsigned char *parent = NULL;
    if (!zone) {
        return NULL;
    }
    if (!read_local(zone + TZ_COMPONENT_FLAGS, &flags, 4) || (flags & TZ_DESTROYED)) {
        return NULL;
    }
    if (!read_local(zone + TZ_PARENT, &parent, 8) || !parent) {
        return NULL;
    }
    if (!tz_is_class(parent, TZ_CLASS_SECTOR)) {
        return NULL;
    }
    return parent;
}
static int tz_attached(const unsigned char *zone) {
    return tz_live_sector(zone) != NULL;
}
/* Active for the slot and the grant: in the published view natively, in its sector with tz_live. */
static int tz_is_active(const unsigned char *zone) {
    if (tz_live) {
        return tz_attached(zone);
    }
    return tz_active_view(zone);
}
/* The reference a slot store takes (0xe911a9..0xe911bd). */
static void tz_addref(unsigned char *zone) {
    InterlockedCompareExchange((volatile LONG *)(zone + 0x44), 2, 1);
    InterlockedIncrement((volatile LONG *)(zone + 0x40));
}
static int tz_destroyed(const unsigned char *zone) {
    uint32_t flags = 0;
    return !zone || !read_local(zone + TZ_COMPONENT_FLAGS, &flags, 4) || (flags & TZ_DESTROYED);
}

/* ---- Rows ---- */

static void tz_append(const tz_row_t *r) {
    LONG64 index = InterlockedIncrement64(&tz_rows) - 1;
    tz_ring[(uint64_t)index % TZ_RING] = *r;
}
/* Job side: one request of the pass found no zone (lock-free append; the join orders them). */
static void tz_note(void *sector, const void *position, uint32_t site) {
    LONG64 index = InterlockedIncrement64(&tz_noted) - 1;
    if (index >= (LONG64)TZ_CANDIDATES) {
        return; /* tz_noted keeps counting: the pass is not granted */
    }
    tz_candidate_t *c = &tz_candidates[index];
    memset(c, 0, sizeof(*c));
    c->sector = sector;
    c->site = site;
    if (!sector || !read_local((unsigned char *)sector + 8, &c->runtime, 8)) {
        c->runtime = 0;
    }
    if (!read_local(position, c->position, 16)) {
        memset(c->position, 0xff, 16);
    }
}
static void tz_observe_row(uint8_t kind, void *sector, const void *position, uint32_t site, int64_t zone,
                           unsigned thread) {
    tz_row_t r;
    memset(&r, 0, sizeof(r));
    r.tick = stats.issued;
    r.kind = kind;
    r.site = site;
    r.thread = (uint8_t)thread;
    if (sector) {
        read_local((unsigned char *)sector + 8, &r.sector, 8); /* runtime ID; keyed when printed */
    }
    r.klass = WORLD_KEY_NONE + 1; /* marks a runtime ID */
    if (!read_local(position, r.position, 12)) {
        memset(r.position, 0xff, 12);
    }
    if (zone) {
        read_local((unsigned char *)zone + 8, &r.zone, 8);
        r.active = (uint8_t)tz_active_view((unsigned char *)zone);
    }
    tz_append(&r);
}
static void tz_record_row(uint8_t kind, void *sector, const void *position, uint32_t site, int64_t zone,
                          unsigned thread) {
    tz_observe_row(kind, sector, position, site, zone, thread);
}
static const char *tz_kind_name(uint8_t kind) {
    return kind == TZ_ROW_GRANT      ? "grant"
           : kind == TZ_ROW_WAIT     ? "wait"
           : kind == TZ_ROW_CREATE   ? "create"
           : kind == TZ_ROW_OTHER    ? "other"
           : kind == TZ_ROW_COVERED  ? "covered"
           : kind == TZ_ROW_UNSYNCED ? "unsynced"
           : kind == TZ_ROW_TIMEOUT  ? "timeout"
                                     : "?";
}
static int tz_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&tz_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if ((LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)TZ_RING && index < (uint64_t)(count - (LONG64)TZ_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const tz_row_t *r = &tz_ring[index % TZ_RING];
    uint64_t sector = r->sector;
    unsigned klass = r->klass;
    if (klass == WORLD_KEY_NONE + 1) { /* create/other rows: a runtime ID, keyed now */
        uint64_t key = sector ? world_identity_key(sector, &klass) : 0;
        if (key) {
            sector = key;
        } else {
            klass = WORLD_KEY_NONE;
        }
    }
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_text(&row, "kind", tz_kind_name(r->kind));
    status_hex(&row, "site", r->site);
    status_text(&row, "thread", path_thread_name(r->thread));
    status_key(&row, "sector");
    status_append_char(&row, klass == WORLD_KEY_CREATED ? 'c' : klass == WORLD_KEY_SAVED ? 's' : '-');
    status_append_text(&row, ":");
    status_append_hex64(&row, sector);
    status_key(&row, "pos");
    status_append_hex_digits(&row, r->position[0], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->position[1], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, r->position[2], 8);
    status_hex64(&row, "zone", r->zone);
    status_uint(&row, "active", r->active);
    status_uint(&row, "n", r->n);
    status_hex64(&row, "set", r->set);
    status_uint(&row, "draws", r->draws);
    return status_end(&row);
}

/* ---- Zones of other code not active yet (without the record) ---- */

/* The zones that other code's create=1 requests made, not active yet. A create=1 request for the same
 * sector and position gets that zone, not a second one (other_same=). The table holds a reference to each,
 * so a zone in it is alive; an entry goes when its zone is active, after TZ_PENDING_TICKS ticks, or at the
 * stop. Used when the record is off: the Linux gate, or a session without it. */
static void tz_pending_enter(void) {
    while (InterlockedCompareExchange(&tz_pending_lock, 1, 0)) {
    }
}
static void tz_pending_leave(void) {
    InterlockedExchange(&tz_pending_lock, 0);
}
/* 1: *out is the zone made before for this cell and not active yet, with a reference for the caller. */
static int tz_pending_take(void *sector, const void *position, int64_t *out) {
    uint64_t runtime = 0;
    uint32_t at[3];
    int64_t gone[TZ_PENDING];
    unsigned n = 0;
    int taken = 0;
    if (tz_mode != TZ_ORDER || !out || !sector || !read_local((unsigned char *)sector + 8, &runtime, 8) ||
        !runtime || !read_local(position, at, 12)) {
        return 0;
    }
    tz_pending_enter();
    for (unsigned i = 0; i < TZ_PENDING; i++) {
        tz_pending_t *p = &tz_pending[i];
        if (!p->zone) {
            continue;
        }
        if (tz_active_view((const unsigned char *)p->zone) || stats.issued - p->tick > TZ_PENDING_TICKS) {
            gone[n++] = p->zone;
            memset(p, 0, sizeof(*p));
            continue;
        }
        if (!taken && p->sector == runtime && !memcmp(p->position, at, 12)) {
            tz_addref((unsigned char *)p->zone);
            *out = p->zone;
            taken = 1;
        }
    }
    tz_pending_leave();
    for (unsigned i = 0; i < n; i++) {
        tz_release_ref(&gone[i]);
    }
    return taken;
}
static void tz_pending_add(void *sector, const void *position, int64_t zone) {
    uint64_t runtime = 0;
    uint32_t at[3];
    int64_t gone = 0;
    if (tz_mode != TZ_ORDER || !zone || !sector || !read_local((unsigned char *)sector + 8, &runtime, 8) ||
        !runtime || !read_local(position, at, 12)) {
        return;
    }
    tz_pending_enter();
    tz_pending_t *slot = NULL, *oldest = &tz_pending[0];
    int known = 0;
    for (unsigned i = 0; i < TZ_PENDING; i++) {
        tz_pending_t *p = &tz_pending[i];
        if (p->zone == zone) {
            known = 1;
        }
        if (!p->zone) {
            if (!slot) {
                slot = p;
            }
        } else if (p->tick < oldest->tick || !oldest->zone) {
            oldest = p;
        }
    }
    if (!known) {
        if (!slot) {
            slot = oldest;
            gone = slot->zone;
            InterlockedIncrement64(&tz_pending_evicted);
        } /* full: the oldest one goes (counted) */
        tz_addref((unsigned char *)zone);
        slot->zone = zone;
        slot->sector = runtime;
        slot->tick = stats.issued;
        memcpy(slot->position, at, 12);
    }
    tz_pending_leave();
    if (gone) {
        tz_release_ref(&gone);
    }
}
static void tz_pending_clear(void) {
    int64_t gone[TZ_PENDING];
    unsigned n = 0;
    tz_pending_enter();
    for (unsigned i = 0; i < TZ_PENDING; i++) {
        if (tz_pending[i].zone) {
            gone[n++] = tz_pending[i].zone;
            memset(&tz_pending[i], 0, sizeof(tz_pending[i]));
        }
    }
    tz_pending_leave();
    for (unsigned i = 0; i < n; i++) {
        tz_release_ref(&gone[i]);
    }
}

/* ---- The region record (native_gate_tempzone_record) ---- */

/* A create=1 request of code off the MoveWorker and the main thread (the region pass's cell generation) is
 * answered from the simulation, never from the published view. In the synced region pass: 1. the live zone at
 * the cell centre (FindZoneAt), 2. else the zone the region made for this cell that is not in its sector yet,
 * 3. else a new zone from X4's creator, recorded. A request outside the synced pass, or whose park was not
 * seen in time, takes the old way and is counted (rec_unsynced=, rec_timeout=) and rowed. A request without
 * a sector ID or position, a creator without a zone, or a full record fails closed (stage record_*). */
static int tz_record_synced(void) {
    return tz_record_synced_override ? tz_record_synced_override() : tz_record_platform_synced();
}
static void tz_record_enter(void) {
    while (InterlockedCompareExchange(&tz_record_lock, 1, 0)) {
    }
}
static void tz_record_leave(void) {
    InterlockedExchange(&tz_record_lock, 0);
}
static void tz_record_fail(const char *why) {
    tz_stage = why;
    InterlockedIncrement64(&tz_failures);
}
static unsigned tz_record_home(uint64_t sector, const uint32_t position[3]) {
    uint64_t h = lockstep_mix(sector ^ 0x58344c545a524543ULL); /* "X4LTZREC" */
    h = lockstep_mix(h ^ ((uint64_t)position[0] << 32 | position[1]));
    h = lockstep_mix(h ^ position[2]);
    return (unsigned)(h & (TZ_RECORD_CAP - 1u));
}
/* Under the lock: the slot of (sector, position), or the empty slot that ends its probe; UINT_MAX: full. */
static unsigned tz_record_slot(uint64_t sector, const uint32_t position[3], int *found) {
    unsigned i = tz_record_home(sector, position);
    *found = 0;
    for (unsigned n = 0; n < TZ_RECORD_CAP; n++, i = (i + 1u) & (TZ_RECORD_CAP - 1u)) {
        const tz_record_t *r = &tz_records[i];
        if (!r->zone) {
            return i;
        }
        if (r->sector == sector && !memcmp(r->position, position, 12)) {
            *found = 1;
            return i;
        }
    }
    return UINT_MAX;
}
/* Under the lock: the entry at i out, the ones after it shifted back (linear probing, no tombstones); its
 * zone (the record's reference) goes to *gone for a release outside the lock. */
static void tz_record_remove_at(unsigned i, int64_t *gone) {
    *gone = tz_records[i].zone;
    unsigned j = i;
    for (;;) {
        j = (j + 1u) & (TZ_RECORD_CAP - 1u);
        if (!tz_records[j].zone) {
            break;
        }
        const unsigned k = tz_record_home(tz_records[j].sector, tz_records[j].position);
        const int stays = i <= j ? (i < k && k <= j) : (i < k || k <= j);
        if (stays) {
            continue;
        }
        tz_records[i] = tz_records[j];
        i = j;
    }
    memset(&tz_records[i], 0, sizeof(tz_records[i]));
    if (tz_rec_held) {
        --tz_rec_held;
    }
}
/* The record's zone of (sector, position) with a reference for the caller, 0 when none. synced: an entry
 * whose zone is in its sector or destroyed leaves the record (the live index answers for it now). */
static int64_t tz_record_take(uint64_t sector, const uint32_t position[3], void *sector_object, int synced) {
    int64_t zone = 0, gone = 0;
    int found = 0;
    tz_record_enter();
    const unsigned i = tz_record_slot(sector, position, &found);
    if (found) {
        unsigned char *z = (unsigned char *)tz_records[i].zone;
        if (tz_destroyed(z) || (synced && tz_live_sector(z) == sector_object)) {
            tz_record_remove_at(i, &gone);
            InterlockedIncrement64(&tz_rec_dropped);
        } else {
            tz_addref(z);
            zone = (int64_t)z;
        }
    }
    tz_record_leave();
    if (gone) {
        tz_release_ref(&gone);
    }
    return zone;
}
/* A zone the region made, with a reference of the record's own; 0: no room (the caller fails closed). */
static int tz_record_add(uint64_t sector, const uint32_t position[3], int64_t zone) {
    int found = 0, ok = 1;
    int64_t gone = 0;
    tz_record_enter();
    unsigned i = tz_record_slot(sector, position, &found);
    if (found) {
        gone = tz_records[i].zone;
        tz_records[i].zone = 0;
    } /* a zone of a request outside the pass: the newest wins */
    if (i == UINT_MAX || (!found && tz_rec_held >= TZ_RECORD_LIMIT)) {
        ok = 0;
    } else {
        tz_addref((unsigned char *)zone);
        tz_records[i].sector = sector;
        memcpy(tz_records[i].position, position, 12);
        tz_records[i].zone = zone;
        if (!found && ++tz_rec_held > tz_rec_max) {
            tz_rec_max = tz_rec_held;
        }
    }
    tz_record_leave();
    if (gone) {
        tz_release_ref(&gone);
    }
    return ok;
}
/* MoveWorker before every pathing pass (a fixed point of the step), and at the stop with all=1: the zones in
 * their sector (the live index answers for them) or destroyed leave the record with its reference. */
static void tz_record_sweep(int all) {
    int64_t gone[64];
    if (!tz_rec_held) {
        return;
    }
    InterlockedIncrement64(&tz_rec_sweeps);
    for (;;) {
        unsigned n = 0;
        tz_record_enter();
        for (unsigned i = 0; i < TZ_RECORD_CAP && n < 64u;) {
            unsigned char *z = (unsigned char *)tz_records[i].zone;
            if (z && (all || tz_destroyed(z) || tz_live_sector(z))) {
                tz_record_remove_at(i,
                                    &gone[n++]); /* the next entry may have moved into i: look at i again */
                if (!all) {
                    InterlockedIncrement64(&tz_rec_dropped);
                }
                continue;
            }
            ++i;
        }
        tz_record_leave();
        for (unsigned i = 0; i < n; i++) {
            tz_release_ref(&gone[i]);
        }
        if (n < 64u) {
            return;
        }
    }
}
static void tz_record_clear(void) {
    tz_record_sweep(1);
}
static void tz_record_reset(void) {
    tz_record = 0;
    tz_rec_held = tz_rec_max = 0;
    tz_rec_live = tz_rec_kinds = tz_rec_dropped = tz_rec_unsynced = tz_rec_sweeps = tz_rec_timeout = 0;
    tz_unsynced_depth = 0;
    tz_unsynced_tick = 0;
    tz_timeout_tick = 0;
    memset(tz_unsynced_stack, 0, sizeof(tz_unsynced_stack));
}
/* Step 1: the live zone at the position, of a kind the stock lookup takes, in this sector; no reference. */
static int64_t tz_record_live_zone(void *sector, const void *position) {
    tz_zone_at_fn zone_at = tz_zone_at();
    float at[4] __attribute__((aligned(16))); /* an aligned copy, as the native callers pass a vector */
    int64_t found = 0;
    if (!zone_at) {
        tz_record_fail("record_zone_at");
        return 0;
    }
    memcpy(at, position, sizeof(at));
    zone_at(sector, &found, at);
    if (!found) {
        return 0;
    }
    if (tz_live_sector((const unsigned char *)found) != sector || !tz_zone_kind_ok((unsigned char *)found)) {
        InterlockedIncrement64(&tz_rec_kinds);
        return 0;
    }
    return found;
}
/* Step 3: FUN_140785db0's create: the position with the identity rotation; the creator's zone. */
static int64_t tz_record_make(void *sector, const void *position) {
    float transform[16] __attribute__((aligned(16))) = {0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    int64_t made = 0;
    tz_create_fn create = tz_create_override ? tz_create_override : tz_record_platform_create();
    memcpy(transform, position, 16);
    create(sector, &made, transform);
    return made;
}
/* A create=1 request of other code with the record on ('order'); out is the caller's empty return slot. */
static int64_t *tz_record_run(tz_find_fn original, uintptr_t ret, void *sector, int64_t *out,
                              const void *position, unsigned thread) {
    uint64_t runtime = 0;
    uint32_t at[3];
    const uint32_t site = tz_site(ret);
    InterlockedIncrement64(&tz_other_creates);
    if (!out || !sector || !read_local((unsigned char *)sector + 8, &runtime, 8) || !runtime ||
        !read_local(position, at, 12)) {
        tz_record_fail("record_key");
        return original(sector, out, position, 1);
    }
    const int synced = tz_record_synced();
    if (synced != 1) {
        /* Outside the synced pass, or the park not seen in time: the old way, counted and rowed. */
        const uint8_t kind = synced == 2 ? TZ_ROW_TIMEOUT : TZ_ROW_UNSYNCED;
        if (synced == 2) {
            InterlockedIncrement64(&tz_rec_timeout);
            tz_timeout_tick = stats.issued;
        } else if (InterlockedIncrement64(&tz_rec_unsynced) == 1) {
            tz_unsynced_tick = stats.issued;
            tz_unsynced_depth = tz_record_platform_stack(tz_unsynced_stack, TZ_UNSYNCED_FRAMES);
        }
        int64_t held = tz_record_take(runtime, at, sector, 0);
        if (held) {
            *out = held;
            InterlockedIncrement64(&tz_other_same);
            tz_record_row(kind, sector, position, site, held, thread);
            return out;
        }
        int64_t *result = original(sector, out, position, 1);
        int64_t zone = 0;
        read_local(out, &zone, 8);
        if (zone && !tz_active_view((const unsigned char *)zone)) {
            InterlockedIncrement64(&tz_other_made);
            if (thread == PATH_THREAD_PASS) {
                InterlockedIncrement64(&tz_other_in_pass);
            }
            if (!tz_record_add(runtime, at, zone)) {
                tz_record_fail("record_full");
            }
        }
        tz_record_row(kind, sector, position, site, zone, thread);
        return result;
    }
    /* 1. the simulation's zone at the cell centre */
    int64_t live = tz_record_live_zone(sector, position);
    if (live) {
        tz_addref((unsigned char *)live); /* the reference the stock lookup gives (0x785d89..0x785d95) */
        *out = live;
        InterlockedIncrement64(&tz_rec_live);
        return out;
    }
    /* 2. the zone the region made for this cell, not in its sector yet */
    int64_t held = tz_record_take(runtime, at, sector, 1);
    if (held) {
        *out = held;
        InterlockedIncrement64(&tz_other_same);
        return out;
    }
    /* 3. a new zone, recorded */
    int64_t made = tz_record_make(sector, position);
    *out = made;
    if (!made) {
        tz_record_fail("record_create");
        return out;
    }
    InterlockedIncrement64(&tz_other_made);
    if (thread == PATH_THREAD_PASS) {
        InterlockedIncrement64(&tz_other_in_pass);
    }
    tz_record_row(TZ_ROW_OTHER, sector, position, site, made, thread);
    if (!tz_record_add(runtime, at, made)) {
        tz_record_fail("record_full");
    }
    return out;
}
/* native_gate_tempzone_record: right after tz_arm('order'), on the same thread, before the first admitted
 * frame. Needs FindZoneAt pinned and, at every request, the region pass synced. */
static int tz_record_arm(void) {
    if (tz_record) {
        return stats.active; /* identical rerun after a loading-UI reload */
    }
    if (!stats.active || stats.issued || GetCurrentThreadId() != ui_thread) {
        tz_stage = "record_late";
        return 0;
    }
    if (!tz_installed || tz_mode != TZ_ORDER) {
        tz_stage = "record_needs_order";
        return 0;
    }
    if (!tz_record_platform_ready() || (!tz_create_override && !tz_record_platform_create())) {
        tz_stage = "record_pins";
        return 0;
    }
    tz_record_clear();
    tz_record_reset();
    tz_record = 1;
    return 1;
}

/* ---- Parking and granting ---- */

/* MoveWorker, the pathing thread idle, right before the pass is released. */
static int tz_before_release(void) {
    if (!tz_installed || !InterlockedCompareExchange(&tz_active, 0, 0)) {
        return 1;
    }
    InterlockedExchange64(&tz_noted, 0);
    ++tz_passes;
    if (tz_record) {
        tz_record_sweep(
                0); /* a fixed point of every step: zones now in their sector or destroyed leave the record */
    }
    if (tz_mode != TZ_ORDER) {
        return 1;
    }
    if (tz_blocked) {
        tz_stage = "unjoined";
        return 0;
    }
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(X4P(TZ_LOCK));
    volatile LONG *flag = (volatile LONG *)(X4P(TZ_FLAG));
    volatile int64_t *zone = (volatile int64_t *)(X4P(TZ_ZONE));
    EnterCriticalSection(lock);
    LONG pending = *flag;
    /* RunPass's clear, here so that RunPass finds the slot parked; with tz_live once the zone is live. */
    if (pending && *zone && tz_is_active((const unsigned char *)*zone)) {
        if (tz_live && !tz_active_view((const unsigned char *)*zone)) {
            ++tz_live_early;
        }
        int64_t held = *zone;
        *zone = 0;
        tz_release_ref(&held);
        InterlockedExchange(flag, 0);
        pending = 0;
        ++tz_cleared;
    }
    tz_open = !pending;
    if (tz_open) {
        ++tz_opens;
    }
    /* park: the flag set and the slot empty, so every request of the pass takes the create=0 lookup */
    tz_saved_flag = pending;
    tz_saved_zone = (uint64_t)*zone;
    *zone = 0;
    InterlockedExchange(flag, 1);
    tz_blocked = 1;
    ++tz_blocks;
    LeaveCriticalSection(lock);
    return 1;
}
/* Puts a parked slot back (after the join, or at a stop); 0 when a job or other code changed it meanwhile. */
static int tz_unpark(void) {
    if (!tz_blocked) {
        return 1;
    }
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(X4P(TZ_LOCK));
    volatile LONG *flag = (volatile LONG *)(X4P(TZ_FLAG));
    volatile int64_t *zone = (volatile int64_t *)(X4P(TZ_ZONE));
    EnterCriticalSection(lock);
    int intact = *flag == 1 && !*zone;
    if (intact) {
        *zone = (int64_t)tz_saved_zone;
        InterlockedExchange(flag, tz_saved_flag);
    }
    tz_blocked = 0;
    LeaveCriticalSection(lock);
    return intact;
}
static uint64_t tz_candidate_key(const tz_candidate_t *c, unsigned *klass) {
    uint64_t key = c->runtime ? world_identity_key(c->runtime, klass) : 0;
    if (!key) {
        *klass = WORLD_KEY_NONE;
        ++tz_unmapped;
        key = c->runtime;
    } /* sectors come from the save: the runtime ID is the same */
    return key;
}
static int tz_before(uint64_t ka, const tz_candidate_t *a, uint64_t kb, const tz_candidate_t *b) {
    if (ka != kb) {
        return ka < kb;
    }
    for (unsigned i = 0; i < 3; i++) {
        if (a->position[i] != b->position[i]) {
            return a->position[i] < b->position[i];
        }
    }
    return a->site < b->site;
}
/* The winning job's create=1 request, on the MoveWorker under the slot lock (0xe9108a..0xe911d7);
 * tls is the MoveWorker's TLS block (game time +0x300, word +0x318). */
static void tz_grant(unsigned char *tls, const tz_candidate_t *c, uint64_t key, unsigned klass, tz_row_t *r) {
    tz_context_t context;
    int64_t made = 0;
    uint64_t position_bits = ((uint64_t)c->position[0] << 32) | c->position[1];
    tz_context_enter(&context, tls,
                     lockstep_seed(TZ_DOMAIN, stats.issued, key, position_bits, c->position[2], klass));
    __try {
        tz_original()(c->sector, &made, c->position, 1);
    } __finally {
        tz_context_leave(&context);
    }
    r->draws = actor_all_steps(context.seed, context.exit);
    if (r->draws) {
        ++tz_drew;
    }
    ++tz_granted;
    if (!made) {
        return;
    }
    read_local((unsigned char *)made + 8, &r->zone, 8);
    r->active = (uint8_t)tz_is_active(
            (unsigned char *)made); /* with tz_live: in its sector already (a zone found) */
    if (!r->active) {
        /* a new zone: pending in the slot (with a reference of its own) until it is active */
        volatile int64_t *zone = (volatile int64_t *)(X4P(TZ_ZONE));
        int64_t old = *zone;
        tz_addref((unsigned char *)made);
        *zone = made;
        InterlockedExchange((volatile LONG *)(X4P(TZ_FLAG)), 1);
        ++tz_stored;
        if (old) {
            tz_release_ref(&old);
        }
    } else {
        ++tz_found;
    }
    tz_release_ref(&made);
}
/* tz_live: a noted request asked again against its sector's live zones, in the jobs' context (TLS game
 * time 0, as the stock job lookups stamp a found zone's use). tls: the MoveWorker's TLS block (NULL: no TLS
 * change). FindZoneAt adds no reference. 1: inside a live zone of this sector of a kind the stock lookup
 * takes, so a client whose view already showed that zone found it and made no request. */
static int tz_live_covered_by(unsigned char *tls, const tz_candidate_t *c) {
    tz_zone_at_fn zone_at = tz_zone_at();
    float position[4] __attribute__((aligned(16))); /* an aligned copy, as the native callers pass a vector */
    int64_t found = 0;
    uint64_t saved_time = 0;
    const uint64_t zero_time = 0;
    if (!zone_at || !c->sector) {
        return 0;
    }
    memcpy(position, c->position, sizeof(position));
    if (tls) {
        memcpy(&saved_time, tls + X4_OFF_THREAD_STATE_GAME_TIME, 8);
        memcpy(tls + X4_OFF_THREAD_STATE_GAME_TIME, &zero_time, 8);
    }
    __try {
        zone_at(c->sector, &found, position);
    } __finally {
        if (tls) {
            memcpy(tls + X4_OFF_THREAD_STATE_GAME_TIME, &saved_time, 8);
        }
    }
    ++tz_live_checks;
    if (!found || tz_live_sector((const unsigned char *)found) != c->sector) {
        return 0;
    }
    if (!tz_zone_kind_ok((unsigned char *)found)) {
        ++tz_live_kinds;
        return 0;
    }
    ++tz_live_covered;
    return 1;
}
/* The request a pass grants: the smallest noted one by (sector key, position bits, site), and the digest of
 * the set it was chosen from. With tz_live (and no overflow) the requests inside a live zone are left out. */
typedef struct {
    unsigned index; /* into tz_candidates; UINT_MAX: none left */
    unsigned klass;
    uint64_t key;
    uint64_t set;
    unsigned kept;
} tz_choice_t;
static void tz_choose(unsigned char *tls, LONG64 noted, tz_choice_t *choice) {
    const int filter = tz_live && noted <= (LONG64)TZ_CANDIDATES;
    unsigned count = TZ_CANDIDATES;
    if (noted < (LONG64)TZ_CANDIDATES) {
        count = (unsigned)noted;
    }
    memset(choice, 0, sizeof(*choice));
    choice->index = UINT_MAX;
    choice->klass = WORLD_KEY_NONE;
    for (unsigned i = 0; i < count; i++) {
        const tz_candidate_t *candidate = &tz_candidates[i];
        unsigned klass = WORLD_KEY_NONE;
        uint64_t key = tz_candidate_key(candidate, &klass);
        /* tz_live: a request inside a live zone came from this client's older view: left out everywhere. */
        if (filter && tz_live_covered_by(tls, candidate)) {
            continue;
        }
        ++choice->kept;
        uint64_t position_bits = ((uint64_t)candidate->position[0] << 32) | candidate->position[1];
        choice->set += lockstep_mix(
                lockstep_seed(TZ_DOMAIN, key, position_bits, candidate->position[2], candidate->site, 0));
        if (choice->index == UINT_MAX ||
            tz_before(key, candidate, choice->key, &tz_candidates[choice->index])) {
            choice->index = i;
            choice->key = key;
            choice->klass = klass;
        }
    }
}
/* tz_live, every request of the pass inside a live zone: nothing to grant. Only a client whose view lagged
 * notes such requests, so this row is its own (n: its requests); grant and wait rows are alike everywhere. */
static void tz_append_covered(LONG64 noted) {
    tz_row_t row;
    memset(&row, 0, sizeof(row));
    row.tick = stats.issued;
    row.kind = TZ_ROW_COVERED;
    row.thread = PATH_THREAD_MOVEWORKER;
    row.klass = WORLD_KEY_NONE;
    row.n = (uint32_t)(noted > UINT32_MAX ? UINT32_MAX : noted);
    tz_append(&row);
}
/* MoveWorker after the join and the drained late splices: the slot back, then at most one grant. */
static int tz_after_join_with(unsigned char *tls) {
    if (!tz_blocked) {
        return 1;
    }
    if (!tz_unpark()) {
        tz_stage = "slot_changed";
        return 0;
    }
    LONG64 noted = InterlockedCompareExchange64(&tz_noted, 0, 0);
    if (noted <= 0) {
        return 1;
    }
    const int overflow = noted > (LONG64)TZ_CANDIDATES;
    tz_choice_t choice;
    tz_choose(tls, noted, &choice);
    tz_requests += (uint64_t)noted;
    if ((uint64_t)noted > tz_max) {
        tz_max = (uint64_t)noted;
    }
    if (choice.index == UINT_MAX) {
        tz_append_covered(noted);
        return 1;
    }
    const tz_candidate_t *candidate = &tz_candidates[choice.index];
    /* The row's count: the requests the grant chose from (the same everywhere with tz_live), else all. */
    LONG64 counted = noted;
    if (tz_live && !overflow) {
        counted = (LONG64)choice.kept;
    }
    tz_row_t row;
    memset(&row, 0, sizeof(row));
    row.tick = stats.issued;
    row.sector = choice.key;
    row.klass = (uint8_t)choice.klass;
    row.site = candidate->site;
    row.thread = PATH_THREAD_MOVEWORKER;
    row.n = (uint32_t)(counted > UINT32_MAX ? UINT32_MAX : counted);
    row.set = choice.set;
    memcpy(row.position, candidate->position, 12);
    int waits = !tz_open || overflow;
    if (!waits) {
        /* the sector still the one noted (its runtime ID unchanged) */
        uint64_t runtime = 0;
        waits = !candidate->sector || !read_local((unsigned char *)candidate->sector + 8, &runtime, 8) ||
                runtime != candidate->runtime;
    }
    if (waits) {
        if (overflow) {
            ++tz_overflow;
        } else if (tz_open) {
            ++tz_gone;
        }
        ++tz_waits;
        row.kind = TZ_ROW_WAIT;
        tz_append(&row);
        return 1;
    }
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(X4P(TZ_LOCK));
    int done = 0;
    EnterCriticalSection(lock);
    __try {
        int slot_free = !*(volatile LONG *)(X4P(TZ_FLAG)) && !*(volatile int64_t *)(X4P(TZ_ZONE));
        if (slot_free) {
            tz_grant(tls, candidate, choice.key, choice.klass, &row);
            row.kind = TZ_ROW_GRANT;
        } else {
            ++tz_waits;
            row.kind = TZ_ROW_WAIT;
        }
        done = 1;
    } __finally {
        LeaveCriticalSection(lock);
        if (!done) {
            tz_stage = "grant_exception";
            InterlockedIncrement64(&tz_failures);
        }
    }
    tz_append(&row);
    return 1;
}

/* ---- The request hook ---- */

static int tz_request_site(uint32_t site) {
    return site == TZ_PATH_CREATE || site == TZ_PATH_FIND || site == TZ_SWITCH_CREATE ||
           site == TZ_SWITCH_FIND;
}
/* Every call of FUN_140785db0 while armed; ret is the caller's return address. */
static int64_t *tz_find_run(tz_find_fn original, uintptr_t ret, void *sector, int64_t *out,
                            const void *position, unsigned char create) {
    if (create && InterlockedCompareExchange(&tz_active, 0, 0) && !tz_request_site(tz_site(ret))) {
        const unsigned asking = path_thread_class();
        /* native_gate_tempzone_record: the whole request is the record's (its own last error kept) */
        if (asking != PATH_THREAD_MOVEWORKER && asking != PATH_THREAD_MAIN && tz_record &&
            tz_mode == TZ_ORDER) {
            DWORD error = GetLastError();
            tz_last_ret = ret;
            int64_t *answer = tz_record_run(original, ret, sector, out, position, asking);
            SetLastError(error);
            return answer;
        }
        /* out is the caller's empty return slot (X4's lookup constructs it): written, never read. */
        if (asking != PATH_THREAD_MOVEWORKER && asking != PATH_THREAD_MAIN &&
            tz_pending_take(sector, position, out)) {
            InterlockedIncrement64(&tz_other_creates);
            InterlockedIncrement64(&tz_other_same);
            tz_last_ret = ret;
            return out;
        }
    }
    int64_t *result = original(sector, out, position, create);
    if (!InterlockedCompareExchange(&tz_active, 0, 0)) {
        return result;
    }
    DWORD error = GetLastError();
    uint32_t site = tz_site(ret);
    int64_t zone = 0;
    unsigned thread = path_thread_class();
    tz_last_ret = ret;
    if (out) {
        read_local(out, &zone, 8);
    }
    int request = tz_request_site(site);
    if (!request) {
        if (create && thread != PATH_THREAD_MOVEWORKER && thread != PATH_THREAD_MAIN) {
            InterlockedIncrement64(&tz_other_creates);
            if (zone && !tz_active_view((const unsigned char *)zone)) {
                InterlockedIncrement64(&tz_other_made);
                if (thread == PATH_THREAD_PASS) {
                    InterlockedIncrement64(&tz_other_in_pass);
                }
                tz_observe_row(TZ_ROW_OTHER, sector, position, site, zone, thread);
                tz_pending_add(sector, position, zone);
            }
        }
    } else if (thread != PATH_THREAD_PASS) {
        InterlockedIncrement64(&tz_outside);
    } else {
        InterlockedIncrement64(create ? &tz_creates : &tz_finds);
        if (!create && !zone) {
            InterlockedIncrement64(&tz_misses);
        }
        if (tz_mode == TZ_ORDER) {
            if (create) {
                InterlockedIncrement64(&tz_unblocked); /* a job saw the flag clear in a parked pass */
            } else if (!zone) {
                tz_note(sector, position, site);
            }
        } else if (create) {
            tz_observe_row(TZ_ROW_CREATE, sector, position, site, zone, thread);
        }
    }
    SetLastError(error);
    return result;
}

/* ---- Install, check, restore (Windows; the Linux gate brings its own) ---- */

#ifndef TZ_OWN_PLATFORM
/* noinline: the return address read is the native caller's (entered by jmp from the thunk). */
static __attribute__((noinline)) int64_t *tz_find(void *sector, int64_t *out, const void *position,
                                                  unsigned char create) {
    return tz_find_run(tz_original(), (uintptr_t)__builtin_return_address(0), sector, out, position, create);
}
static int tz_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(TZ_FIND), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(TZ_FIND)), (LONG64)value,
                                                             (LONG64)expected);
    VirtualProtect(X4P(TZ_FIND), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(TZ_FIND), 8);
    return actual == expected;
}
/* Before the first admitted frame, on the UI thread; needs the pathing join and the world identities. */
static int tz_arm(int mode, unsigned options) {
    if (tz_installed) {
        return stats.active && mode == tz_mode; /* Identical rerun after a loading-UI reload. */
    }
    if ((mode != TZ_ORDER && mode != TZ_OBSERVE) || !stats.active || (boot_mode && boot_phase) ||
        stats.issued || GetCurrentThreadId() != ui_thread || !(options & 1)) {
        return 0;
    }
    if (!world_identity_installed) {
        tz_stage = "needs";
        return 0;
    }
    if (!tz_pins(1)) {
        tz_stage = "pins";
        return 0;
    }
    intptr_t distance = thunk ? (intptr_t)(thunk + TZ_THUNK + 32) - (intptr_t)(X4P(TZ_FIND) + 5) : 0;
    if (!thunk || distance < INT32_MIN || distance > INT32_MAX || !thunk_slot_ready(TZ_THUNK)) {
        tz_stage = "thunk";
        return 0;
    }
    tz_noted = tz_rows = tz_failures = tz_finds = tz_misses = tz_creates = tz_unblocked = tz_other_creates =
            tz_other_made = tz_other_in_pass = tz_outside = 0;
    tz_passes = tz_blocks = tz_opens = tz_cleared = tz_granted = tz_stored = tz_found = tz_waits =
            tz_overflow = tz_requests = tz_max = tz_drew = tz_unmapped = tz_gone = 0;
    tz_blocked = tz_open = 0;
    tz_live_reset(); /* a new install starts without 'live'; tz_live_arm follows when the session asks for it */
    tz_record_clear();
    tz_record_reset(); /* and without the record; tz_record_arm likewise */
    memcpy(&tz_original_word, X4P(TZ_FIND), 8);
    tz_patched_word = tz_original_word;
    unsigned char *patch = (unsigned char *)&tz_patched_word;
    patch[0] = 0xe9;
    int32_t rel = (int32_t)distance;
    memcpy(patch + 1, &rel, 4);
    tz_mode = mode;
    InterlockedExchange(&tz_active, 1);
    if (!tz_swap(tz_original_word, tz_patched_word)) {
        InterlockedExchange(&tz_active, 0);
        tz_stage = "entry";
        return 0;
    }
    tz_installed = 1;
    tz_restored = 0;
    tz_stage = "armed";
    return 1;
}
#endif
#ifndef TZ_OWN_PLATFORM
/* native_gate_tempzone_live: right after tz_arm('order'), on the same thread and before the first admitted
 * frame, so every client grants by the same rule from the first pass. */
static int tz_live_arm(void) {
    if (tz_live) {
        return stats.active; /* identical rerun after a loading-UI reload */
    }
    if (!stats.active || stats.issued || GetCurrentThreadId() != ui_thread) {
        tz_stage = "live_late";
        return 0;
    }
    if (!tz_installed || tz_mode != TZ_ORDER) {
        tz_stage = "live_needs_order";
        return 0;
    }
    if (!tz_live_pins()) {
        tz_stage = "live_pins";
        return 0;
    }
    tz_live_reset();
    tz_live = 1;
    return 1;
}
#endif
#ifndef TZ_OWN_PLATFORM
static int tz_after_join(void) {
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    return tz_after_join_with(slots ? (unsigned char *)slots[0] : NULL);
}
/* Main-thread tick check; any failure stops the gate with reason 144. */
static int tz_check(void) {
    if (InterlockedCompareExchange64(&tz_failures, 0, 0)) {
        return 0;
    }
    const char *why = !tz_owned()                  ? "entry_changed"
                      : !tz_pins(0)                ? "block_changed"
                      : tz_live && !tz_live_pins() ? "live_changed"
                                                   : NULL;
    if (why) {
        tz_stage = why;
        InterlockedIncrement64(&tz_failures);
        return 0;
    }
    return 1;
}
static void tz_restore(void) {
    InterlockedExchange(&tz_active, 0);
    tz_pending_clear();
    tz_record_clear(); /* the record's zones give their references back */
    tz_record = 0;
    tz_unpark(); /* a slot changed meanwhile stays as it is */
    if (!tz_installed) {
        return;
    }
    if (!tz_swap(tz_patched_word, tz_original_word)) {
        return; /* a foreign value stays */
    }
    tz_installed = 0;
    tz_restored = 1;
}
#endif

/* ---- Status ---- */

static int tz_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_text(&row, "mode", tz_mode == TZ_ORDER ? "order" : tz_mode == TZ_OBSERVE ? "observe" : "off");
    status_int(&row, "installed", tz_installed);
    status_u64(&row, "passes", tz_passes);
    status_u64(&row, "blocks", tz_blocks);
    status_u64(&row, "open", tz_opens);
    status_u64(&row, "cleared", tz_cleared);
    status_u64(&row, "granted", tz_granted);
    status_u64(&row, "stored", tz_stored);
    status_u64(&row, "found", tz_found);
    status_u64(&row, "waits", tz_waits);
    status_u64(&row, "overflow", tz_overflow);
    status_u64(&row, "gone", tz_gone);
    status_u64(&row, "requests", tz_requests);
    status_u64(&row, "max", tz_max);
    status_i64(&row, "finds", tz_finds);
    status_i64(&row, "misses", tz_misses);
    status_i64(&row, "creates", tz_creates);
    status_i64(&row, "unblocked", tz_unblocked);
    status_i64(&row, "other_creates", tz_other_creates);
    status_i64(&row, "other_made", tz_other_made);
    status_i64(&row, "other_in_pass", tz_other_in_pass);
    status_i64(&row, "outside", tz_outside);
    status_u64(&row, "drew", tz_drew);
    status_u64(&row, "unmapped", tz_unmapped);
    status_i64(&row, "rows", tz_rows);
    status_int(&row, "restored", tz_restored);
    status_text(&row, "stage", tz_stage);
    status_i64(&row, "failures", tz_failures);
    status_i64(&row, "other_same", tz_other_same);
    status_i64(&row, "pending_evicted", tz_pending_evicted);
    status_int(&row, "live", tz_live);
    status_u64(&row, "live_checks", tz_live_checks);
    status_u64(&row, "live_covered", tz_live_covered);
    status_u64(&row, "live_kinds", tz_live_kinds);
    status_u64(&row, "live_early", tz_live_early);
    if (!status_fits(&row)) {
        return 0;
    }
    /* native_gate_tempzone_record: the first unsynced request (tick, stack), the region thread's waits. */
    LONG64 waits = 0, wait_max_us = 0;
    tz_record_platform_waits(&waits, &wait_max_us);
    char stack[TZ_UNSYNCED_FRAMES * 9 + 1] = "-";
    for (unsigned i = 0, at = 0; i < tz_unsynced_depth && i < TZ_UNSYNCED_FRAMES; i++) {
        const int w = snprintf(stack + at, sizeof(stack) - at, "%s%x", i ? "," : "", tz_unsynced_stack[i]);
        if (w <= 0 || (size_t)w >= sizeof(stack) - at) {
            break;
        }
        at += (unsigned)w;
    }
    status_int(&row, "record", tz_record);
    status_i64(&row, "rec_live", tz_rec_live);
    status_i64(&row, "rec_kinds", tz_rec_kinds);
    status_uint(&row, "rec_held", tz_rec_held);
    status_uint(&row, "rec_max", tz_rec_max);
    status_i64(&row, "rec_dropped", tz_rec_dropped);
    status_i64(&row, "rec_sweeps", tz_rec_sweeps);
    status_i64(&row, "rec_unsynced", tz_rec_unsynced);
    status_key(&row, "unsynced_at");
    status_append_u64(&row, tz_unsynced_tick);
    status_append_text(&row, ":");
    status_append_text(&row, stack);
    status_i64(&row, "rec_timeout", tz_rec_timeout);
    status_u64(&row, "timeout_at", tz_timeout_tick);
    status_i64(&row, "rec_waits", waits);
    status_i64(&row, "rec_wait_max_us", wait_max_us);
    if (!status_fits(&row)) {
        return 0;
    }
    return status_length(&row);
}
