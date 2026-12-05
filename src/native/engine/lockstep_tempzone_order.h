/* Determinism fix, DEFAULT OFF: the parallel pathing pass's tempzone requests
 * granted in a portable order (native_gate_tempzone_order = 'order' or true;
 * 'observe' changes nothing and logs the native requests; needs
 * native_gate_world_identities and native_gate_serial_pathing, 'order' also
 * native_gate_travel_snapshot).
 * long-L21 and full-G1: 8bddc and ac854 warped into new tempzones at 1990/1991
 * on one client and 1991/1990 on the other; full-G1o: a7366/a738f (2245), a7351
 * (2256) and a737a (2292) warped at the same ticks on both clients, and from
 * 2400 only their motion differs. Their warps carry time 0 and space 0.
 * Mechanism (X4 9.00, static):
 * - Agent_UpdatePathing 0xe8f250 and the zone switch 0xe88160 run in the
 *   pathing batch jobs that RunPass 0xeae3c0 queues on the JobThreadManager.
 *   Those threads keep TLS game time 0, so everything they post (the warps
 *   through the batch command lists) carries time 0.
 * - An agent outside its zone (more than 50 km from the centre, or its path
 *   space and parent differ) asks FUN_140785db0(sector, &zone, position,
 *   create) for a zone at its position. The lookup 0x785b90 only sees zones
 *   active in the component view the thread reads (TLS+0x314 0: the view the
 *   main thread publishes, g_ComponentViewCacheIndex).
 * - One new tempzone may be pending process-wide: flag 0x3d72b88, zone
 *   0x3d72c40, critical section 0x3d72c48. The first job to take the lock while
 *   the flag is clear asks with create=1 (0xe910a1, 0xe890a1): 0x7877d0
 *   allocates the zone AT THAT AGENT'S POSITION (0x95f480, AutoIDMap) and posts
 *   an AddTempZoneEvent deferred to the sector; the job stores the zone in the
 *   slot and sets the flag. Every other agent of the pass asks with create=0
 *   (0xe9123c, 0xe89131), finds nothing and asks again in a later pass. RunPass
 *   clears the slot before queuing the jobs once the zone is active (0x69ed50).
 * So which agent gets the next zone, and where that zone is placed, is decided
 * by which job thread reaches the lock first. Two ships that need zones far
 * apart swap ticks (G1); ships flying together all enter one zone at the same
 * tick on both clients, but its origin is a different ship's position, so
 * their zone-relative motion differs (G1o). The zones are made off the
 * MoveWorker, so the created identities leave them unnamed (CREATED_ROW
 * kind=foreign macro=tempzone): the ships in them show parent 0 with flags bit
 * 0x10 and their warp rows space=0.
 * 'order': before each joined pass is released this module does RunPass's
 * clear on the MoveWorker (same published view), parks the slot and sets the
 * flag, so every request of the pass takes the create=0 lookup; RunPass then
 * finds nothing to clear. The entry of FUN_140785db0 (prologue relocated to
 * thunk 3024) records every lookup from the two create=0 request sites that
 * finds no zone: sector and position. After the join (late splices drained)
 * the slot is put back and, when it was free at the pass start, the smallest
 * request by (sector key, position bits, site) is granted as the winning job
 * would have: create=1 at its position under the slot lock, TLS game time 0 as
 * on a job, the TLS word keyed by (tick, sector key, position) and restored,
 * and the zone stored in the slot while it is not active. A pending zone still
 * defers every request, as natively. The zone is now made on the MoveWorker at
 * a fixed point of the frame, so it gets a created identity. A request that
 * finds a zone behaves as natively on either path: the lookup returns only
 * zones that pass the same active test in the reading view. Differences left:
 * the creator's lookup reads the MoveWorker's view, and a creating request
 * natively skipped the store when the agent was still inside its current
 * zone's shape (rare: it is past the 50 km test). 'observe' logs every
 * create=1 request of a pass (site, thread, sector, position, zone).
 * Counted, never arbitrated: request calls outside a joined pass (outside),
 * and create=1 calls from other code off the MoveWorker and the main thread
 * (other_creates). The image has one such caller: 0xee7290 (0xee7c7a), reached
 * only from U::Regions::RegionManager::Run 0xef30b0 through 0xeea8a0. It asks
 * for the zone at a region cell's centre ((cell index * size * 2000) in the
 * sector), so where a zone it makes sits does not depend on thread timing; the
 * region thread runs one pass at a time, cells in its own order, and
 * native_gate_region_pass 'sync' runs that pass between the end of a frame and
 * the next gate tick (MoveWorker parked, no pathing pass, slot untouched), so
 * when it asks is fixed too. Without 'sync' the region pass overlaps the next
 * frame and its timing is the region pass's class, not this slot's. long-L23:
 * other_creates=34 by tick 2 on both clients, no tempzone created then (the
 * cells found zones). other_made counts those calls that return a zone not yet
 * active in the published view (a new one; a found zone always passes that
 * test) and logs a TEMPZONE_ROW kind=other for each (site, thread, sector,
 * cell position, zone), other_in_pass those made while a joined pathing pass
 * runs (the only overlap that could race the grant's allocation). A zone made
 * there stays unnamed by the created identities (not the MoveWorker).
 * other_same (18 Nov, a full mission matrix, tick 13456): the region thread made the same four cell zones twice on one
 * client, in the tick after a player's ship was put next to a station far away: RUNTIME_IDS_ROW threads=121/0/8 against
 * 121/0/4, other_creates 27 against 23, and from the next tick eight AddTempZoneEvent against four, each with its
 * sector's handler objects (the clients apart for good, in the runtime IDs only). A zone the creator made is active
 * only after its AddTempZoneEvent, so a second generation of the same cells before that finds nothing and makes them
 * again; whether a second generation comes that early is the region thread's timing on that client (its kicks: the
 * MoveWorker's at the frame's end and the resume 0x8d3e30). With 'order' the zones this path made are remembered while
 * they are not active (with a reference, at most TZ_PENDING, for TZ_PENDING_TICKS ticks): a create=1 request of other
 * code for the same sector and position gets that zone, with a reference of its own, and makes none. Counted
 * (other_same); a request for a cell whose zone is active is X4's lookup as before.
 * The table holds TZ_PENDING zones (32 until 27 Nov). Take mine1 (the showcase, 27 Nov): player 1's ship alone was put
 * beside a miner in an asteroid field of The Reach at tick 343; at 346 the region pass made the 55 cell zones around it
 * (identical rows and IDs on both clients), more than the table held, so its first 23 had left it again. Client 2's region
 * thread asked those cells a second time in the same tick, before the zones were active, and made 24 of them again (shared
 * IDs 0x16a901.. of the next ones, TEMPZONE_ORDER other_made 79 against 55, other_same 33 against 1); client 1's did not.
 * The rid part apart from 347, the cells' content (Sector::OnAddTempZoneEvent, 791 objects twice) at 350. Now 1024 zones;
 * an entry that goes while its zone is still pending is counted (pending_evicted=, D.WATCH: a full table is loud).
 * Pins: FUN_140785db0 (tail after the relocated prologue), the
 * lookup, the creator, the active check, the reference release, both request
 * blocks and RunPass's clear. Every gate tick re-checks the entry and the pins;
 * a failure (also a slot changed during a parked pass) stops the gate with
 * reason 144 (the transition rows, the other census-zone diagnostic of this
 * class, have their own 145 since 1 November 2026). Stop puts a parked slot back
 * and restores the entry by CAS. */
/* The Linux gate (linux/gate_tempzone_order.h) defines the sites, the slot and the view for its executable, and its own
 * hooks, arming, pins, check, restore, thread context and native calls. */
