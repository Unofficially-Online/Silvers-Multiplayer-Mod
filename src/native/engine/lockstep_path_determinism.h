/* Census experiment, DEFAULT OFF. In c003 every timing-only divergence was the
 * NavigationController refresh stamp (+0xc0 game time, +0xc8 pathing bank).
 * RefreshFromPathingState 0xea2a20 is its only writer: on the first Move
 * (0xea77f0) or transform query (GetTransformImpl 0xea5a90) after a bank flip,
 * it stores the CALLING thread's TLS game time (TLS+0x300) and the read bank
 * (0x38f4ee4), then posts transition (0xea35e0) and waypoint events. Low
 * attention ships are never Moved, so they are stamped only when MoveWorker
 * code happens to query them; c003 shows whole zones stamped at unrelated
 * frames on the two clients.
 * Bit 1: after the serial pathing join, stamp every batched agent's controller
 * once per frame, in runtime-ID order, at the frame's own game time. Later
 * queries then find the stamp current and change nothing. The MoveWorker TLS
 * time words are bracketed around the engine's own SyncThreadGameTime and are
 * restored before the native frame continues.
 * Bit 2: lift the 1 ms QPC budget (manager+0x218, ctor 0xeabb8d) so UpdateBatch
 * 0xeaecc0 never switches agents to cheap mode or rotates a batch cursor on
 * wall-clock time. Both are restored on stop; failures stop the gate.
 * Order key (class, key): class 0 saved ID, class 2 the flagged runtime key
 * 1<<63|runtime of an object without a portable identity (process local), the
 * class taken from the key's top bit so (class, key) is exactly the former key
 * order. With native_gate_portable_created a created object is class 1 with
 * its created ID: saved agents keep their order, created ones follow them in
 * created-ID order, unportable ones come last; the order and stamp hashes
 * cover classes 0 and 1 (lockstep_world_identity.h).
 * A player's controller (U::PlayerController 0x2c39488, a NavigationController: slot 1's, and slot k's under its private
 * vtable copy, lockstep_pilot_slots.h) is stamped by the same walk, in the same order. Until 25 Nov only exact
 * NavigationControllers were, and a PlayerController's stamp stayed lazy: its transform readers (vfunc6 0xd8a680,
 * vfunc34 0xd98e50) refresh it through GetTransformImpl whenever their inlined Agent test passes, on whatever asks.
 * Release check rel16, satellite, the refresh watch on player 1's ship (af230): on client 2 its HUD (GetTargetElementInfo,
 * the message visibility test) read that ship in player 2's presentation scope, whose bank held player 2's autopilot flag,
 * and refreshed player 1's PlayerController every tick until player 2's autopilot ended (231.04 at tick 6452); on client 1
 * only player 1's own upkeep did, twice (229.44 at 6404). At the stand-up (6464) X4 builds the ship's NavigationController
 * from it (Controllable release 0x450380 -> the transfer constructor 0xea4c00, which copies +0xc0..+0xd8), so each client's
 * new controller took its own stale stamp and cursor. A stamp older than the step is refreshed by its first reader: on
 * client 2 the step's component update (Zone 0x843cd6) took it before the bank swap, as the walk would; on client 1 the
 * cursor already held that bank, and the physics of client 1's own view (XPhys contact and shape callbacks under 0x9fe45e,
 * the ship beside player 1) took it after the swap, then every step: the walk found it current (relation 0) and left it.
 * The census' timing root parted at the first capture after (6,600) for good. The controller's +0x58 word that differed is
 * a bool and seven bytes of padding (0xea4d0a stores the byte only): not state. Walked, a player's stamp is the step's own
 * on every client, every later reader in that step finds it current, and the stand-up hands the same stamp on everywhere.
 * The hotfix's players (4 Dec, terran_full --trips, Steam hotfix 634655, 3 clients): player 1's autopilot to the satellite
 * ended at 6236 on client 1 and 6235 on clients 2 and 3 (DESYNC 6235), again with ae1bdaf4e (contrib/ferrite-apend, a
 * separate player list). path_det_admits took the PlayerController's vtable as nav_vtable plus the 9.00 distance; the
 * hotfix moves the two by -504 and -4568, so on the hotfix no player's controller was ever admitted. [F: every hotfix run's
 * PATH_DETERMINISM: skipped grows by one per seated player per tick (apend3: 1 a tick to 35, 3 after, 18435 at 6200, equal
 * to ae1bdaf4e's players-invalid count; apxtalk's pair: 9.00 skipped=0, hotfix 21604 at 10820 with 2 clients); every 9.00
 * run skipped=0 stale=0.] So the players were in their batches all along, skipped. Their lazy order [F: apend3
 * NAV_REFRESH rows of player 1's controller 3db61, 6200..6240, one refresh a step on each client at the walk's own time]:
 * on client 1 its own view's zone update (0x843cd6, after ProcessDueEvents) reads the same bank as the walk, so it is
 * before the swap, like the walk; on clients 2 and 3 the first reader is the player's update after the swap (0x9fe2d7 ->
 * 0x6dcb18 -> 0x74625c), which reads the other bank: the next pass's. Clients 2 and 3 took each pass's waypoint one step
 * earlier than client 1 (ApproachingWaypointEvent, 0xea2b5f, with the reader's time; move.autopilot's stop one step
 * earlier). Walked, every client takes the pre-swap bank in the walk at the step's time (client 1's order); a reader
 * after the swap at that time finds the stamp current, one before the walk at another thread's time is restamped
 * (native_gate_nav_walk_stamp). Counted: players (the last walk's admitted PlayerControllers, and the sum).
 */
#include <stdlib.h>
/* The Linux gate (linux/gate_path.h) defines these for its executable and its own
 * frame and pins; the walk, the order, the stamping and the budget are shared. */