#ifndef TZ_OWN_PLATFORM
#define TZ_FIND 0x785db0u             /* zone at a position; create=1 makes one at it */
#define TZ_FIND_SIZE 0xa8u
#define TZ_FIND_SHA "b9d725f375b615af29bd9141092116e1347b36a943f8d627800eecccf5638c2d"
#define TZ_FIND_TAIL_SHA "0878324228e636043a243681b32762cd149fbe915d63c018821c9e9a05eb41ed" /* +5.. */
#define TZ_LOOKUP 0x785b90u           /* the sector's zones in the thread's component view */
#define TZ_LOOKUP_SIZE 0x21du
#define TZ_LOOKUP_SHA "ed72468a41619d7e554cc8b4aa3635b4404792b2caa5edc8b9ff719f00d7bc1f"
#define TZ_CREATE 0x7877d0u           /* allocate the zone, post AddTempZoneEvent with TLS time */
#define TZ_CREATE_SIZE 0xdeu
#define TZ_CREATE_SHA "9831a1d486a8d043311abe4710da53db5af53f18eaac64de0a71b581d15c7f0f"
#define TZ_ACTIVE 0x69ed50u           /* zone active in the thread's view */
#define TZ_ACTIVE_SIZE 0x69u
#define TZ_ACTIVE_SHA "f5655dbf71cf8cd3e6934a4d256dcdc2736f4dce4cfa1fe775c14e0783affd90"
#define TZ_RELEASE 0x96940u           /* release a reference held in *ref */
#define TZ_RELEASE_SIZE 0x3bu
#define TZ_RELEASE_SHA "3feb054a27005972334deb6bf6ed8b88fb1f79be0753a317af894752550e82b7"
#define TZ_PATH_BLOCK 0xe91051u       /* Agent_UpdatePathing: slot test, create=1, store, create=0 */
#define TZ_PATH_BLOCK_SIZE 0x1f5u
#define TZ_PATH_BLOCK_SHA "96fe36dee49386666a4cf2f104b1d96eb4d0d9cb1c0d6a6718dd3d30e6e1c2a5"
#define TZ_SWITCH_BLOCK 0xe8905cu     /* the zone switch 0xe88160: the same request */
#define TZ_SWITCH_BLOCK_SIZE 0xdfu
#define TZ_SWITCH_BLOCK_SHA "22655f00a041afc1d2b51ded17cf86c5138e56e3f6c0d33a26cb8c60b4b7a8bb"
#define TZ_CLEAR_BLOCK 0xeae860u      /* RunPass: clear the slot once its zone is active */
#define TZ_CLEAR_BLOCK_SIZE 0x79u
#define TZ_CLEAR_BLOCK_SHA "ea55ccbcb3c5d4dd8220aa48ab07251f29c3646446179d981d39b29fb246aca3"
#define TZ_FLAG 0x3d72b88u
#define TZ_ZONE 0x3d72c40u
#define TZ_LOCK 0x3d72c48u
#define TZ_VIEW 0x38f4eb4u            /* g_ComponentViewCacheIndex: the published view the jobs read */
#define TZ_PATH_CREATE 0xe910a6u      /* return addresses of the four request calls */
#define TZ_PATH_FIND 0xe91241u
#define TZ_SWITCH_CREATE 0xe890a6u
#define TZ_SWITCH_FIND 0xe89136u
#define TZ_THUNK 3024u
#endif
#define TZ_CANDIDATES 256u
#define TZ_RING 4096u
#define TZ_DOMAIN 0x58344c545a4f4e45ULL /* "X4LTZONE" */
#define TZ_STOP_REASON 144u
enum {TZ_OFF,TZ_ORDER,TZ_OBSERVE};
enum {TZ_ROW_GRANT=1,TZ_ROW_WAIT,TZ_ROW_CREATE,TZ_ROW_OTHER,TZ_ROW_COVERED};
typedef int64_t *(*tz_find_fn)(void *,int64_t *,const void *,unsigned char);
typedef void (*tz_release_fn)(int64_t *);
typedef struct {void *sector;uint64_t runtime;uint32_t position[4],site;} tz_candidate_t;
typedef struct {uint64_t tick,sector,zone,set;uint32_t position[3],site,n,draws;uint8_t kind,thread,klass,active;} tz_row_t;
static int tz_mode,tz_installed,tz_restored,tz_blocked,tz_open;
static volatile LONG tz_active;
#ifndef TZ_OWN_PLATFORM
static uint64_t tz_original_word,tz_patched_word,tz_saved_zone;
#else
static uint64_t tz_saved_zone;
#endif
static LONG tz_saved_flag;
static volatile LONG64 tz_noted,tz_rows,tz_failures,tz_finds,tz_misses,tz_creates,tz_unblocked,tz_other_creates,tz_other_made,tz_other_in_pass,tz_outside;
#define TZ_PENDING 1024u
#define TZ_PENDING_TICKS 600u
typedef struct {uint64_t sector,tick;uint32_t position[3];int64_t zone;} tz_pending_t;
static tz_pending_t tz_pending[TZ_PENDING];
static volatile LONG tz_pending_lock;
static volatile LONG64 tz_other_same,tz_pending_evicted;
static uint64_t tz_passes,tz_blocks,tz_opens,tz_cleared,tz_granted,tz_stored,tz_found,tz_waits,tz_overflow,tz_requests,tz_max,tz_drew,tz_unmapped,tz_gone;
static tz_candidate_t tz_candidates[TZ_CANDIDATES];
static tz_row_t tz_ring[TZ_RING];
static uintptr_t tz_last_ret; /* the latest active call's return address (ABI tests) */
static tz_find_fn tz_original_override; /* tests only; NULL runs FUN_140785db0 through the thunk */
static tz_release_fn tz_release_override; /* tests only; NULL runs 0x96940 */
static const char *tz_stage="idle";
/* native_gate_tempzone_live, DEFAULT OFF ('order' only; Windows): the slot's clear, the grant's store and the choice
 * among a pass's requests read the simulation's own zones, not this client's published component view.
 *
 * Why (mission sweep run 20261123-170615, a rid-only split at 29918: the watching client noted one request more and
 * granted one temporary zone more between 29880 and 29940; a replay of the same plan did not split, so it is timing):
 * the requests' lookup 0x785b90 walks the sector's zones of the view bank g_ComponentViewCacheIndex (sector+0xf0..0xf8
 * of bank*0x80) and takes a zone only when its view word there has 0x10000 (the active test 0x69ed50 is the same
 * read). That index is written in one place, 0xef41e0 at 0xef42cc: on the main thread from X4::FrameTick (0xfa338b), once
 * per rendered frame, waiting only for the pathing batches' reader count 0x3d79110, so between two batches of one pass
 * (lockstep_path_transforms.h); the MoveWorker side of 0xef41e0 (from UniverseFrameUpdate, 0x9fe5a4) rotates its own
 * banks. A zone joins its sector in the simulation when its AddTempZoneEvent runs (U::Sector::vfunc21 0x784fe0 ->
 * AddZone 0x786ac0 -> Component::ConnectTo 0x3d6e50: its live parent +0x70 becomes the sector) and is in a published
 * bank only after a later main-thread frame. A client that renders fewer frames per simulation step (a slower window,
 * a catch-up) reads an older bank in that pass: one of its agents misses a new zone the other client's agent finds,
 * its request is noted, and the grant makes a second zone (proven by code reading; which zone and agent it was in that
 * run is not known).
 * 'live': the slot is cleared once its zone is in its sector in the simulation (tz_live_sector: not destroyed, its
 * live parent +0x70 a sector, class 0x58), not once this client shows it; the grant stores its zone by the same test;
 * and every noted request is asked again against the sector's live zones before the smallest is chosen, on the
 * MoveWorker after the join: U::Sector::FindZoneAt 0x7858e0 (the sector's live index +0xa8 and the live containment
 * test 0x83b710, which Agent_UpdatePathing also uses; the lookup MD scripts use) in the jobs' context (TLS game time 0:
 * it stamps the zone's use, 0x8439d0, as the stock job lookups do, with their 0). A request inside a live zone of this
 * sector of a kind the stock lookup takes (IsClass 0x6d, not 0x33) is left out: the client whose view showed that zone
 * found it and noted nothing. A request no live zone holds misses in every view, so every client chooses among the
 * same requests, grants the same one at the same pass and writes the same grant/wait row (n = the requests chosen
 * from). Not changed: which pass an agent enters a zone it finds (each client's view, as natively; the sweep's replay
 * stayed in sync with about 60 requests apart), an overflowing pass (more than TZ_CANDIDATES requests: not asked, as
 * before), a FindZoneAt answer of a skipped kind over a zone the stock lookup would take (kept, counted). Rows: kind=
 * covered when every request of a pass was left out (that client's own row). Counted: live_checks (requests asked
 * again), live_covered (left out), live_kinds (inside a live zone of a skipped kind: kept), live_early (slot clears
 * before this client's view showed the zone). Linux twin (linux/gate_tempzone_order.h): needs FindZoneAt's and
 * IsClass's Linux addresses (and its vtable slot) mapped and pinned, a gate.tempzone_live binding and its own tests;
 * until then the Linux gate has no binding and the probe refuses the option there. */
static int tz_live;
static uint64_t tz_live_checks;
static uint64_t tz_live_covered;
static uint64_t tz_live_kinds;
static uint64_t tz_live_early;
typedef int64_t *(*tz_zone_at_fn)(void *sector,int64_t *out,const void *position);
static tz_zone_at_fn tz_zone_at_override; /* tests only; NULL runs U::Sector::FindZoneAt */
#define TZ_PARENT 0x70u                  /* a component's live parent (Component::ConnectTo compares and sets it) */
#define TZ_COMPONENT_FLAGS 0x1e4u
#define TZ_DESTROYED 0x20000u            /* the flag the stock lookup and active test skip */
#define TZ_CLASS_ZONE 0x6du              /* the classes the stock lookup asks of a zone (vtable 0x11e8) */
#define TZ_CLASS_SKIPPED 0x33u
#define TZ_CLASS_SECTOR 0x58u            /* AddZone connects a zone to its sector */
#ifndef TZ_OWN_PLATFORM
#define TZ_ZONE_AT 0x7858e0u             /* U::Sector::FindZoneAt: the zone holding a position, from the live index */
#define TZ_ZONE_AT_SIZE 0x1ebu
#define TZ_ZONE_AT_SHA "53cc4c1a65844791e9e04f9fa0f71514601ed48f308fb97d3053141753de17d6"
#define TZ_CLASS_SLOT 0x11e8u            /* IsClass, the class test 0x785b90 calls */
static tz_zone_at_fn tz_zone_at(void) {
    if(tz_zone_at_override) {
        return tz_zone_at_override;
    }
    return (tz_zone_at_fn)(X4P(TZ_ZONE_AT));
}
static int tz_is_class(unsigned char *component,unsigned klass) {
    typedef unsigned char (*tz_class_fn)(void *component,unsigned klass);
    void **vtable=*(void***)component;
    tz_class_fn is_class=(tz_class_fn)vtable[TZ_CLASS_SLOT/sizeof(void*)];
    return is_class(component,klass)!=0;
}
static int tz_live_pins(void) {
    return hash_ok(X4P(TZ_ZONE_AT),TZ_ZONE_AT_SIZE,TZ_ZONE_AT_SHA);
}
static void tz_live_reset(void) {
    tz_live=0;
    tz_live_checks=0;
    tz_live_covered=0;
    tz_live_kinds=0;
    tz_live_early=0;
}
#else
/* The Linux gate maps neither FindZoneAt nor IsClass: 'live' stays off there (it has no gate.tempzone_live). */
static tz_zone_at_fn tz_zone_at(void) {
    return tz_zone_at_override;
}
static int tz_is_class(unsigned char *component,unsigned klass) {
    (void)component;
    (void)klass;
    return 0;
}
#endif
/* The stock lookup's class tests of a zone: a zone (0x6d) and not of the kind it skips (0x33). */
static int tz_zone_kind_ok(unsigned char *zone) {
    return tz_is_class(zone,TZ_CLASS_ZONE) && !tz_is_class(zone,TZ_CLASS_SKIPPED);
}
#ifndef TZ_OWN_PLATFORM
static int tz_pins(int whole) {
    return (whole?hash_ok(X4P(TZ_FIND),TZ_FIND_SIZE,TZ_FIND_SHA):hash_ok(X4P(TZ_FIND)+5,TZ_FIND_SIZE-5,TZ_FIND_TAIL_SHA)) &&
        hash_ok(X4P(TZ_LOOKUP),TZ_LOOKUP_SIZE,TZ_LOOKUP_SHA) && hash_ok(X4P(TZ_CREATE),TZ_CREATE_SIZE,TZ_CREATE_SHA) &&
        hash_ok(X4P(TZ_ACTIVE),TZ_ACTIVE_SIZE,TZ_ACTIVE_SHA) && hash_ok(X4P(TZ_RELEASE),TZ_RELEASE_SIZE,TZ_RELEASE_SHA) &&
        hash_ok(X4P(TZ_PATH_BLOCK),TZ_PATH_BLOCK_SIZE,TZ_PATH_BLOCK_SHA) && hash_ok(X4P(TZ_SWITCH_BLOCK),TZ_SWITCH_BLOCK_SIZE,TZ_SWITCH_BLOCK_SHA) &&
        hash_ok(X4P(TZ_CLEAR_BLOCK),TZ_CLEAR_BLOCK_SIZE,TZ_CLEAR_BLOCK_SHA);
}
static int tz_owned(void) {return !tz_installed || *(volatile uint64_t*)(X4P(TZ_FIND))==tz_patched_word;}
static tz_find_fn tz_original(void) {return tz_original_override?tz_original_override:(tz_find_fn)(thunk+TZ_THUNK);}
static void tz_release_ref(int64_t *ref) {
    if(tz_release_override) tz_release_override(ref);else ((tz_release_fn)(X4P(TZ_RELEASE)))(ref);
}
#else
static tz_find_fn tz_original(void);
static void tz_release_ref(int64_t *ref);
#endif
/* 0x69ed50 with the published view (as the jobs and RunPass read it), whatever thread asks. */
static int tz_active_view(const unsigned char *zone) {
    uint32_t flags=0,view=0,index=0;
    if(!zone || !read_local(zone+0x1e4,&flags,4) || (flags&0x20000) || !read_local(X4P(TZ_VIEW),&index,4) || index>3 ||
       !read_local(zone+0x11c+index*0x80,&view,4)) return 0;
    return !(view&0x40000) && (view&0x10000);
}
/* The simulation's own answer (tz_live): the sector a zone is in, NULL before its AddTempZoneEvent (the creator
 * 0x7877d0 only allocates it and posts the event; AddZone connects it) or once it is destroyed. The same on every client
 * at the same step, whatever each one has drawn. */
static unsigned char *tz_live_sector(const unsigned char *zone) {
    uint32_t flags=0;
    unsigned char *parent=NULL;
    if(!zone) {
        return NULL;
    }
    if(!read_local(zone+TZ_COMPONENT_FLAGS,&flags,4) || (flags&TZ_DESTROYED)) {
        return NULL;
    }
    if(!read_local(zone+TZ_PARENT,&parent,8) || !parent) {
        return NULL;
    }
    if(!tz_is_class(parent,TZ_CLASS_SECTOR)) {
        return NULL;
    }
    return parent;
}
static int tz_attached(const unsigned char *zone) {
    return tz_live_sector(zone)!=NULL;
}
/* Whether a zone counts as active for the slot and the grant: the published view natively, the simulation with tz_live. */
static int tz_is_active(const unsigned char *zone) {
    if(tz_live) {
        return tz_attached(zone);
    }
    return tz_active_view(zone);
}
/* The reference a slot store takes (0xe911a9..0xe911bd). */
static void tz_addref(unsigned char *zone) {
    InterlockedCompareExchange((volatile LONG*)(zone+0x44),2,1);InterlockedIncrement((volatile LONG*)(zone+0x40));
}
#ifndef TZ_OWN_PLATFORM
static uint32_t tz_site(uintptr_t ret) {
    return ret>=(uintptr_t)image && X4R(ret)<0x6fa9000u?(uint32_t)(X4R(ret)):0xffffffffu;
}
#else
static uint32_t tz_site(uintptr_t ret);
#endif
static void tz_append(const tz_row_t *r) {LONG64 index=InterlockedIncrement64(&tz_rows)-1;tz_ring[(uint64_t)index%TZ_RING]=*r;}
/* Job side: one request of the pass found no zone (lock-free append; the join orders them). */
static void tz_note(void *sector,const void *position,uint32_t site) {
    LONG64 index=InterlockedIncrement64(&tz_noted)-1;
    if(index>=(LONG64)TZ_CANDIDATES) return; /* tz_noted keeps counting: the pass is not granted */
    tz_candidate_t *c=&tz_candidates[index];memset(c,0,sizeof(*c));c->sector=sector;c->site=site;
    if(!sector || !read_local((unsigned char*)sector+8,&c->runtime,8)) c->runtime=0;
    if(!read_local(position,c->position,16)) memset(c->position,0xff,16);
}
static void tz_observe_row(uint8_t kind,void *sector,const void *position,uint32_t site,int64_t zone,unsigned thread) {
    tz_row_t r;memset(&r,0,sizeof(r));r.tick=stats.issued;r.kind=kind;r.site=site;r.thread=(uint8_t)thread;
    if(sector) read_local((unsigned char*)sector+8,&r.sector,8); /* runtime ID; keyed when printed */
    r.klass=WORLD_KEY_NONE+1; /* marks a runtime ID */
    if(!read_local(position,r.position,12)) memset(r.position,0xff,12);
    if(zone) {read_local((unsigned char*)zone+8,&r.zone,8);r.active=(uint8_t)tz_active_view((unsigned char*)zone);}
    tz_append(&r);
}
/* The zones other code's create=1 made that are not active yet. The table holds a reference to each, so a zone in it is
 * alive; an entry goes when its zone is active or after TZ_PENDING_TICKS ticks, and all of them at the stop. */