#ifndef PATH_DET_MANAGER
#define PATH_DET_MANAGER 0x6cf21c8u
#define PATH_DET_REFRESH 0xea2a20u
#define PATH_DET_SYNC 0x14b8e20u
#define PATH_DET_NAV_VTABLE 0x2c51158u
#define PATH_DET_PLAYER_VTABLE 0x2c39488u /* U::PlayerController: slot copies read as it (pslot_canonical_vtable) */
/* The refresh's own reads (RefreshFromPathingState 0xea2a20), prefetched ahead of the stamping walk: the pathing state
 * buffers (+0x30, 0x1a0 bytes a bank; the waypoint fields at +0x150) and the transition entries (+0x50, 16 bytes a bank). */
#define PATH_DET_NAV_STATE 0x30
#define PATH_DET_NAV_TRANSITIONS 0x50
#define PATH_DET_STATE_STRIDE 0x1a0
#define PATH_DET_STATE_EVENT 0x150
#define PATH_DET_READ_BANK 0x38f4ee4u
#define PATH_DET_BUDGET 0x218u
#define PATH_DET_BATCH_BEGIN 0x180
#define PATH_DET_BATCH_END 0x188
#define PATH_DET_AGENT_OWNER 0xef0
#define PATH_DET_AGENT_SLOTS 0xad0
#define PATH_DET_NAV_OWNER 0x28
#define PATH_DET_NAV_SLOTS 0x30
#define PATH_DET_NAV_AGENT 0x40
#define PATH_DET_TLS_TIME 0x300
#define PATH_DET_TLS_PREVIOUS 0x328
#endif
#define PATH_DET_BUDGET_NATIVE 0x3f50624dd2f1a9fcULL /* 0.001 s */
#define PATH_DET_BUDGET_LIFTED 0x41cdcd6500000000ULL /* 1e9 s */
#define PATH_DET_CAPACITY 131072u
enum {PATH_DET_REFRESH_BIT=1,PATH_DET_BUDGET_BIT=2};
/* What the walk stamps: an exact NavigationController, and a player's controller (U::PlayerController, whose first 0xe0 bytes
 * are its NavigationController half; a slot's private copy of its vtable reads as the PlayerController's). The player's
 * vtable is taken against the same image as nav_vtable (tests pass their own), each RVA through the build map on its own:
 * a later build moves each data object by its own delta (Steam hotfix 634655: the NavigationController's vtable -504, the
 * PlayerController's -4568), so the player's is not nav_vtable plus the 9.00 distance. Until 4 Dec it was: on the hotfix
 * that address was 4064 bytes past the real vtable, no player's controller was ever admitted, and each stayed lazy (the
 * file's top, "The hotfix's players"). */
#ifndef PATH_DET_OWN_PLATFORM
#define PATH_DET_CANONICAL_VTABLE(v) pslot_canonical_vtable(v)
#else
#define PATH_DET_CANONICAL_VTABLE(v) (v)
#endif
static int path_det_admits(const unsigned char *vtable,const unsigned char *nav_vtable) {
    if(vtable==nav_vtable) return 1;
#ifdef PATH_DET_PLAYER_VTABLE
    const uintptr_t player=(uintptr_t)nav_vtable-(uintptr_t)x4_rva(PATH_DET_NAV_VTABLE)+(uintptr_t)x4_rva(PATH_DET_PLAYER_VTABLE);
    return vtable && PATH_DET_CANONICAL_VTABLE((uintptr_t)vtable)==player;
#else
    return 0;
#endif
}
typedef void (*path_det_refresh_fn)(void *);
typedef void (*path_det_sync_fn)(void);
typedef struct {uint64_t id;unsigned char *controller;uint32_t klass;} path_det_item;
enum {PATH_DET_SAVED=0,PATH_DET_CREATED=1,PATH_DET_LOCAL=2}; /* item classes */
static path_det_item path_det_items[PATH_DET_CAPACITY];
static volatile LONG path_det_armed;
static unsigned path_det_mask,path_det_last_count,path_det_last_bank=2;
static unsigned char *path_det_budget_manager;
static int path_det_budget_applied,path_det_budget_restored;
static uint64_t path_det_frames,path_det_stamped,path_det_current,path_det_stale,path_det_skipped,path_det_budget_frames;
static uint64_t path_det_order_hash,path_det_stamp_hash,path_det_last_time,path_det_unmapped,path_det_created;
/* Players' controllers admitted (a PlayerController or a slot's copy): in the last walk (its traversal), in the last
 * stamping frame, and summed over the stamping frames (status players=last/sum, Windows). */
static unsigned path_det_walk_players,path_det_players_last;
static uint64_t path_det_players_total;
/* native_gate_nav_walk_stamp (path_det_restamp, a session default): a controller the walk finds already current (a
 * reader refreshed it between the bank flip and the walk, at its own thread's time) gets the walk's stamp, the frame's
 * own game time, as if the walk had refreshed it. The user's 60 Hz game of 4 Dec (two players far apart) parted at the
 * census of 12600 on one ship's timing root only: the stamp, 215.3497 on client 1, 215.3663 on client 2, one step
 * apart, everything else equal. PATH_DETERMINISM there: equal at 12440; at 12500 client 1 had found 4 controllers more
 * already current than client 2 (stamped 122399152 vs 122399156, current 1386102 vs 1386098) and the stamps hash
 * parted; 13 by 12560. A journal replay of that game (client 1, the real game's inputs) refreshed the ship every
 * tick and gave client 2's value at 12600: something on client 1 alone refreshed batched controllers before the walk
 * at another time. The NAV_STORES counts of three runs name no other thread: the reader is client 1's own MoveWorker
 * (the gate's UI thread) in a phase NAV_LOCAL_HOLD does not cover. Whoever the reader is, the stamp it left is
 * replaced here; the cursor it set is the walk's (current means cursor = the read bank), the pose it copied is the
 * same bank's. Counted: restamped (status). Unbatched controllers are not walked: their lazy refresh stays the
 * reader's. */