static void tz_pending_enter(void) {while(InterlockedCompareExchange(&tz_pending_lock,1,0)) {}}
static void tz_pending_leave(void) {InterlockedExchange(&tz_pending_lock,0);}
/* 1: *out is the zone made for this sector and position before, not active yet, with a reference for the caller. */
static int tz_pending_take(void *sector,const void *position,int64_t *out) {
    uint64_t runtime=0;uint32_t at[3];int64_t gone[TZ_PENDING];unsigned n=0;int taken=0;
    if(tz_mode!=TZ_ORDER || !out || !sector || !read_local((unsigned char*)sector+8,&runtime,8) || !runtime || !read_local(position,at,12)) return 0;
    tz_pending_enter();
    for(unsigned i=0;i<TZ_PENDING;i++) {
        tz_pending_t *p=&tz_pending[i];
        if(!p->zone) continue;
        if(tz_active_view((const unsigned char*)p->zone) || stats.issued-p->tick>TZ_PENDING_TICKS) {gone[n++]=p->zone;memset(p,0,sizeof(*p));continue;}
        if(!taken && p->sector==runtime && !memcmp(p->position,at,12)) {tz_addref((unsigned char*)p->zone);*out=p->zone;taken=1;}
    }
    tz_pending_leave();
    for(unsigned i=0;i<n;i++) tz_release_ref(&gone[i]);
    return taken;
}
static void tz_pending_add(void *sector,const void *position,int64_t zone) {
    uint64_t runtime=0;uint32_t at[3];int64_t gone=0;
    if(tz_mode!=TZ_ORDER || !zone || !sector || !read_local((unsigned char*)sector+8,&runtime,8) || !runtime || !read_local(position,at,12)) return;
    tz_pending_enter();
    tz_pending_t *slot=NULL,*oldest=&tz_pending[0];int known=0;
    for(unsigned i=0;i<TZ_PENDING;i++) {
        tz_pending_t *p=&tz_pending[i];
        if(p->zone==zone) known=1;
        if(!p->zone) {if(!slot) slot=p;}
        else if(p->tick<oldest->tick || !oldest->zone) oldest=p;
    }
    if(!known) {
        if(!slot) {slot=oldest;gone=slot->zone;InterlockedIncrement64(&tz_pending_evicted);}   /* full: the oldest one goes (counted) */
        tz_addref((unsigned char*)zone);slot->zone=zone;slot->sector=runtime;slot->tick=stats.issued;memcpy(slot->position,at,12);
    }
    tz_pending_leave();
    if(gone) tz_release_ref(&gone);
}
static void tz_pending_clear(void) {
    int64_t gone[TZ_PENDING];unsigned n=0;
    tz_pending_enter();
    for(unsigned i=0;i<TZ_PENDING;i++) if(tz_pending[i].zone) {gone[n++]=tz_pending[i].zone;memset(&tz_pending[i],0,sizeof(tz_pending[i]));}
    tz_pending_leave();
    for(unsigned i=0;i<n;i++) tz_release_ref(&gone[i]);
}
/* native_gate_tempzone_record (4 Dec, ON by default with 'order'): the region pass's cell zones decided from a record that
 * is the same on every client at every step, never from the published view.
 *
 * Why (third time of this class; the user's live game of 4 Dec, run 20261204-160125): the rid digest part apart from tick
 * 14437 for good, right after a view point changed sector (VIEW_POINTS sector_moves 29 -> 30 between 14420 and 14480);
 * TEMPZONE_ORDER other_creates and other_same equal on both clients, other_made 963 against 964, and the extra runtime
 * IDs the creator 0x7877d0 on the region thread and its AddTempZoneEvent's objects on the MoveWorker. other_same (18 Nov)
 * caught the same cell asked twice before its zone was active; this one was a cell whose centre lay in a zone that one
 * client's published view showed active and the other's did not yet: X4's lookup 0x785b90 found it on one client and
 * FUN_140785db0 made a new zone on the other. The bank the lookup reads (g_ComponentViewCacheIndex, a thread without the
 * view flag TLS+0x314) is the one the main thread last published (0xef41e0); whether that publish came before or after
 * a cell's lookup in the synced region pass is thread timing (render frames, the view cache writers, the region pass
 * as one reader with native_gate_region_reader or one per cell without it), and it differs between PCs.
 *
 * The record (a create=1 request of code off the MoveWorker and the main thread: the region generation 0xee7290 at
 * 0xee7c7a, the image's only such caller). During the synced region pass (native_gate_region_pass 'sync': the
 * MoveWorker parked in its frame-start wait, tz_record_synced) the answer is, in this order:
 *   1. the zone the simulation has at the cell centre: U::Sector::FindZoneAt 0x7858e0 (the sector's live index +0xa8,
 *      the live containment test, the stock lookup's choice among zones: priority, then distance; it stamps the zone's
 *      use 0x8439d0 with the thread's game time as the stock lookup does for a zone it finds), taken when it is of a kind
 *      the stock lookup takes (IsClass 0x6d, not 0x33) and in this sector in the simulation (tz_live_sector: its live
 *      parent the sector, not destroyed), with a reference for the caller as the lookup gives one;
 *   2. else a zone the region made for this sector and this exact cell centre that is not in its sector yet (made, its
 *      AddTempZoneEvent not run): that zone, with a reference for the caller (a second generation of the cell before the
 *      event: other_same, as since 18 Nov);
 *   3. else a new zone: X4's creator 0x7877d0 called as FUN_140785db0 calls it (the cell centre with the identity
 *      rotation), without the lookup on the published view; recorded with a reference of the record's own.
 * Every input is the simulation at that step: the live index and parents (written by the MoveWorker only, parked), the
 * record (filled by step 3, emptied of zones in their sector or destroyed only by a synced request and by the sweep on
 * the MoveWorker before every pathing pass, a fixed point of the step) and the region pass's own requests in its own
 * order. No client reads a published bank, so no thread timing changes an answer, whatever the region reader, the view
 * cache writers or the render frames do.
 * The region thread waits for the MoveWorker's park before its request (lockstep_mass_traffic.h mt_region_synced_now:
 * the MoveWorker kicks the pass at its frame's end and parks right after; the user's test of 4 Dec found 3-4 % of the
 * requests ahead of the park, not the same ones on two clients). A park not seen within 20 ms (or a world teardown)
 * counts rec_timeout= and is logged as a TEMPZONE_ROW kind=timeout; the probe writes an ERROR row for every one. Other
 * requests outside the synced pass (another thread, native_gate_region_pass not 'sync') count rec_unsynced= (kind=
 * unsynced; the first one's tick and stack in unsynced_at=). Both take the old way: the record answers a cell it holds
 * (any state), else X4's own lookup and creator; such a request is not deterministic, and these rows say it happened.
 * Fails closed (stop reason 144, stage record_*): a request without a readable sector ID or position, a creator that
 * made no zone, a record without room (TZ_RECORD_CAP). Status: record= rec_live= (step 1) rec_kinds= (FindZoneAt's zone
 * of a skipped kind or not in the sector: not taken) other_same= (step 2) other_made= (step 3) rec_held= rec_max=
 * rec_dropped= rec_unsynced=. */
#define TZ_RECORD_CAP 4096u               /* zones in flight: mine1 made 55 cells in one pass */
#define TZ_RECORD_LIMIT (TZ_RECORD_CAP*3u/4u)
typedef struct {uint64_t sector;uint32_t position[3];uint32_t pad;int64_t zone;} tz_record_t;
static tz_record_t tz_records[TZ_RECORD_CAP];
static volatile LONG tz_record_lock;
static int tz_record;
static unsigned tz_rec_held,tz_rec_max;
static volatile LONG64 tz_rec_live,tz_rec_kinds,tz_rec_dropped,tz_rec_unsynced,tz_rec_sweeps,tz_rec_timeout;
static uint64_t tz_timeout_tick;   /* the last request whose park was not seen in time */
static int (*tz_record_synced_override)(void);   /* tests only: in place of the MoveWorker's park (1, 0, 2 timeout) */
typedef int64_t *(*tz_create_fn)(void *sector,int64_t *out,const void *transform);
static tz_create_fn tz_create_override;           /* tests only: in place of the creator 0x7877d0 */
#define TZ_UNSYNCED_FRAMES 10u
static uint32_t tz_unsynced_stack[TZ_UNSYNCED_FRAMES];   /* the first unsynced request's image return addresses */
static unsigned tz_unsynced_depth;
static uint64_t tz_unsynced_tick;
#ifndef TZ_OWN_PLATFORM
static int mt_region_synced_now(void);            /* lockstep_mass_traffic.h: 1 synced (the MoveWorker parked), 2 timeout */
static void mt_record_wait_stats(LONG64 *waits,LONG64 *max_us);
static int tz_record_platform_synced(void) {return mt_region_synced_now();}
static void tz_record_platform_waits(LONG64 *waits,LONG64 *max_us) {mt_record_wait_stats(waits,max_us);}
static tz_create_fn tz_record_platform_create(void) {return (tz_create_fn)(X4P(TZ_CREATE));}
/* FindZoneAt pinned (the creator, IsClass's caller and the rest are tz_pins'). */
static int tz_record_platform_ready(void) {return tz_live_pins();}
/* The image return addresses on this thread's stack (who asked outside the synced pass). */
static unsigned tz_record_platform_stack(uint32_t *out,unsigned n) {
    void *frames[48];
    unsigned got=RtlCaptureStackBackTrace(1,48,frames,NULL),k=0;
    for(unsigned i=0;i<got && k<n;i++) {
        const uintptr_t at=(uintptr_t)frames[i];
        if(at>=(uintptr_t)image && X4R(at)<0x6fa9000u) out[k++]=(uint32_t)X4R(at);
    }
    return k;
}
#else
static int tz_record_platform_synced(void);
static void tz_record_platform_waits(LONG64 *waits,LONG64 *max_us);
static tz_create_fn tz_record_platform_create(void);
static int tz_record_platform_ready(void);
static unsigned tz_record_platform_stack(uint32_t *out,unsigned n);
#endif
static int tz_record_synced(void) {return tz_record_synced_override?tz_record_synced_override():tz_record_platform_synced();}
static void tz_record_enter(void) {while(InterlockedCompareExchange(&tz_record_lock,1,0)) {}}
static void tz_record_leave(void) {InterlockedExchange(&tz_record_lock,0);}
static void tz_record_fail(const char *why) {tz_stage=why;InterlockedIncrement64(&tz_failures);}
static unsigned tz_record_home(uint64_t sector,const uint32_t position[3]) {
    uint64_t h=lockstep_mix(sector^0x58344c545a524543ULL);   /* "X4LTZREC" */
    h=lockstep_mix(h^((uint64_t)position[0]<<32|position[1]));
    h=lockstep_mix(h^position[2]);
    return (unsigned)(h&(TZ_RECORD_CAP-1u));
}
/* Under the lock: the slot of (sector, position), or the empty slot that ends its probe (UINT_MAX: the table is full). */
static unsigned tz_record_slot(uint64_t sector,const uint32_t position[3],int *found) {
    unsigned i=tz_record_home(sector,position);
    *found=0;
    for(unsigned n=0;n<TZ_RECORD_CAP;n++,i=(i+1u)&(TZ_RECORD_CAP-1u)) {
        const tz_record_t *r=&tz_records[i];
        if(!r->zone) return i;
        if(r->sector==sector && !memcmp(r->position,position,12)) {*found=1;return i;}
    }
    return UINT_MAX;
}
/* Under the lock: the entry at i out, the entries after it shifted back (linear probing without tombstones); its zone
 * (the record's reference) goes to *gone for a release outside the lock. */
static void tz_record_remove_at(unsigned i,int64_t *gone) {
    *gone=tz_records[i].zone;
    unsigned j=i;
    for(;;) {
        j=(j+1u)&(TZ_RECORD_CAP-1u);
        if(!tz_records[j].zone) break;
        const unsigned k=tz_record_home(tz_records[j].sector,tz_records[j].position);
        const int stays=i<=j?(i<k && k<=j):(i<k || k<=j);
        if(stays) continue;
        tz_records[i]=tz_records[j];
        i=j;
    }
    memset(&tz_records[i],0,sizeof(tz_records[i]));
    if(tz_rec_held) --tz_rec_held;
}
static int tz_destroyed(const unsigned char *zone) {
    uint32_t flags=0;
    return !zone || !read_local(zone+TZ_COMPONENT_FLAGS,&flags,4) || (flags&TZ_DESTROYED);
}
/* The record's zone of (sector, position) with a reference for the caller, 0 when none. synced: an entry whose zone is
 * in its sector or destroyed leaves the record (the live index answers for it from now on) and none is given. */
static int64_t tz_record_take(uint64_t sector,const uint32_t position[3],void *sector_object,int synced) {
    int64_t zone=0,gone=0;
    int found=0;
    tz_record_enter();
    const unsigned i=tz_record_slot(sector,position,&found);
    if(found) {
        unsigned char *z=(unsigned char*)tz_records[i].zone;
        if(tz_destroyed(z) || (synced && tz_live_sector(z)==sector_object)) {
            tz_record_remove_at(i,&gone);
            InterlockedIncrement64(&tz_rec_dropped);
        }
        else {
            tz_addref(z);
            zone=(int64_t)z;
        }
    }
    tz_record_leave();
    if(gone) tz_release_ref(&gone);
    return zone;
}
/* A zone the region made, with a reference of the record's own; 0: no room (the caller fails closed). */
static int tz_record_add(uint64_t sector,const uint32_t position[3],int64_t zone) {
    int found=0,ok=1;
    int64_t gone=0;
    tz_record_enter();
    unsigned i=tz_record_slot(sector,position,&found);
    if(found) {gone=tz_records[i].zone;tz_records[i].zone=0;}   /* a zone of a request outside the pass: the newest wins */
    if(i==UINT_MAX || (!found && tz_rec_held>=TZ_RECORD_LIMIT)) ok=0;
    else {
        tz_addref((unsigned char*)zone);
        tz_records[i].sector=sector;
        memcpy(tz_records[i].position,position,12);
        tz_records[i].zone=zone;
        if(!found && ++tz_rec_held>tz_rec_max) tz_rec_max=tz_rec_held;
    }
    tz_record_leave();
    if(gone) tz_release_ref(&gone);
    return ok;
}
/* MoveWorker before every pathing pass (a fixed point of the step), and at the stop with all=1: the zones that are in
 * their sector (the live index answers for them) or destroyed leave the record with its reference. */