static volatile LONG path_det_restamp;
static uint64_t path_det_restamped;
/* native_gate_nav_early_read = {every=N, count=K} (a TEST switch, diagnostic): on client 1 only (stats.slot <= 1), every N
 * ticks, the walk's first K controllers are refreshed before the walk at a time of client 1's own (the thread's time
 * one ulp past the last step's), after the bank flip: a deliberate client-local early reader, like the user's game's.
 * Counted: early_calls, early_refreshed (the cursor moved: the read happened after the flip). */
static unsigned path_det_early_every,path_det_early_count;
static uint64_t path_det_early_calls,path_det_early_refreshed;
static unsigned (*path_det_early_slot_test)(void);
static void path_det_early(path_det_refresh_fn refresh,unsigned char *tls,unsigned count,double before) {
    const unsigned slot=path_det_early_slot_test?path_det_early_slot_test():stats.slot;
    if(!path_det_early_every || slot>1 || !stats.issued || stats.issued%path_det_early_every) return;
    const double at=nextafter(before,INFINITY);
    for(unsigned i=0;i<count && i<path_det_early_count;i++) {
        unsigned char *c=path_det_items[i].controller;const uint32_t cursor=*(volatile uint32_t*)(c+0xc8);
        memcpy(tls+PATH_DET_TLS_TIME,&at,8);refresh(c);memcpy(tls+PATH_DET_TLS_TIME,&before,8);
        ++path_det_early_calls;if(*(volatile uint32_t*)(c+0xc8)!=cursor) ++path_det_early_refreshed;
    }
}
/* The batches as walked: list order, batch sizes and cursor positions by saved ID. It must
 * agree between clients for native_gate_path_budget, whose decision follows exactly these. */
static uint64_t path_det_walk_hash;
/* lockstep_path_stamp.h walks the batches while the pass runs: the cursor the pass leaves in a batch (NULL: the batch's own
 * stays). Not set (NULL) for the walk after the join. */
static unsigned char *(*path_det_cursor_after)(const unsigned char *batch);
static volatile LONG64 path_det_failures;
static const char *path_det_stage="idle";
static uint64_t path_det_fnv(uint64_t hash,const void *data,size_t size) {
    const unsigned char *p=data;
    for(size_t i=0;i<size;i++) {hash^=p[i];hash*=0x100000001b3ULL;}
    return hash;
}
/* The order and stamp hashes of the walk, one word at a time (FNV-1a's step over 64-bit words): the same fields as the
 * byte-wise path_det_fnv, a twentieth of the multiplies (0.08 ms a step of the walk on the battle profile, 5 Dec). The
 * values differ from the byte-wise ones, so the Windows status says hash_v=2; the Linux gate (PATH_DET_OWN_PLATFORM) keeps
 * the byte-wise hash (no hash_v), and a comparison of the two rows sees the field differ. */
#ifndef PATH_DET_OWN_PLATFORM
#define PATH_DET_HASH_V 2
static uint64_t path_det_mix(uint64_t hash,uint64_t word) {hash^=word;hash*=0x100000001b3ULL;return hash^(hash>>29);}
#endif
static __attribute__((unused)) int path_det_item_order(const void *a,const void *b) {   /* the reference order (tests) */
    const path_det_item *p=a,*q=b;
    if(p->klass!=q->klass) return p->klass<q->klass?-1:1;
    return p->id<q->id?-1:p->id>q->id;
}
/* The stamping order sorted: by class, then key, ascending (path_det_item_order's order). The keys of one class are
 * unique in a frame that stamps (a duplicate fails it), so the order is total and any correct sort gives the same array.
 * An LSD radix sort (stable; byte passes whose bytes are all equal skipped, then the class) instead of qsort: on the
 * laptop's rk9 battle a rebuild (41% of the frames) sorted 10,200 items in 0.85 ms. */
static path_det_item path_det_sort_tmp[PATH_DET_CAPACITY];
/* NAV_STORES and the store owner (lockstep_nav_refresh_watch.h): the walk's thread (the MoveWorker; 0 before the first
 * walk), whether it is inside the walk now, and (path_det_set_on, the diagnostic's batched split) the walk's controllers as
 * a sorted pointer set, published by a flip between two buffers at each rebuild (a reader racing two rebuilds may
 * misclassify one diagnostic count, nothing else reads it). */
static volatile DWORD path_det_walk_thread;
static volatile LONG path_det_walking,path_det_set_on,path_det_set_index;
static uintptr_t path_det_set[2][PATH_DET_CAPACITY];static volatile LONG path_det_set_count[2];
static int path_det_ptr_order(const void *a,const void *b) {
    const uintptr_t x=*(const uintptr_t*)a,y=*(const uintptr_t*)b;return x<y?-1:x>y;
}
static void path_det_set_publish(const path_det_item *items,unsigned n) {
    const LONG next=1-InterlockedCompareExchange(&path_det_set_index,0,0);uintptr_t *set=path_det_set[next];
    for(unsigned i=0;i<n;i++) set[i]=(uintptr_t)items[i].controller;
    qsort(set,n,sizeof(*set),path_det_ptr_order);
    InterlockedExchange(&path_det_set_count[next],(LONG)n);InterlockedExchange(&path_det_set_index,next);
}
/* 1: the controller was in the last published walk; 0 not; -1 no set. */
static int path_det_set_has(uintptr_t controller) {
    if(!path_det_set_on) return -1;
    const LONG at=InterlockedCompareExchange(&path_det_set_index,0,0);const uintptr_t *set=path_det_set[at];
    LONG lo=0,hi=path_det_set_count[at]-1;
    while(lo<=hi) {const LONG mid=lo+(hi-lo)/2;if(set[mid]==controller) return 1;if(set[mid]<controller) lo=mid+1;else hi=mid-1;}
    return 0;
}
static void path_det_sort_items(path_det_item *items,unsigned n) {
    static uint32_t counts[9][256];
    memset(counts,0,sizeof(counts));
    for(unsigned i=0;i<n;i++) {
        uint64_t id=items[i].id;
        for(unsigned d=0;d<8;d++) ++counts[d][(id>>(8*d))&0xffu];
        ++counts[8][items[i].klass&0xffu];
    }
    path_det_item *from=items,*to=path_det_sort_tmp;
    for(unsigned d=0;d<9;d++) {
        unsigned used=0;for(unsigned v=0;v<256;v++) if(counts[d][v]) ++used;
        if(used<=1) continue;   /* every item has the same byte here: the pass would keep the order */
        uint32_t at[256];for(unsigned v=0,sum=0;v<256;v++) {at[v]=sum;sum+=counts[d][v];}
        for(unsigned i=0;i<n;i++) {
            unsigned v=d<8?(unsigned)((from[i].id>>(8*d))&0xffu):(from[i].klass&0xffu);
            to[at[v]++]=from[i];
        }
        path_det_item *swap=from;from=to;to=swap;
    }
    if(from!=items) memcpy(items,from,sizeof(*items)*n);
}
/* Per-member memory of the previous walk, in traversal order. It serves as
 * the saved-ID cache and as proof that the sorted item list is unchanged.
 * A cached saved ID is reused only for the same Agent, Object and runtime ID
 * and the same identity table generation: recorded mappings never change and
 * a miss can only become a hit when the table grows, which bumps the
 * generation. Entries are rewritten on every walk; nothing is trusted blindly.
 * saved/klass hold the portable key and its WORLD_KEY_* class; the generation
 * also changes with the created table (world_identity_generation). */