static void tz_record_sweep(int all) {
    int64_t gone[64];
    if(!tz_rec_held) return;
    InterlockedIncrement64(&tz_rec_sweeps);
    for(;;) {
        unsigned n=0;
        tz_record_enter();
        for(unsigned i=0;i<TZ_RECORD_CAP && n<64u;) {
            unsigned char *z=(unsigned char*)tz_records[i].zone;
            if(z && (all || tz_destroyed(z) || tz_live_sector(z))) {
                tz_record_remove_at(i,&gone[n++]);   /* the next entry may have moved into i: look at i again */
                if(!all) InterlockedIncrement64(&tz_rec_dropped);
                continue;
            }
            ++i;
        }
        tz_record_leave();
        for(unsigned i=0;i<n;i++) tz_release_ref(&gone[i]);
        if(n<64u) return;
    }
}
static void tz_record_clear(void) {tz_record_sweep(1);}
static void tz_record_reset(void) {
    tz_record=0;tz_rec_held=tz_rec_max=0;tz_rec_live=tz_rec_kinds=tz_rec_dropped=tz_rec_unsynced=tz_rec_sweeps=tz_rec_timeout=0;
    tz_unsynced_depth=0;tz_unsynced_tick=0;tz_timeout_tick=0;memset(tz_unsynced_stack,0,sizeof(tz_unsynced_stack));
}
/* Step 1: the sector's live zone at the position, of a kind the stock lookup takes and in this sector; no reference. */
static int64_t tz_record_live_zone(void *sector,const void *position) {
    tz_zone_at_fn zone_at=tz_zone_at();
    float at[4] __attribute__((aligned(16)));   /* an aligned copy, as the native callers pass a vector */
    int64_t found=0;
    if(!zone_at) {tz_record_fail("record_zone_at");return 0;}
    memcpy(at,position,sizeof(at));
    zone_at(sector,&found,at);
    if(!found) return 0;
    if(tz_live_sector((const unsigned char*)found)!=sector || !tz_zone_kind_ok((unsigned char*)found)) {
        InterlockedIncrement64(&tz_rec_kinds);
        return 0;
    }
    return found;
}
/* Step 3: FUN_140785db0's create (0x785df6..0x785e3a): the position with the identity rotation, the creator's zone. */
static int64_t tz_record_make(void *sector,const void *position) {
    float transform[16] __attribute__((aligned(16)))={0,0,0,0, 1,0,0,0, 0,1,0,0, 0,0,1,0};
    int64_t made=0;
    tz_create_fn create=tz_create_override?tz_create_override:tz_record_platform_create();
    memcpy(transform,position,16);
    create(sector,&made,transform);
    return made;
}
static void tz_record_row(uint8_t kind,void *sector,const void *position,uint32_t site,int64_t zone,unsigned thread) {
    tz_observe_row(kind,sector,position,site,zone,thread);
}
enum {TZ_ROW_UNSYNCED=TZ_ROW_COVERED+1,TZ_ROW_TIMEOUT};
/* A create=1 request of other code with the record on ('order'); out is the caller's empty return slot. */
static int64_t *tz_record_run(tz_find_fn original,uintptr_t ret,void *sector,int64_t *out,const void *position,unsigned thread) {
    uint64_t runtime=0;
    uint32_t at[3];
    const uint32_t site=tz_site(ret);
    InterlockedIncrement64(&tz_other_creates);
    if(!out || !sector || !read_local((unsigned char*)sector+8,&runtime,8) || !runtime || !read_local(position,at,12)) {
        tz_record_fail("record_key");
        return original(sector,out,position,1);
    }
    const int synced=tz_record_synced();
    if(synced!=1) {
        /* outside the synced pass, or the park not seen in time: the record's zone (any state), else X4's own answer;
         * counted and logged (the first unsynced one's stack kept for the status: who asked) */
        const uint8_t kind=synced==2?TZ_ROW_TIMEOUT:TZ_ROW_UNSYNCED;
        if(synced==2) {InterlockedIncrement64(&tz_rec_timeout);tz_timeout_tick=stats.issued;}
        else if(InterlockedIncrement64(&tz_rec_unsynced)==1) {
            tz_unsynced_tick=stats.issued;
            tz_unsynced_depth=tz_record_platform_stack(tz_unsynced_stack,TZ_UNSYNCED_FRAMES);
        }
        int64_t held=tz_record_take(runtime,at,sector,0);
        if(held) {
            *out=held;
            InterlockedIncrement64(&tz_other_same);
            tz_record_row(kind,sector,position,site,held,thread);
            return out;
        }
        int64_t *result=original(sector,out,position,1);
        int64_t zone=0;
        read_local(out,&zone,8);
        if(zone && !tz_active_view((const unsigned char*)zone)) {
            InterlockedIncrement64(&tz_other_made);if(thread==PATH_THREAD_PASS) InterlockedIncrement64(&tz_other_in_pass);
            if(!tz_record_add(runtime,at,zone)) tz_record_fail("record_full");
        }
        tz_record_row(kind,sector,position,site,zone,thread);
        return result;
    }
    /* 1. the simulation's zone at the cell centre */
    int64_t live=tz_record_live_zone(sector,position);
    if(live) {
        tz_addref((unsigned char*)live);   /* the reference the stock lookup gives (0x785d89..0x785d95) */
        *out=live;
        InterlockedIncrement64(&tz_rec_live);
        return out;
    }
    /* 2. the zone the region made for this cell, not in its sector yet */
    int64_t held=tz_record_take(runtime,at,sector,1);
    if(held) {
        *out=held;
        InterlockedIncrement64(&tz_other_same);
        return out;
    }
    /* 3. a new zone, recorded */
    int64_t made=tz_record_make(sector,position);
    *out=made;
    if(!made) {tz_record_fail("record_create");return out;}
    InterlockedIncrement64(&tz_other_made);if(thread==PATH_THREAD_PASS) InterlockedIncrement64(&tz_other_in_pass);
    tz_record_row(TZ_ROW_OTHER,sector,position,site,made,thread);
    if(!tz_record_add(runtime,at,made)) tz_record_fail("record_full");
    return out;
}
static int tz_request_site(uint32_t site) {return site==TZ_PATH_CREATE || site==TZ_PATH_FIND || site==TZ_SWITCH_CREATE || site==TZ_SWITCH_FIND;}
/* Every call of FUN_140785db0 while armed; ret is the caller's return address. */
static int64_t *tz_find_run(tz_find_fn original,uintptr_t ret,void *sector,int64_t *out,const void *position,unsigned char create) {
    if(create && InterlockedCompareExchange(&tz_active,0,0) && !tz_request_site(tz_site(ret))) {
        const unsigned asking=path_thread_class();
        /* native_gate_tempzone_record: the whole request is the record's (its own last error kept) */
        if(asking!=PATH_THREAD_MOVEWORKER && asking!=PATH_THREAD_MAIN && tz_record && tz_mode==TZ_ORDER) {
            DWORD error=GetLastError();
            tz_last_ret=ret;
            int64_t *answer=tz_record_run(original,ret,sector,out,position,asking);
            SetLastError(error);
            return answer;
        }
        /* out is the caller's empty return slot (X4's lookup constructs it): written, never read. */
        if(asking!=PATH_THREAD_MOVEWORKER && asking!=PATH_THREAD_MAIN && tz_pending_take(sector,position,out)) {
            InterlockedIncrement64(&tz_other_creates);InterlockedIncrement64(&tz_other_same);tz_last_ret=ret;return out;
        }
    }
    int64_t *result=original(sector,out,position,create);
    if(!InterlockedCompareExchange(&tz_active,0,0)) return result;
    DWORD error=GetLastError();
    uint32_t site=tz_site(ret);int64_t zone=0;unsigned thread=path_thread_class();tz_last_ret=ret;
    if(out) read_local(out,&zone,8);
    int request=tz_request_site(site);
    if(!request) {
        if(create && thread!=PATH_THREAD_MOVEWORKER && thread!=PATH_THREAD_MAIN) {
            InterlockedIncrement64(&tz_other_creates);
            if(zone && !tz_active_view((const unsigned char*)zone)) {
                InterlockedIncrement64(&tz_other_made);if(thread==PATH_THREAD_PASS) InterlockedIncrement64(&tz_other_in_pass);
                tz_observe_row(TZ_ROW_OTHER,sector,position,site,zone,thread);
                tz_pending_add(sector,position,zone);
            }
        }
    }
    else if(thread!=PATH_THREAD_PASS) InterlockedIncrement64(&tz_outside);
    else {
        InterlockedIncrement64(create?&tz_creates:&tz_finds);
        if(!create && !zone) InterlockedIncrement64(&tz_misses);
        if(tz_mode==TZ_ORDER) {
            if(create) InterlockedIncrement64(&tz_unblocked); /* a job saw the flag clear in a parked pass */
            else if(!zone) tz_note(sector,position,site);
        } else if(create) tz_observe_row(TZ_ROW_CREATE,sector,position,site,zone,thread);
    }
    SetLastError(error);return result;
}
#ifndef TZ_OWN_PLATFORM
/* noinline: the return address read is the native caller's (entered by jmp from the thunk). */
static __attribute__((noinline)) int64_t *tz_find(void *sector,int64_t *out,const void *position,unsigned char create) {
    return tz_find_run(tz_original(),(uintptr_t)__builtin_return_address(0),sector,out,position,create);
}
static int tz_swap(uint64_t expected,uint64_t value) {
    DWORD old,ignored;if(!VirtualProtect(X4P(TZ_FIND),8,PAGE_EXECUTE_READWRITE,&old)) return 0;
    uint64_t actual=(uint64_t)InterlockedCompareExchange64((volatile LONG64*)(X4P(TZ_FIND)),(LONG64)value,(LONG64)expected);
    VirtualProtect(X4P(TZ_FIND),8,old,&ignored);FlushInstructionCache(GetCurrentProcess(),X4P(TZ_FIND),8);return actual==expected;
}
/* Before the first admitted frame, on the MoveWorker; needs the pathing join (options&1) and the world identities. */
static int tz_arm(int mode,unsigned options) {
    if(tz_installed) return stats.active && mode==tz_mode; /* Identical rerun after a loading-UI reload. */
    if((mode!=TZ_ORDER && mode!=TZ_OBSERVE) || !stats.active || (boot_mode && boot_phase) || stats.issued ||
       GetCurrentThreadId()!=ui_thread || !(options&1)) return 0;
    if(!world_identity_installed) {tz_stage="needs";return 0;}
    if(!tz_pins(1)) {tz_stage="pins";return 0;}
    intptr_t distance=thunk?(intptr_t)(thunk+TZ_THUNK+32)-(intptr_t)(X4P(TZ_FIND)+5):0;
    if(!thunk || distance<INT32_MIN || distance>INT32_MAX || !thunk_slot_ready(TZ_THUNK)) {tz_stage="thunk";return 0;}
    tz_noted=tz_rows=tz_failures=tz_finds=tz_misses=tz_creates=tz_unblocked=tz_other_creates=tz_other_made=tz_other_in_pass=tz_outside=0;
    tz_passes=tz_blocks=tz_opens=tz_cleared=tz_granted=tz_stored=tz_found=tz_waits=tz_overflow=tz_requests=tz_max=tz_drew=tz_unmapped=tz_gone=0;
    tz_blocked=tz_open=0;
    tz_live_reset();   /* a new install starts without 'live'; tz_live_arm follows when the session asks for it */
    tz_record_clear();tz_record_reset();   /* and without the record; tz_record_arm likewise */
    memcpy(&tz_original_word,X4P(TZ_FIND),8);tz_patched_word=tz_original_word;
    unsigned char *patch=(unsigned char*)&tz_patched_word;patch[0]=0xe9;int32_t rel=(int32_t)distance;memcpy(patch+1,&rel,4);
    tz_mode=mode;InterlockedExchange(&tz_active,1);
    if(!tz_swap(tz_original_word,tz_patched_word)) {InterlockedExchange(&tz_active,0);tz_stage="entry";return 0;}
    tz_installed=1;tz_restored=0;tz_stage="armed";return 1;
}
#endif
#ifndef TZ_OWN_PLATFORM
/* native_gate_tempzone_live: right after tz_arm in 'order', on the same thread and before the first admitted frame, so
 * every client grants by the same rule from the first pass. The Linux gate has no FindZoneAt mapped: it does not bind
 * gate.tempzone_live, and the probe refuses the option there. */
static int tz_live_arm(void) {
    if(tz_live) {
        return stats.active;   /* identical rerun after a loading-UI reload */
    }
    if(!stats.active || stats.issued || GetCurrentThreadId()!=ui_thread) {
        tz_stage="live_late";
        return 0;
    }
    if(!tz_installed || tz_mode!=TZ_ORDER) {
        tz_stage="live_needs_order";
        return 0;
    }
    if(!tz_live_pins()) {
        tz_stage="live_pins";
        return 0;
    }
    tz_live_reset();
    tz_live=1;
    return 1;
}
#endif
/* native_gate_tempzone_record: right after tz_arm in 'order', on the same thread and before the first admitted frame
 * (lua gate.tempzone_record()). Needs FindZoneAt pinned and, at every request, the region pass synced. */
static int tz_record_arm(void) {
    if(tz_record) {
        return stats.active;   /* identical rerun after a loading-UI reload */
    }
    if(!stats.active || stats.issued || GetCurrentThreadId()!=ui_thread) {
        tz_stage="record_late";
        return 0;
    }
    if(!tz_installed || tz_mode!=TZ_ORDER) {
        tz_stage="record_needs_order";
        return 0;
    }
    if(!tz_record_platform_ready() || (!tz_create_override && !tz_record_platform_create())) {
        tz_stage="record_pins";
        return 0;
    }
    tz_record_clear();
    tz_record_reset();
    tz_record=1;
    return 1;
}
/* MoveWorker, the pathing thread idle, right before the pass is released. */
static int tz_before_release(void) {
    if(!tz_installed || !InterlockedCompareExchange(&tz_active,0,0)) {
        return 1;
    }
    InterlockedExchange64(&tz_noted,0);
    ++tz_passes;
    if(tz_record) {
        tz_record_sweep(0);   /* a fixed point of every step: zones now in their sector or destroyed leave the record */
    }
    if(tz_mode!=TZ_ORDER) {
        return 1;
    }
    if(tz_blocked) {
        tz_stage="unjoined";
        return 0;
    }
    CRITICAL_SECTION *lock=(CRITICAL_SECTION*)(X4P(TZ_LOCK));
    volatile LONG *flag=(volatile LONG*)(X4P(TZ_FLAG));
    volatile int64_t *zone=(volatile int64_t*)(X4P(TZ_ZONE));
    EnterCriticalSection(lock);
    LONG pending=*flag;
    /* RunPass's clear (0xeae860), here so that RunPass finds the slot parked. With tz_live: once the zone is in its
     * sector in the simulation (natively: once this client's published view shows it, a client-dependent step). */
    if(pending && *zone && tz_is_active((const unsigned char*)*zone)) {
        if(tz_live && !tz_active_view((const unsigned char*)*zone)) {
            ++tz_live_early;
        }
        int64_t held=*zone;
        *zone=0;
        tz_release_ref(&held);
        InterlockedExchange(flag,0);
        pending=0;
        ++tz_cleared;
    }
    tz_open=!pending;
    if(tz_open) {
        ++tz_opens;
    }
    /* park: the flag set and the slot empty, so every request of the pass takes the create=0 lookup */
    tz_saved_flag=pending;
    tz_saved_zone=(uint64_t)*zone;
    *zone=0;
    InterlockedExchange(flag,1);
    tz_blocked=1;
    ++tz_blocks;
    LeaveCriticalSection(lock);
    return 1;
}
/* Puts a parked slot back (after the join, or at a stop); 0 when a job or other code changed it meanwhile. */
static int tz_unpark(void) {
    if(!tz_blocked) return 1;
    CRITICAL_SECTION *lock=(CRITICAL_SECTION*)(X4P(TZ_LOCK));volatile LONG *flag=(volatile LONG*)(X4P(TZ_FLAG));
    volatile int64_t *zone=(volatile int64_t*)(X4P(TZ_ZONE));
    EnterCriticalSection(lock);
    int intact=*flag==1 && !*zone;
    if(intact) {*zone=(int64_t)tz_saved_zone;InterlockedExchange(flag,tz_saved_flag);}
    tz_blocked=0;LeaveCriticalSection(lock);
    return intact;
}
static uint64_t tz_candidate_key(const tz_candidate_t *c,unsigned *klass) {
    uint64_t key=c->runtime?world_identity_key(c->runtime,klass):0;
    if(!key) {*klass=WORLD_KEY_NONE;++tz_unmapped;key=c->runtime;} /* sectors come from the save: the runtime ID is the same */
    return key;
}
static int tz_before(uint64_t ka,const tz_candidate_t *a,uint64_t kb,const tz_candidate_t *b) {
    if(ka!=kb) return ka<kb;
    for(unsigned i=0;i<3;i++) if(a->position[i]!=b->position[i]) return a->position[i]<b->position[i];
    return a->site<b->site;
}
typedef struct {unsigned char *tls;uint64_t time,word,seed,exit;} tz_context_t;
#ifndef TZ_OWN_PLATFORM
/* The job context for the call: TLS game time 0, the keyed word; leave restores both. */
static void tz_context_enter(tz_context_t *s,unsigned char *tls,uint64_t seed) {
    const uint64_t zero=0;s->tls=tls;s->seed=s->exit=seed;s->time=s->word=0;
    if(tls) {memcpy(&s->time,tls+0x300,8);memcpy(&s->word,tls+0x318,8);memcpy(tls+0x300,&zero,8);memcpy(tls+0x318,&seed,8);}
}
static void tz_context_leave(tz_context_t *s) {
    if(s->tls) {memcpy(&s->exit,s->tls+0x318,8);memcpy(s->tls+0x300,&s->time,8);memcpy(s->tls+0x318,&s->word,8);}
}
#else
static void tz_context_enter(tz_context_t *s,unsigned char *tls,uint64_t seed);
static void tz_context_leave(tz_context_t *s);
#endif
/* The winning job's create=1 request, on the MoveWorker under the slot lock (0xe9108a..0xe911d7);
 * tls is the MoveWorker's TLS block (game time +0x300, word +0x318). */
static void tz_grant(unsigned char *tls,const tz_candidate_t *c,uint64_t key,unsigned klass,tz_row_t *r) {
    tz_context_t context;
    int64_t made=0;
    uint64_t position_bits=((uint64_t)c->position[0]<<32)|c->position[1];
    tz_context_enter(&context,tls,lockstep_seed(TZ_DOMAIN,stats.issued,key,position_bits,c->position[2],klass));
    __try {
        tz_original()(c->sector,&made,c->position,1);
    }
    __finally {
        tz_context_leave(&context);
    }
    r->draws=actor_all_steps(context.seed,context.exit);
    if(r->draws) {
        ++tz_drew;
    }
    ++tz_granted;
    if(!made) {
        return;
    }
    read_local((unsigned char*)made+8,&r->zone,8);
    r->active=(uint8_t)tz_is_active((unsigned char*)made);   /* with tz_live: in its sector already (a zone found) */
    if(!r->active) {
        /* a new zone: pending in the slot (with a reference of its own) until it is active */
        volatile int64_t *zone=(volatile int64_t*)(X4P(TZ_ZONE));
        int64_t old=*zone;
        tz_addref((unsigned char*)made);
        *zone=made;
        InterlockedExchange((volatile LONG*)(X4P(TZ_FLAG)),1);
        ++tz_stored;
        if(old) {
            tz_release_ref(&old);
        }
    }
    else {
        ++tz_found;
    }
    tz_release_ref(&made);
}
/* tz_live: a noted request asked again against its sector's live zones, in the jobs' context: TLS game time 0 (the
 * time the stock job lookups stamp a found zone's use with, 0x8439d0, and the time of the live containment test's
 * transform; zones stand still). tls is the MoveWorker's TLS block (NULL: no TLS change). FindZoneAt adds no
 * reference: nothing to release. 1: the position is inside a live zone of this sector of a kind the stock lookup
 * takes, so a client whose view already showed that zone found it and made no request. */
static int tz_live_covered_by(unsigned char *tls,const tz_candidate_t *c) {
    tz_zone_at_fn zone_at=tz_zone_at();
    float position[4] __attribute__((aligned(16)));   /* an aligned copy, as the native callers pass a vector */
    int64_t found=0;
    uint64_t saved_time=0;
    const uint64_t zero_time=0;
    if(!zone_at || !c->sector) {
        return 0;
    }
    memcpy(position,c->position,sizeof(position));
    if(tls) {
        memcpy(&saved_time,tls+0x300,8);
        memcpy(tls+0x300,&zero_time,8);
    }
    __try {
        zone_at(c->sector,&found,position);
    }
    __finally {
        if(tls) {
            memcpy(tls+0x300,&saved_time,8);
        }
    }
    ++tz_live_checks;
    if(!found || tz_live_sector((const unsigned char*)found)!=c->sector) {
        return 0;
    }
    if(!tz_zone_kind_ok((unsigned char*)found)) {
        ++tz_live_kinds;
        return 0;
    }
    ++tz_live_covered;
    return 1;
}
/* The request a pass grants: the smallest noted one by (sector key, position bits, site), and the digest of the set it
 * was chosen from. With tz_live (and no overflow) the requests inside a live zone are left out first. */
typedef struct {
    unsigned index;   /* into tz_candidates; UINT_MAX: none left */
    unsigned klass;
    uint64_t key;
    uint64_t set;
    unsigned kept;
} tz_choice_t;
static void tz_choose(unsigned char *tls,LONG64 noted,tz_choice_t *choice) {
    const int filter=tz_live && noted<=(LONG64)TZ_CANDIDATES;
    unsigned count=TZ_CANDIDATES;
    if(noted<(LONG64)TZ_CANDIDATES) {
        count=(unsigned)noted;
    }
    memset(choice,0,sizeof(*choice));
    choice->index=UINT_MAX;
    choice->klass=WORLD_KEY_NONE;
    for(unsigned i=0;i<count;i++) {
        const tz_candidate_t *candidate=&tz_candidates[i];
        unsigned klass=WORLD_KEY_NONE;
        uint64_t key=tz_candidate_key(candidate,&klass);
        /* tz_live: a request inside a live zone is one only this client's older view made: left out on every client */
        if(filter && tz_live_covered_by(tls,candidate)) {
            continue;
        }
        ++choice->kept;
        uint64_t position_bits=((uint64_t)candidate->position[0]<<32)|candidate->position[1];
        choice->set+=lockstep_mix(lockstep_seed(TZ_DOMAIN,key,position_bits,candidate->position[2],candidate->site,0));
        if(choice->index==UINT_MAX || tz_before(key,candidate,choice->key,&tz_candidates[choice->index])) {
            choice->index=i;
            choice->key=key;
            choice->klass=klass;
        }
    }
}
/* tz_live, every request of the pass inside a live zone: nothing to grant. Only a client whose view lagged notes such
 * requests, so this row is that client's own (n: its requests); grant and wait rows are alike on every client. */