typedef struct {unsigned char *node,*agent,*object,*controller;uint64_t runtime,saved;uint16_t admitted,klass;uint32_t gen;
    uint8_t sealed_miss;} path_det_member;   /* sealed_miss: the saved table had no key for runtime, asked after its seal */
static path_det_member path_det_seq[PATH_DET_CAPACITY];
static unsigned path_det_seq_count,path_det_cache_count,path_det_gen=1;
static int path_det_seq_valid,path_det_items_valid;
static unsigned char *path_det_seq_manager;
static const void *path_det_id_table;static LONG64 path_det_id_count=-1;static uint64_t path_det_id_created;
static uint64_t path_det_reuses,path_det_rebuilds,path_det_lookups,path_det_id_hits;
/* native_gate_path_det_fast (a session default, 1; 2 = check): the walk's cheaper equal-result steps (5 Dec).
 *  - A member the saved table did not know after its seal is asked only for its created key in a new generation (the
 *    saved table never changes after the seal: lockstep_world_identity.h); the full lookup (saved table, then created)
 *    stays for every other member. The travel snapshot's walk (lockstep_travel_snapshot.h) shares path_det_saved and
 *    its members keep their sealed miss the same way. Counted: created_only (asked the created table alone, both walks).
 *  - The walk's refreshes call X4's original through NAV_LOCAL_HOLD's trampoline when its hook would run it unchanged
 *    (nrw_walk_refresh: installed, no watch window, the walk's thread in none of the hold's phases at the walk's start
 *    and end). Counted: direct (frames that did), scope_changed (a phase opened during a direct walk).
 * Check mode (2): every created-only answer is compared with the full lookup (check_keys, key_mismatches; a mismatch
 * takes the full answer) and the refreshes go through the hook (the hold's phase is still tested at the walk's start
 * and end: direct_would). */
static volatile LONG path_det_fast;
static uint64_t path_det_created_only,path_det_check_keys,path_det_key_mismatches,path_det_direct,path_det_direct_would,path_det_scope_changed;
static uint64_t path_det_collect_us,path_det_sort_us,path_det_refresh_us,path_det_total_us,path_det_max_total_us;
static uint64_t path_det_elapsed_us(LARGE_INTEGER from,LARGE_INTEGER to) {
    LARGE_INTEGER f;QueryPerformanceFrequency(&f);
    return f.QuadPart && to.QuadPart>=from.QuadPart?(uint64_t)((to.QuadPart-from.QuadPart)*1000000/f.QuadPart):0;
}
static void path_det_id_epoch(const void **table,LONG64 *count,uint64_t *created,unsigned *gen) {
    LONG64 now=InterlockedCompareExchange64(&world_identity_count,0,0);uint64_t made=world_identity_generation();
    if(*table!=(const void*)world_identities || *count!=now || *created!=made) {
        *table=world_identities;*count=now;*created=made;if(!++*gen) *gen=1;
    }
}
/* A saved key outlives a generation change: the saved table is immutable once sealed (lockstep_world_identity.h),
 * so a runtime ID that had a saved ID keeps it. Created keys and misses (a miss may turn created) are reused only
 * within their generation. */
static uint64_t path_det_saved(const path_det_member *e,unsigned gen,const unsigned char *agent,const unsigned char *object,uint64_t runtime,
                               unsigned *klass,uint64_t *lookups,uint64_t *hits,uint8_t *sealed_miss) {
    const int same=e->agent==agent && e->object==object && e->runtime==runtime;
    if(same && (e->gen==gen || (e->klass==WORLD_KEY_SAVED && e->saved && world_identity_sealed))) {
        ++*hits;*klass=e->klass;*sealed_miss=e->sealed_miss;return e->saved;
    }
    ++*lookups;
    /* The saved table said no for this runtime after its seal: it still says no (path_det_fast). */
    if(same && e->sealed_miss && path_det_fast && world_identity_sealed) {
        uint64_t id=0;unsigned k=WORLD_KEY_NONE;
        if(runtime && world_key_portable() && (id=created_lookup(runtime))) k=WORLD_KEY_CREATED;else id=0;
        ++path_det_created_only;
        if(path_det_fast==2) {
            unsigned full_klass;const uint64_t full=world_identity_key(runtime,&full_klass);++path_det_check_keys;
            if(full!=id || full_klass!=k) {++path_det_key_mismatches;id=full;k=full_klass;}
        }
        *klass=k;*sealed_miss=k!=WORLD_KEY_SAVED;return id;
    }
    const int sealed=world_identity_sealed!=0;
    const uint64_t id=world_identity_key(runtime,klass);
    *sealed_miss=(uint8_t)(sealed && *klass!=WORLD_KEY_SAVED);
    return id;
}
/* Pinned layout (RunPass 0xeae3c0, UpdateBatch, AssignAgentToBatch 0xeaf2b0):
 * vectors +0x180 and +0x198 of 0x20-byte batches, member count at +8 and a
 * circular sentinel list at +0x10 (node+8 next, node+0x10 agent). Only exact
 * NavigationController owners and players' controllers (path_det_admits) with
 * the world_nav link shape are admitted.
 * The admission reads are the same every frame; *same reports that every
 * member, link and runtime ID matches the previous walk exactly. */