static void tz_append_covered(LONG64 noted) {
    tz_row_t row;
    memset(&row,0,sizeof(row));
    row.tick=stats.issued;
    row.kind=TZ_ROW_COVERED;
    row.thread=PATH_THREAD_MOVEWORKER;
    row.klass=WORLD_KEY_NONE;
    row.n=(uint32_t)(noted>UINT32_MAX?UINT32_MAX:noted);
    tz_append(&row);
}
/* MoveWorker after the join and the drained late splices: the slot back, then at most one grant. */
static int tz_after_join_with(unsigned char *tls) {
    if(!tz_blocked) {
        return 1;
    }
    if(!tz_unpark()) {
        tz_stage="slot_changed";
        return 0;
    }
    LONG64 noted=InterlockedCompareExchange64(&tz_noted,0,0);
    if(noted<=0) {
        return 1;
    }
    const int overflow=noted>(LONG64)TZ_CANDIDATES;
    tz_choice_t choice;
    tz_choose(tls,noted,&choice);
    tz_requests+=(uint64_t)noted;
    if((uint64_t)noted>tz_max) {
        tz_max=(uint64_t)noted;
    }
    if(choice.index==UINT_MAX) {
        tz_append_covered(noted);
        return 1;
    }
    const tz_candidate_t *candidate=&tz_candidates[choice.index];
    /* the row's count: the requests the grant chose from (with tz_live the same on every client), else all noted */
    LONG64 counted=noted;
    if(tz_live && !overflow) {
        counted=(LONG64)choice.kept;
    }
    tz_row_t row;
    memset(&row,0,sizeof(row));
    row.tick=stats.issued;
    row.sector=choice.key;
    row.klass=(uint8_t)choice.klass;
    row.site=candidate->site;
    row.thread=PATH_THREAD_MOVEWORKER;
    row.n=(uint32_t)(counted>UINT32_MAX?UINT32_MAX:counted);
    row.set=choice.set;
    memcpy(row.position,candidate->position,12);
    int waits=!tz_open || overflow;
    if(!waits) {
        /* the sector still the one noted (its runtime ID unchanged) */
        uint64_t runtime=0;
        waits=!candidate->sector || !read_local((unsigned char*)candidate->sector+8,&runtime,8) || runtime!=candidate->runtime;
    }
    if(waits) {
        if(overflow) {
            ++tz_overflow;
        }
        else if(tz_open) {
            ++tz_gone;
        }
        ++tz_waits;
        row.kind=TZ_ROW_WAIT;
        tz_append(&row);
        return 1;
    }
    CRITICAL_SECTION *lock=(CRITICAL_SECTION*)(X4P(TZ_LOCK));
    int done=0;
    EnterCriticalSection(lock);
    __try {
        int slot_free=!*(volatile LONG*)(X4P(TZ_FLAG)) && !*(volatile int64_t*)(X4P(TZ_ZONE));
        if(slot_free) {
            tz_grant(tls,candidate,choice.key,choice.klass,&row);
            row.kind=TZ_ROW_GRANT;
        }
        else {
            ++tz_waits;
            row.kind=TZ_ROW_WAIT;
        }
        done=1;
    }
    __finally {
        LeaveCriticalSection(lock);
        if(!done) {
            tz_stage="grant_exception";
            InterlockedIncrement64(&tz_failures);
        }
    }
    tz_append(&row);
    return 1;
}
#ifndef TZ_OWN_PLATFORM
static int tz_after_join(void) {
    void **slots=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    return tz_after_join_with(slots?(unsigned char*)slots[0]:NULL);
}
/* Main-thread tick check; any failure stops the gate with reason 144. */
static int tz_check(void) {
    if(InterlockedCompareExchange64(&tz_failures,0,0)) return 0;
    const char *why=!tz_owned()?"entry_changed":!tz_pins(0)?"block_changed":tz_live && !tz_live_pins()?"live_changed":NULL;
    if(why) {tz_stage=why;InterlockedIncrement64(&tz_failures);return 0;}
    return 1;
}
static void tz_restore(void) {
    InterlockedExchange(&tz_active,0);
    tz_pending_clear();
    tz_record_clear();   /* the record's zones give their references back */
    tz_record=0;
    tz_unpark(); /* a slot changed meanwhile stays as it is */
    if(!tz_installed) return;
    if(!tz_swap(tz_patched_word,tz_original_word)) return; /* a foreign value stays */
    tz_installed=0;tz_restored=1;
}
#endif
static const char *tz_kind_name(uint8_t kind) {
    return kind==TZ_ROW_GRANT?"grant":kind==TZ_ROW_WAIT?"wait":kind==TZ_ROW_CREATE?"create":kind==TZ_ROW_OTHER?"other":
        kind==TZ_ROW_COVERED?"covered":kind==TZ_ROW_UNSYNCED?"unsynced":kind==TZ_ROW_TIMEOUT?"timeout":"?";
}
static int tz_row(uint64_t index,char *out,size_t cap) {
    LONG64 count=InterlockedCompareExchange64(&tz_rows,0,0);int n;
    if((LONG64)index>=count) return 0;
    if(count>(LONG64)TZ_RING && index<(uint64_t)(count-(LONG64)TZ_RING))
        return (n=snprintf(out,cap,"index=%llu evicted=1",(unsigned long long)index))>0 && (size_t)n<cap?n:0;
    const tz_row_t *r=&tz_ring[index%TZ_RING];uint64_t sector=r->sector;unsigned klass=r->klass;
    if(klass==WORLD_KEY_NONE+1) { /* create/other rows: a runtime ID, keyed now */uint64_t key=sector?world_identity_key(sector,&klass):0;if(key) sector=key;else klass=WORLD_KEY_NONE;}
    n=snprintf(out,cap,"index=%llu tick=%llu kind=%s site=%x thread=%s sector=%c:%016llx pos=%08x,%08x,%08x zone=%016llx active=%u n=%u set=%016llx draws=%u",
        (unsigned long long)index,(unsigned long long)r->tick,tz_kind_name(r->kind),r->site,path_thread_name(r->thread),
        klass==WORLD_KEY_CREATED?'c':klass==WORLD_KEY_SAVED?'s':'-',(unsigned long long)sector,r->position[0],r->position[1],r->position[2],
        (unsigned long long)r->zone,r->active,r->n,(unsigned long long)r->set,r->draws);
    return n>0 && (size_t)n<cap?n:0;
}
static int tz_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity,"mode=%s installed=%d passes=%llu blocks=%llu open=%llu cleared=%llu granted=%llu stored=%llu found=%llu "
        "waits=%llu overflow=%llu gone=%llu requests=%llu max=%llu finds=%lld misses=%lld creates=%lld unblocked=%lld other_creates=%lld "
        "other_made=%lld other_in_pass=%lld outside=%lld drew=%llu unmapped=%llu rows=%lld restored=%d stage=%s failures=%lld other_same=%lld pending_evicted=%lld "
        "live=%d live_checks=%llu live_covered=%llu live_kinds=%llu live_early=%llu",
        tz_mode==TZ_ORDER?"order":tz_mode==TZ_OBSERVE?"observe":"off",tz_installed,(unsigned long long)tz_passes,(unsigned long long)tz_blocks,
        (unsigned long long)tz_opens,(unsigned long long)tz_cleared,(unsigned long long)tz_granted,(unsigned long long)tz_stored,
        (unsigned long long)tz_found,(unsigned long long)tz_waits,(unsigned long long)tz_overflow,(unsigned long long)tz_gone,
        (unsigned long long)tz_requests,(unsigned long long)tz_max,(long long)tz_finds,(long long)tz_misses,(long long)tz_creates,
        (long long)tz_unblocked,(long long)tz_other_creates,(long long)tz_other_made,(long long)tz_other_in_pass,(long long)tz_outside,(unsigned long long)tz_drew,(unsigned long long)tz_unmapped,
        (long long)tz_rows,tz_restored,tz_stage,(long long)tz_failures,(long long)tz_other_same,(long long)tz_pending_evicted,
        tz_live,(unsigned long long)tz_live_checks,(unsigned long long)tz_live_covered,(unsigned long long)tz_live_kinds,
        (unsigned long long)tz_live_early);
    if(n<=0 || (size_t)n>=capacity) return 0;
    /* native_gate_tempzone_record; unsynced_at= the first request outside the synced region pass: tick and stack;
     * rec_waits= the region thread's requests that waited for the MoveWorker's park, rec_wait_max_us= the longest wait */
    LONG64 waits=0,wait_max_us=0;
    tz_record_platform_waits(&waits,&wait_max_us);
    char stack[TZ_UNSYNCED_FRAMES*9+1]="-";
    for(unsigned i=0,at=0;i<tz_unsynced_depth && i<TZ_UNSYNCED_FRAMES;i++) {
        const int w=snprintf(stack+at,sizeof(stack)-at,"%s%x",i?",":"",tz_unsynced_stack[i]);
        if(w<=0 || (size_t)w>=sizeof(stack)-at) break;
        at+=(unsigned)w;
    }
    const int more=snprintf(out+n,capacity-(size_t)n," record=%d rec_live=%lld rec_kinds=%lld rec_held=%u rec_max=%u rec_dropped=%lld "
        "rec_sweeps=%lld rec_unsynced=%lld unsynced_at=%llu:%s rec_timeout=%lld timeout_at=%llu rec_waits=%lld rec_wait_max_us=%lld",
        tz_record,(long long)tz_rec_live,(long long)tz_rec_kinds,tz_rec_held,tz_rec_max,(long long)tz_rec_dropped,
        (long long)tz_rec_sweeps,(long long)tz_rec_unsynced,(unsigned long long)tz_unsynced_tick,stack,(long long)tz_rec_timeout,
        (unsigned long long)tz_timeout_tick,(long long)waits,(long long)wait_max_us);
    if(more<=0 || (size_t)(n+more)>=capacity) return 0;
    n+=more;
    return n;
}