static int path_det_walk(unsigned char *manager,const unsigned char *nav_vtable,uint64_t *skipped,uint64_t *unmapped,uint64_t *created,int *same) {
    unsigned k=0,players=0;uint64_t skip=0,missing=0,made=0;int ok=1,unchanged=path_det_seq_valid && manager==path_det_seq_manager;
    unsigned previous=path_det_seq_valid?path_det_seq_count:0;uint64_t walk=0x57414c4b4f524445ULL;
    path_det_id_epoch(&path_det_id_table,&path_det_id_count,&path_det_id_created,&path_det_gen);
    __try {
        for(unsigned v=0;v<2 && ok;v++) {
            unsigned char *begin=*(unsigned char**)(manager+PATH_DET_BATCH_BEGIN+v*0x18),*end=*(unsigned char**)(manager+PATH_DET_BATCH_END+v*0x18);
            if(end<begin || (uintptr_t)(end-begin)%0x20) {ok=0;break;}
            for(unsigned char *batch=begin;batch<end && ok;batch+=0x20) {
                uint64_t members=*(uint64_t*)(batch+8);unsigned char *sentinel=*(unsigned char**)(batch+0x10),*node;
                const unsigned char *cursor=*(unsigned char**)(batch+0x18),*after=path_det_cursor_after?path_det_cursor_after(batch):NULL;
                if(after) cursor=after;
                if(!sentinel || members>PATH_DET_CAPACITY) {ok=0;break;}
                node=*(unsigned char**)(sentinel+8);
                walk=(walk+members)*0x9e3779b97f4a7c15ULL;walk^=walk>>29;
                for(uint64_t i=0;i<members;i++,node=*(unsigned char**)(node+8)) {
                    if(node==sentinel || k>=PATH_DET_CAPACITY) {ok=0;break;}
                    if(k+8<previous) { /* the previous walk's addresses are a good guess */
                        const path_det_member *ahead=&path_det_seq[k+8];
                        __builtin_prefetch(ahead->node);if(ahead->agent) __builtin_prefetch(ahead->agent+PATH_DET_AGENT_OWNER);
                        if(ahead->object) {__builtin_prefetch(ahead->object);__builtin_prefetch(ahead->object+0x200);}
                        if(ahead->controller) {__builtin_prefetch(ahead->controller);__builtin_prefetch(ahead->controller+PATH_DET_NAV_AGENT);}
                    }
                    unsigned char *agent=*(unsigned char**)(node+0x10),*object=NULL,*controller=NULL;uint64_t id=0;uint32_t admitted=0;
                    if(agent && (object=*(unsigned char**)(agent+PATH_DET_AGENT_OWNER)) && (controller=*(unsigned char**)(object+0x200)) &&
                       path_det_admits(*(const unsigned char**)controller,nav_vtable) && *(unsigned char**)(controller+PATH_DET_NAV_OWNER)==object &&
                       *(unsigned char**)(controller+PATH_DET_NAV_AGENT)==agent && *(unsigned char**)(controller+PATH_DET_NAV_SLOTS)==agent+PATH_DET_AGENT_SLOTS &&
                       (id=*(uint64_t*)(object+8))) {admitted=1;if(*(const unsigned char**)controller!=nav_vtable) ++players;}
                    path_det_member *e=&path_det_seq[k];
                    uint64_t saved=0;unsigned klass=WORLD_KEY_NONE;uint8_t sealed_miss=0;
                    if(admitted) {
                        saved=path_det_saved(e,path_det_gen,agent,object,id,&klass,&path_det_lookups,&path_det_id_hits,&sealed_miss);
                        if(!saved) ++missing;else if(klass==WORLD_KEY_CREATED) ++made;
                    } else ++skip;
                    /* The same member with the same key as in the previous walk (a generation change alone keeps the
                     * sorted list: the items are built from exactly these fields). */
                    if(unchanged && (k>=previous || e->node!=node || e->agent!=agent || e->object!=object || e->controller!=controller ||
                       e->runtime!=id || e->admitted!=admitted || e->saved!=saved || e->klass!=klass)) unchanged=0;
                    e->node=node;e->agent=agent;e->object=object;e->controller=controller;e->runtime=id;e->saved=saved;
                    e->admitted=(uint16_t)admitted;e->klass=(uint16_t)klass;e->gen=path_det_gen;e->sealed_miss=sealed_miss;
                    walk=(walk^saved^(uint64_t)(node==cursor))*0x9e3779b97f4a7c15ULL;walk^=walk>>29;
                    ++k;
                }
                if(ok && node!=sentinel) ok=0; /* The member count must close the ring. */
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {ok=0;}
    if(k!=previous) unchanged=0;
    path_det_seq_count=ok?k:0;path_det_seq_valid=ok;path_det_seq_manager=manager;path_det_walk_hash=walk;path_det_walk_players=ok?players:0;
    *skipped=skip;*unmapped=missing;*created=made;*same=ok && unchanged;return ok;
}
/* Same items in the same order as collecting from scratch: rebuilt and sorted
 * only when the walk differs from the previous one in any member or link.
 * Returns 2 for a duplicate key, which fails the frame like before. */
static int path_det_collect(unsigned char *manager,const unsigned char *nav_vtable,unsigned *count,uint64_t *skipped) {
    uint64_t unmapped=0,created=0;int same=0;*count=0;path_det_sort_us=0;
    if(!path_det_walk(manager,nav_vtable,skipped,&unmapped,&created,&same)) {path_det_items_valid=0;return 0;}
    /* Runtime IDs are process-local; order by the portable saved ID.
     * Objects absent from the imported save keep a flagged runtime key;
     * created objects (portable keys on) their created ID in class 1. */
    path_det_unmapped+=unmapped;path_det_created+=created;
    if(same && path_det_items_valid) {*count=path_det_cache_count;++path_det_reuses;return 1;}
    LARGE_INTEGER sort_start,sort_end;QueryPerformanceCounter(&sort_start);unsigned n=0;
    for(unsigned k=0;k<path_det_seq_count;k++) {
        const path_det_member *e=&path_det_seq[k];if(!e->admitted) continue;
        path_det_item *item=&path_det_items[n++];item->controller=e->controller;
        if(e->klass==WORLD_KEY_CREATED) {item->id=e->saved;item->klass=PATH_DET_CREATED;}
        else {item->id=e->saved?e->saved:(1ULL<<63)|e->runtime;item->klass=item->id>>63?PATH_DET_LOCAL:PATH_DET_SAVED;}
    }
    path_det_sort_items(path_det_items,n);
    path_det_items_valid=0;path_det_cache_count=n;*count=n;++path_det_rebuilds;
    for(unsigned i=1;i<n;i++) if(path_det_items[i].id==path_det_items[i-1].id && path_det_items[i].klass==path_det_items[i-1].klass) {
        path_det_seq_valid=0;return 2;
    }
    QueryPerformanceCounter(&sort_end);path_det_sort_us=path_det_elapsed_us(sort_start,sort_end);
    if(path_det_set_on) path_det_set_publish(path_det_items,n);
    path_det_items_valid=1;return 1;
}
static int path_det_refresh_frame(path_det_refresh_fn refresh,path_det_sync_fn sync,unsigned char *manager,
                                  unsigned char *tls,const unsigned char *nav_vtable,const volatile uint32_t *read_bank) {
    unsigned count=0;uint64_t skipped=0;LARGE_INTEGER t0,t1,t2;QueryPerformanceCounter(&t0);
    path_det_stage="collect";if(!manager || !tls) return 0;
    int collected=path_det_collect(manager,nav_vtable,&count,&skipped);
    QueryPerformanceCounter(&t1);path_det_collect_us=path_det_elapsed_us(t0,t1);
    path_det_collect_us=path_det_collect_us>path_det_sort_us?path_det_collect_us-path_det_sort_us:0; /* walk only */
    if(!collected) return 0;
    path_det_stage="duplicate";if(collected==2) return 0;
    uint64_t saved_time,saved_previous;memcpy(&saved_time,tls+PATH_DET_TLS_TIME,8);memcpy(&saved_previous,tls+PATH_DET_TLS_PREVIOUS,8);
    int ok=0;
    __try {
        double before,now;memcpy(&before,&saved_time,8);
        if(path_det_early_every) path_det_early(refresh,tls,count,before);   /* the test switch: client 1's own early reader */
        sync();memcpy(&now,tls+PATH_DET_TLS_TIME,8);
        uint32_t bank=*read_bank;path_det_stage="time";
        if(isfinite(now) && now>before && bank<=1) {
            uint64_t order=0xcbf29ce484222325ULL,stamp=order,stamped=0,current=0,stale=0,restamped=0;path_det_stage="refresh";
            for(unsigned i=0;i<count;i++) {
                /* Two stages ahead: the controller's lines, then (its pointers read) the bank's state and transition entry. */
                if(i+16<count) {unsigned char *ahead=path_det_items[i+16].controller;__builtin_prefetch(ahead);__builtin_prefetch(ahead+0xc0);}
#ifdef PATH_DET_NAV_STATE
                if(i+8<count) {
                    unsigned char *ahead=path_det_items[i+8].controller;
                    unsigned char *state=*(unsigned char**)(ahead+PATH_DET_NAV_STATE),*entry=*(unsigned char**)(ahead+PATH_DET_NAV_TRANSITIONS);
                    if(state) __builtin_prefetch(state+(size_t)bank*PATH_DET_STATE_STRIDE+PATH_DET_STATE_EVENT);
                    if(entry) __builtin_prefetch(entry+(size_t)bank*16u);
                }
#else
                if(i+8<count) {unsigned char *ahead=path_det_items[i+8].controller;__builtin_prefetch(ahead);__builtin_prefetch(ahead+0xc0);}
#endif
                unsigned char *c=path_det_items[i].controller;
                uint32_t cursor=*(volatile uint32_t*)(c+0xc8);
                refresh(c);
                if(cursor==bank && path_det_restamp) {   /* current before the walk: the reader's stamp becomes the walk's */
                    uint64_t held,mine;memcpy(&held,c+0xc0,8);memcpy(&mine,&now,8);
                    if(held!=mine) {memcpy(c+0xc0,&now,8);++restamped;}
                }
                uint64_t when;memcpy(&when,c+0xc0,8);uint32_t after=*(volatile uint32_t*)(c+0xc8);double t;memcpy(&t,&when,8);
                if(cursor==bank) ++current;else if(after==bank && t==now) ++stamped;else ++stale;
                if(path_det_items[i].klass!=PATH_DET_LOCAL) { /* Only portable keys are comparable across clients. */
#ifdef PATH_DET_HASH_V
                    order=path_det_mix(order,path_det_items[i].id);
#else
                    order=path_det_fnv(order,&path_det_items[i].id,8);
#endif
                    /* Hash the stamp relative to the live bank: the physical phase may differ
                     * between clients and the engine treats the two banks symmetrically. */
                    uint32_t relation=after==bank?0:after==2?2:1;
#ifdef PATH_DET_HASH_V
                    stamp=path_det_mix(path_det_mix(path_det_mix(stamp,path_det_items[i].id),when),relation);
#else
                    stamp=path_det_fnv(path_det_fnv(path_det_fnv(stamp,&path_det_items[i].id,8),&when,8),&relation,4);
#endif
                }
            }
            path_det_stamped+=stamped;path_det_current+=current;path_det_stale+=stale;path_det_skipped+=skipped;path_det_restamped+=restamped;
            path_det_players_last=path_det_walk_players;path_det_players_total+=path_det_walk_players;
            path_det_order_hash=order;path_det_stamp_hash=stamp;memcpy(&path_det_last_time,&now,8);
            path_det_last_count=count;path_det_last_bank=bank;++path_det_frames;path_det_stage="done";ok=1;
        }
    } __finally {
        memcpy(tls+PATH_DET_TLS_TIME,&saved_time,8);memcpy(tls+PATH_DET_TLS_PREVIOUS,&saved_previous,8);
    }
    QueryPerformanceCounter(&t2);path_det_refresh_us=path_det_elapsed_us(t1,t2);path_det_total_us=path_det_elapsed_us(t0,t2);
    if(path_det_total_us>path_det_max_total_us) path_det_max_total_us=path_det_total_us;
    return ok;
}
#ifndef PATH_DET_OWN_PLATFORM
static void *nrw_walk_refresh(void);   /* lockstep_nav_refresh_watch.h: X4's original when the hold's hook would run it unchanged */
static int path_det_frame(unsigned char *manager) {
    void **slots=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    if(!slots || !slots[0]) {path_det_stage="tls";return 0;}
    path_det_walk_thread=GetCurrentThreadId();InterlockedExchange(&path_det_walking,1);
    path_det_refresh_fn refresh=(path_det_refresh_fn)(X4P(PATH_DET_REFRESH));
    void *direct=path_det_fast?nrw_walk_refresh():NULL;
    if(direct) {if(path_det_fast==2) ++path_det_direct_would;else {refresh=(path_det_refresh_fn)direct;++path_det_direct;}}
    const int ok=path_det_refresh_frame(refresh,(path_det_sync_fn)(X4P(PATH_DET_SYNC)),
        manager,(unsigned char*)slots[0],X4P(PATH_DET_NAV_VTABLE),(const volatile uint32_t*)(X4P(PATH_DET_READ_BANK)));
    if(direct && !nrw_walk_refresh()) ++path_det_scope_changed;   /* a phase of the hold opened during the walk */
    InterlockedExchange(&path_det_walking,0);return ok;
}
#endif
/* Runs on MoveWorker before the pass is released. One manager is tracked; a
 * replaced or foreign-owned budget word fails closed instead of being adopted. */
static int path_det_budget_frame(unsigned char *manager) {
    if(!manager || ((uintptr_t)(manager+PATH_DET_BUDGET)&7)) {path_det_stage="budget_manager";return 0;}
    volatile LONG64 *word=(volatile LONG64*)(manager+PATH_DET_BUDGET);
    if(path_det_budget_manager) {
        int ok=manager==path_det_budget_manager && (uint64_t)InterlockedCompareExchange64(word,0,0)==PATH_DET_BUDGET_LIFTED;
        if(!ok) path_det_stage="budget_owner";else ++path_det_budget_frames;
        return ok;
    }
    if((uint64_t)InterlockedCompareExchange64(word,(LONG64)PATH_DET_BUDGET_LIFTED,(LONG64)PATH_DET_BUDGET_NATIVE)!=PATH_DET_BUDGET_NATIVE) {
        path_det_stage="budget_native";return 0;
    }
    path_det_budget_manager=manager;path_det_budget_applied=1;++path_det_budget_frames;return 1;
}
static void path_det_restore(void) {
    if(!path_det_budget_applied) return;
    unsigned char *published=NULL;
    /* Only a still-published manager is written; otherwise restoration stays false. */
    if(!read_local(X4P(PATH_DET_MANAGER),&published,8) || published!=path_det_budget_manager) return;
    if((uint64_t)InterlockedCompareExchange64((volatile LONG64*)(published+PATH_DET_BUDGET),
        (LONG64)PATH_DET_BUDGET_NATIVE,(LONG64)PATH_DET_BUDGET_LIFTED)==PATH_DET_BUDGET_LIFTED) {
        path_det_budget_applied=0;path_det_budget_restored=1;
    }
}
#ifndef PATH_DET_OWN_PLATFORM
static int path_det_pins(void) {
    return hash_ok(X4P(PATH_DET_REFRESH),537,"d301bea94b279ddce92ced403bafdd17a90ed2eb83c5cc5944cf2ae600fc4a4f") &&
        hash_ok(X4P(PATH_DET_SYNC),101,"e416f11fb3a8d1f3d6c4e40995a2f57582064bd6e68539f636f96c2f3b6c3020") &&
        /* UpdateBatch around (not including) the agent-hook rel32 at 0xeaed70. */
        hash_ok(X4P(0xeaecc0),176,"b83d2ecd5752c4ae0de3a7e250064a720a983b3bd427bc530baeceaba558922f") &&
        hash_ok(X4P(0xeaed74),353,"0d710205daf528902a2b95da8418d7173ea4e0fea8676d1b297c3885b6b140cf") &&
        hash_ok(X4P(0xeaf2b0),216,"c44bc6f94a518ef5613a518587617c01250558926488dac7a80f14a970039e11") &&
        hash_ok(X4P(0xeabb8d),17,"13ac1795954cab2bc61fac315ec5635c94ac92bf19c51d5c079da5ec9a4d05f7") &&
        /* Players' controllers (path_det_admits): the PlayerController built on a NavigationController (0xd83ae0: the
         * transfer constructor 0xea4c00, then U::PlayerController::vftable 0x2c39488), its transform reader that refreshes
         * through GetTransformImpl in its Agent branch (0xd8a680), and the release that builds the NavigationController
         * back from it at the stand-up (0x450380 -> 0xea4c00, which copies +0xc0..+0xd8: the stamp). */
        hash_ok(X4P(0xd83ae0),761,"8dc02f6d8f93ead6ba5f019efcebfcc668721cfb63bf05de76f6c1b44616cd93") &&
        hash_ok(X4P(0xea4c00),654,"5094ca3adf5fe63c6a9f6cd6e98020e405c4ed5f461469ce935973fd7a9afaf1") &&
        hash_ok(X4P(0xd8a680),3416,"b0b97f49d47dc07a8093fce44c74184f39020b66a00b67ea8c26953db9a32f6d") &&
        hash_ok(X4P(0x450380),1110,"8682c85c8ad6cc9040517c50831418a3ed43fb11b80c5d599fb8169baa5ac60e");
}
#endif
static int path_det_arm(unsigned mask) {
    /* A loading-UI reload reruns configuration: accept only the same mask. */
    if(path_det_armed) return stats.active && path_det_mask==mask;
    if(!mask || mask>3 || !stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId()!=ui_thread ||
       !path_installed || ((mask&PATH_DET_REFRESH_BIT) && !(path_options&1)) || !path_det_pins()) return 0;
    path_det_mask=mask;InterlockedExchange(&path_det_armed,1);return 1;
}
/* gate.path_determinism_restamp(): native_gate_nav_walk_stamp, after the walk is armed (bit 1), before the first admitted
 * frame, on the UI thread. Again: 1. */
static int path_det_restamp_arm(void) {
    if(path_det_restamp) return 1;
    if(!path_det_armed || !(path_det_mask&PATH_DET_REFRESH_BIT) || !stats.active || stats.issued || GetCurrentThreadId()!=ui_thread) return 0;
    InterlockedExchange(&path_det_restamp,1);return 1;
}
/* gate.path_determinism_fast(mode): native_gate_path_det_fast (1 on, 2 check), armed like the restamp. Again: the same mode. */
static int path_det_fast_arm(unsigned mode) {
    if(mode<1 || mode>2) return 0;
    if(path_det_fast) return (unsigned)path_det_fast==mode;
    if(!path_det_armed || !(path_det_mask&PATH_DET_REFRESH_BIT) || !stats.active || stats.issued || GetCurrentThreadId()!=ui_thread) return 0;
    InterlockedExchange(&path_det_fast,(LONG)mode);return 1;
}
/* gate.path_determinism_early(every, count): the test switch, armed like the restamp. */
static int path_det_early_arm(unsigned every,unsigned count) {
    if(!every || every>100000u || !count || count>64u) return 0;
    if(path_det_early_every) return path_det_early_every==every && path_det_early_count==count;
    if(!path_det_armed || !(path_det_mask&PATH_DET_REFRESH_BIT) || !stats.active || stats.issued || GetCurrentThreadId()!=ui_thread) return 0;
    path_det_early_count=count;path_det_early_every=every;return 1;
}
static int path_det_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity,"armed=%ld mask=%u frames=%llu count=%u bank=%u time=%016llx stamped=%llu current=%llu stale=%llu skipped=%llu "
        "unmapped=%llu order=%016llx stamps=%016llx budget_frames=%llu budget_applied=%d budget_restored=%d stage=%s failures=%lld "
        "collect_us=%llu sort_us=%llu refresh_us=%llu total_us=%llu max_total_us=%llu reuses=%llu rebuilds=%llu lookups=%llu id_hits=%llu created=%llu walk=%016llx "
        "restamp=%ld restamped=%llu early=%u:%u early_calls=%llu early_refreshed=%llu",
        path_det_armed,path_det_mask,(unsigned long long)path_det_frames,path_det_last_count,path_det_last_bank,(unsigned long long)path_det_last_time,
        (unsigned long long)path_det_stamped,(unsigned long long)path_det_current,(unsigned long long)path_det_stale,
        (unsigned long long)path_det_skipped,(unsigned long long)path_det_unmapped,(unsigned long long)path_det_order_hash,(unsigned long long)path_det_stamp_hash,
        (unsigned long long)path_det_budget_frames,path_det_budget_applied,path_det_budget_restored,path_det_stage,(long long)path_det_failures,
        (unsigned long long)path_det_collect_us,(unsigned long long)path_det_sort_us,(unsigned long long)path_det_refresh_us,
        (unsigned long long)path_det_total_us,(unsigned long long)path_det_max_total_us,(unsigned long long)path_det_reuses,
        (unsigned long long)path_det_rebuilds,(unsigned long long)path_det_lookups,(unsigned long long)path_det_id_hits,
        (unsigned long long)path_det_created,(unsigned long long)path_det_walk_hash,path_det_restamp,(unsigned long long)path_det_restamped,
        path_det_early_every,path_det_early_count,(unsigned long long)path_det_early_calls,(unsigned long long)path_det_early_refreshed);
#ifndef PATH_DET_OWN_PLATFORM
    if(n>0 && (size_t)n<capacity) {   /* the players walked (the file's top, "The hotfix's players"), whole or not at all */
        const int m=snprintf(out+n,capacity-(size_t)n," players=%u/%llu hash_v=%d fast=%ld created_only=%llu check_keys=%llu key_mismatches=%llu"
            " direct=%llu direct_would=%llu scope_changed=%llu",path_det_players_last,(unsigned long long)path_det_players_total,PATH_DET_HASH_V,
            path_det_fast,(unsigned long long)path_det_created_only,(unsigned long long)path_det_check_keys,
            (unsigned long long)path_det_key_mismatches,(unsigned long long)path_det_direct,(unsigned long long)path_det_direct_would,
            (unsigned long long)path_det_scope_changed);
        if(m>0 && (size_t)m<capacity-(size_t)n) n+=m;else out[n]=0;
    }
#endif
    return n>0 && (size_t)n<capacity?n:0;
}
