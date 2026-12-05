/* Determinism fix: native_gate_nav_mesh = 'observe' | 'sync' | 'async' (stop reason 186;
 * reports/LOCKSTEP-ON-FOOT-20261101.txt sections 10 and 11).
 *
 * w1bfoot / s1k1 (both ships 3 km from the wharf AVK-777): the relay's digest differed at ticks
 * 65-66 and 68-71 (66-67 in s1k1) and agreed again at 67 and 72, while every logged row agreed.
 * census_runtime_callers.py --first: the shared runtime-ID list parts at tick 70, one allocation
 * more on client 2 from the stack caab18 <- 1111aaa <- 111c477 <- 9d0127 (NPCSlotsValidatedEvent
 * slot 2) <- c9d5c8 <- 99c5b0 <- 99a4ed <- 6b86a1, cue OnNPCSlotsValidated (md/npc_instantiation.xml:
 * InstantiateNPCs places the station's people). The digest carries the next runtime ID
 * (native_gate_runtime_ids_barrier), so the same NPCs created two ticks apart are a transient
 * difference; their scripts start two ticks apart for good.
 *
 * What X4 does [F, pinned 9.00]:
 *   request   an object that gets its props (GeneratePropsEvent 0xce -> Positional slot 521 0x753de0,
 *             also WalkableModule slot 521) asks AI::NavMeshCache (*0x6cf21f8) for its interior nav
 *             helper: 0x75b3d0 -> 0x1087df0(cache, id, 1, priority: 0 the player's own container, 1, 2)
 *             puts the ID into one of four priority sets (sizes cache+0x248+0x40*i); a rebuild 0x75b440
 *             appends to the list +0x320 (size +0x328). Both under the lock +0x1f0, and both release the
 *             cache's semaphore (+0x58) once per call.
 *   debounce  a request that adds its ID (0x1087fbb) and every rebuild request (0x75b538) also put the ID
 *             into the busy set +0x170 (lock +0x148). The cache's frame update (primary vtable slot 1,
 *             0x1087d90) clears +0x1b0 and swaps it with +0x170; it runs only from 0xef41e0 on the
 *             Movement worker (TLS+0x314), i.e. once per UniverseFrameUpdate (0x9fe5a4). The busy test
 *             0x108ca70 reads both sets, so an ID stays busy until the second UniverseFrameUpdate after
 *             its request.
 *   thread    the cache's own thread (secondary vtable slot 1, 0x1087810) waits on the semaphore
 *             (0x10878d9, WaitForSingleObject through the import 0x1bc14b0), then takes the lowest ID of
 *             each set in turn and builds it: 0x108bb90(cache, id) at 0x108793c; then the rebuild list:
 *             0x108adb0(cache, id, params) at 0x1087a76. An ID is erased from its set only after its build
 *             returned. Both builds take the build lock +0x30 and Sleep(10) while their ID is busy, so
 *             natively a helper is built at wall-clock time 10 ms after the busy sets let it go.
 *   publish   the build stores the helper with the thread's TLS game time (+0x18 of the record) and
 *             0x108c800 publishes it in the map +0xd0 (lock +0xa0; lookups 0x75b300) and posts
 *             U::NavHelperGeneratedEvent (0x2baf4c8) to the object with the thread's TLS game time through
 *             0x99a720 (PostEventDeferred); a rebuild posts NavHelperRegeneratedEvent (0x2baf570). Their
 *             dispatch is listener slot 454/455: NavContext 0x6b8550 posts U::NPCSlotsValidatedEvent to the
 *             interior and its station -> md/npc_instantiation.xml OnNPCSlotsValidated.
 *   stop      the thread runs while the byte cache+0x60 is set (0x10878b3, tested at 0x1087d25); the
 *             cache's shutdown (0x1226ddd) clears it, releases the semaphore and waits for the thread.
 * So when the people of a station appear, and when a walking NPC or the player finds the interior's nav
 * helper, is the cache thread's wall-clock time on each client.
 *
 * 'sync': three call sites of the thread loop go through our code: the two builds (5-byte calls, through
 * jump stubs) and the thread's wait on its semaphore (the 6-byte import call keeps its length: its
 * displacement points at our pointer cell, so the return address is X4's own). From the thread's first
 * arrival at its wait after arming the thread neither takes an ID nor builds outside the gate's joins:
 *   take      after the semaphore wait returns, the thread waits at the take gate while the builds are
 *             closed. So it takes IDs only inside a join, from the sets as the joined world left them, in
 *             X4's own loop order: which ID it holds no longer depends on wall-clock time.
 *   build     a build waits while the builds are closed. Inside a join a busy ID is not built (the thread
 *             would Sleep(10) in X4's build until a UniverseFrameUpdate the join holds back): it is held,
 *             deferred to a later join, and the join does not wait for it. The busy sets are only changed
 *             by requests and UniverseFrameUpdates, so which join builds an ID is the same on every client.
 *   join      the gate's main-thread join (MoveWorker joined, before FrameTick, right after the nav octree
 *             join) opens the builds, waits until the thread holds nothing it can build (no build running;
 *             no ID left in the four sets or the rebuild list, or the held ID deferred) and closes them
 *             again. Inside the join the builder's TLS game time is the join's game time (the frame
 *             thread's TLS time at the join), so the record's time and the event's time are the same on
 *             every client; it is put back after the build.
 * Before the first join (the snapshot load and the boot) nothing is built: every helper the load asks for
 * waits, and the joins drain them as the busy sets let them go. The boot runs one UniverseFrameUpdate, so
 * the load's requests are still busy at join 0 (one deferral) and are built at join 1, at tick 1's game
 * time; requests made later in the boot frame follow at join 2. Arming releases the semaphore once so an
 * idle thread comes round to its (now ours) wait in the menu; a build taken before that arrival runs
 * natively while the menu lasts (pre_gate=); once the load is requested (boot phase 1) the builds close
 * whether or not the thread came round (cycled=0).
 * Build 162 (footr1, footr2) stopped at boot with join_timeout: builds were open until the first join, the
 * thread took a load ID at once and slept in X4's build on the busy sets; the join held back the
 * UniverseFrameUpdate that would clear them. Now nothing waits on the busy sets inside a join, and a build
 * found sleeping on them there (it entered X4's build outside a join) stops at once (build_busy) instead
 * of after the 30 s timeout.
 * The receipt NMESH_1:<builds>:<hash> joins the declared state: the hash folds, per join with builds,
 * the tick, the count and an order-independent sum over (portable key, class, kind) of what the join
 * built, so a helper built at another join on one client, or another set, differs at once.
 * 'observe' installs the same sites without waiting: NAV_MESH_ROW per finished build with the tick read
 * on the builder thread (the frame in which the helper became visible), key, kind, time and the build's
 * microseconds; nothing else changes.
 * Residual [I]: a thread that does not come round to its wait before the load (cycled=0: it was in a
 * native build of the menu's world when the load was requested) holds the first ID it takes after that
 * from wall-clock time; an ID taken in the menu and destroyed by the load is built (a no-op) at the first
 * join it is not busy at, counted in that client's receipt (unkeyed=). The order of the builds inside a
 * join follows X4's loop; events posted at the same time keep that order.
 * Pins: the thread loop (with its three calls as X4 has them), the build, its publish-and-post, the
 * rebuild, the busy test and the frame update. Stop reason 186: a site or stub no longer ours, a pin
 * change, a join timeout (a build that does not end, left open), a build sleeping on the busy sets inside a
 * join (build_busy, left open), a full join list, the cache's shutdown while the gate runs (shutdown: the
 * thread is let go). Stop opens the builds before the sites go back; a build or take waiting in our code
 * then runs as natively. Windows gate only.
 *
 * 'async' (the busy wharf, showcase take wlapse: 228 builds inside ticks by 4,729, 80 s, single rebuilds of the wharf
 * 0.4-2.3 s, its generate 13.3 s; the session at ~6 ticks/s): 'sync' with the work off the tick. What a build reads
 * [F, pinned 9.00]: the generate 0x108bb90 and the rebuild 0x108adb0 look the object up by its ID (a counted handle),
 * read its bounds (vfuncs 0x14c0/0x1c10) and the static nav config, and then GATHER (0x1088940, under the
 * ComponentViewCacheReaders read lock): the object's components (ComponentFilterAnd), each one's transform to the root,
 * its template geometry and every model part with collision geometry, at its static transform or, for an animated
 * component (flag 0x4d), its CURRENT animated one (0x74ccb0: dock-bay fences, doors), copied by value into two vectors
 * (0x90 / 0x70 a part). That is all the simulation state a build reads. After it: the collision meshes through the
 * AssetManager (0x10885a0), one Recast tile per (x,z) (0x108a0f0, from the gathered vector; the object only for its name in
 * error messages), Detour's navmesh, query and crowd: private memory. What it writes: the generate's record (its time
 * +0x18 the TLS time) goes to publish 0x108c800 (the map +0xd0 if the ID is still wanted, +0x330; NavHelperGeneratedEvent);
 * the rebuild finds the PUBLISHED record before the gather, builds the tiles under its request's box and swaps each into
 * the LIVE navmesh as it goes (0x150fc10/0x150fd90/0x150f5d0 under the record's lock +0x20), then posts
 * NavHelperRegeneratedEvent. The loop builds the four sets dry, then ONE rebuild from the list +0x320 (a list: every
 * DockingBayFenceStateListener change asks for a whole-station rebuild with the fence's box), and so on.
 * So in 'async':
 *   take       as in 'sync': only inside a join, in X4's loop order, a busy ID deferred.
 *   snapshot   the lookup and the gather run inside the take's join T (the join waits until the gather returned: site 3/4).
 *   background the rest runs on the cache's thread while the next ticks run; nothing it does is seen by the simulation.
 *   release    at the join R = T + K: the generate's publish (site 5: the record's +0x18 and the TLS time are R's game time),
 *              the rebuild's tile swaps (each tile the build made is taken at site 7 and handed back as none, so the
 *              rebuild swaps nothing; they are swapped at R, in X4's order, into the record the map holds then, under its
 *              lock) and its event (site 8, R's time). The build returns only at R, so the loop's erase and its next take
 *              are inside R too. Join R waits only while a client's build is not done (a stall, counted).
 *   K          from the snapshot only (deterministic): est = base + geom x parts + tile x tiles (the generate's grid, the
 *              rebuild's boxes), K = ceil(est x safety / tick), clamped to [kmin, kmax] (0: built inside its join, as in
 *              'sync'); the model is native_gate_nav_mesh_model, its hash in the receipt NMESH_A1:<model>:<builds>:<hash>, so
 *              clients on another model or mode part at once.
 *   coalesce   when a rebuild is taken (inside its join) every later list entry of the same ID is merged into it: the box
 *              the union, the entries unlinked and freed as the unregister 0x1088050 does; inside the union only the tiles
 *              near one of the merged boxes are built (site 7), so a merge never builds more than the boxes asked for.
 *   window     a hot join's T (gate.nav_mesh_window(T) at the SAVE_AT, every session client; the joiner from its package):
 *              a build in flight at T is released at T, and builds taken from T to T + NMESH_JOIN_WINDOW are built inside
 *              their join ('sync'), so the save holds nothing in flight and the joiner's catch-up is as in 'sync'.
 *   escapes    a build waiting for its R holds X4's build lock +0x30, which the cache clear 0x1088360 of a world reset
 *              takes: the wait lets go when the reset's flag (appStateFlags & 8, 0x6adf9fc, set first by 0x9ec1d0) is up
 *              (stage reset), when the builds are open for good (a stop), the module failed, or the cache shuts down.
 *   agreed     (native_gate_nav_mesh_release 'agreed', protocol 3 input wire): R is not T + K but the first admission at
 *              which every playing slot has reported the build done, as the nav octrees' 'agreed' mode shows an octree.
 *              The stalls it replaces (laptop, 29 Nov, rk9 flight with both parallel keys: 11 builds of 390-890 ms against
 *              K = 8-10 ticks, the join waiting 68-350 ms each, on both clients; the meshes' asset loads, prep_us, are most
 *              of the work and the model has no term for them, nor for a slower PC). In flight there is one build (X4's
 *              build lock), named by its take T: the takes are inside joins, so T is the same on every client, and a later
 *              build has a later T (it is taken at the earlier one's release at the soonest). So:
 *                report    while a build waits for agreement, a client whose build of T arrived at its release wait sends
 *                          T in its 'navmesh' input section (kind 0x4e, 4 bytes, u32 little endian; cumulative: a dropped
 *                          tick loses nothing);
 *                agree     on admission of tick A (every client, the identical blobs; a slot's latest report kept) the
 *                          build of T is released at A when every slot covers T (its report >= T) or does not play at
 *                          those blobs' proposal tick (the relay stands in: dropped, --solo, before a hot join's
 *                          handover; noct_silent_slots); the join of A releases it, a playing client's build is done by
 *                          then, so no join waits for it. A silent client's build may be late: its join waits (a stall).
 *                cap       a build not agreed by T + max(K, NMESH_AGREE_CAP) is released there (the model's rule then:
 *                          the join waits for a late build), so a build no other client takes (none known) or a report
 *                          lost for good never holds the meshes back for more than the cap.
 *              The hot join's window releases a waiting build at T as before; what is taken in the window is built inside
 *              its join, and a joiner starts with no report and no build waiting, as every session client after T. The
 *              section's receipt is the constant NMA_1 (the agreement only moves R; the NMESH_A1 receipt folds each join's
 *              builds, so clients that released at another join part at once). The 'agreed' bit joins the model's hash.
 * Rows (every mode): take=, release=, gather_us= (inside the join in 'async'), prep_us= (the meshes), us= (the work),
 * wait_us= (ready to R), stall_us= (join R waited), tiles=/kept=/skipped=, geoms=, est_us=, k=, merged=, snap= (a hash of what
 * the gather copied, process addresses left out: equal on every client unless an animated part's transform differs).
 *
 * Simulation poses in the gather (native_gate_nav_mesh_pose = 'sim', the default with 'sync' and 'async'; 'stock' keeps X4's).
 * Seen 27 Nov (showcase take crisis1, run 20261127-135009, player 2's frigate 0xa214c): the rebuild taken at 8,447 gathered
 * the same 36 parts on both clients with another snap= (50be9cf6.. against e9bd161f..). What the gather reads [F, 9.00] is
 * the client's published view caches (the banks object+0xe0+i*0x80, i = g_ComponentViewCacheIndex or, on the MoveWorker,
 * its own): the components through their cached children (0x48fe70: +0xf0/+0xf8 of the bank), each one's transform to the
 * object composed from the cached poses (0x3dde10, the call at 0x1088c5d), and an animated component's parts at their
 * published poses (0x74ccb0 at 0x1088ff2: the bank's part array +0x110 if this client published one, else the part's own
 * +0xf0). The banks are what a client's cache build (BuildCache, from its cameras' cache specifications) and its display
 * layers wrote (docs/PIPELINING.md), so the input of a build is per client. With 'sim':
 *   where      the gather of a build taken inside a join runs on the join's thread (the gate's, MoveWorker parked): the cache's
 *              thread hands it over at site 3/4 and waits (gathers=); nothing else runs then, and what it samples (an animated
 *              part's sequence going on, the listeners it serves) happens at that join on every client.
 *   links      site 9: 0x3db8a0(component, m, the join's game time, object, 0) instead: the live parent chain from each link's
 *              own transform at the frame's time (the composition lockstep_body_pose.h's 'sim' takes), not the cached poses.
 *   parts      site 10: GetNodeTransform 0x74c2d0(component, out, part, the join's game time, 1, 1, 0) (the call the part's
 *              physics shape makes, 0xc6604): the part's animation sampled at that time, in the component's frame; its rows
 *              (translation first) put in the published layout (translation last) the gather reads.
 *   children   0x48fe70 still walks the cached children (NAV_MESH_GEOM_ROW children=, and live= the live child containers
 *              +0xa0/+0xa8 counted beside it). crisis1, 27 Nov: the cached lists were the same on both clients for every
 *              owner, the live containers were not (one child more on one client for the frigate and the Xenon ships: a
 *              client's own objects), so the cached list stays what the gather walks.
 * The 'pose' bit joins the release model's hash (NMESH_A1), so clients on another rule part at once.
 *
 * Watch (native_gate_nav_mesh_watch, diagnostic, default off): NAV_MESH_REQ_ROW per rebuild request (an entry hook on 0x75b440:
 * the request's tick, thread, scope, the nav owner's key, the box, the calling site and, for the listener sites, the
 * listener's class and component; X4's frames) and NAV_MESH_GEOM_ROW per gathered geometry (the build's take and key, the
 * geometry's owner component (key and class, through a hook of the per-component bounds call 0x1088bf6), its kind, name and
 * transform hash, and for an animated part where its stock pose came from (published bank or the part's own) and how far the
 * simulation's pose is from it). Two clients' rows name the request one client made alone and the geometry that differs. */
#define NMESH_STOP_REASON 186u
#define NMESH_CACHE 0x6cf21f8u            /* AI::NavMeshCache* */
#define NMESH_GENERATE 0x108bb90u         /* (cache, id) */
#define NMESH_REGENERATE 0x108adb0u       /* (cache, id, params) */
#define NMESH_BUSY 0x108ca70u             /* (cache, id): in the frame's busy sets */
#define NMESH_WAIT_IAT 0x1bc14b0u         /* KERNEL32!WaitForSingleObject: the thread's wait on its semaphore */
#define NMESH_GATHER 0x1088940u           /* (&object, &parts, &bounds, &obstacles, config): the simulation state a build reads */
#define NMESH_PUBLISH 0x108c800u          /* (cache, id, record) */
#define NMESH_TILE 0x108a0f0u             /* (x, z, ..., &size, &parts, &rcConfig, ...): one Recast tile, private memory */
#define NMESH_POST 0x99a720u              /* U::EventSource::PostEventDeferred(object, event, time) */
#define NMESH_TILE_REF 0x150fc10u         /* (navmesh, x, z): the tile ref at (x, z) */
#define NMESH_TILE_REMOVE 0x150fd90u      /* (navmesh, ref) */
#define NMESH_TILE_ADD 0x150f5d0u         /* (navmesh, data, size): status, bit 31 a failure */
#define NMESH_FREE 0x1a0e5c0u             /* Detour's free (a tile the navmesh did not take) */
#define NMESH_DELETE 0x174f310u           /* sized delete (a rebuild list node, 0x50 bytes) */
#define NMESH_APP_FLAGS 0x6adf9fcu        /* appStateFlags: & 8 while the world is torn down (0x9ec1d0 sets it first) */
#define NMESH_SEMAPHORE 0x58u             /* cache+0x58: released once per request */
#define NMESH_RUN_FLAG 0x60u              /* cache+0x60: the thread runs while set; cleared only by the cache's shutdown */
#define NMESH_MAP_LOCK 0xa0u              /* cache+0xa0: the published map's lock */
#define NMESH_MAP 0xd0u                   /* cache+0xd0: the map's head; the root at +8; node {parent, left, right, .., key +0x20, record +0x28} */
#define NMESH_LIST_LOCK 0x1f0u            /* cache+0x1f0: the sets' and the rebuild list's lock */
#define NMESH_LIST 0x320u                 /* cache+0x320: the rebuild list's head node; node {next, prev, id +0x10, box +0x20} */
#define NMESH_LIST_SIZE 0x328u
#define NMESH_RECORD_TIME 0x18u           /* record+0x18: its game time */
#define NMESH_RECORD_LOCK 0x20u           /* record+0x20: the navmesh's lock */
#define NMESH_TLS_INIT 0x174f5fcu         /* the thread's TLS on demand (as every X4 function does first) */
#define NMESH_TLS_TIME 0x300u
#define NMESH_HIER 0x3dde10u            /* (component, m, space, flag): the composition from the published view caches */
#define NMESH_GTR 0x3db8a0u             /* (component, m, time, space, 0): the live parent chain at a time */
#define NMESH_PART_POSE 0x74ccb0u       /* (component, part): the published part pose, else the part's own +0xf0 */
#define NMESH_NODE 0x74c2d0u            /* GetNodeTransform(component, out, part, time, post, animated, 0): the live part pose */
#define NMESH_REQUEST 0x75b440u         /* the rebuild request (nav owner, box) */
#define NMESH_BOUNDS_SITE 0x1088bf6u    /* the gather: call [rax+0x14c0], a component's bounds, once a component (watch) */
#define NMESH_SITES 11u
#define NMESH_POSE_SITES 9u             /* sites 9 and 10: the gather's links and animated parts ('sim') */
#define NMESH_WAIT_SITE 2u
#define NMESH_JOIN_MS 30000u
#define NMESH_RELEASE_MS 600000u          /* 'async': how long a join may wait for a background build due at it */
#define NMESH_POLL_MS 50u                 /* a waiting thread looks at the cache's run flag this often */
#define NMESH_JOIN_WINDOW 10u             /* a hot join: builds from T to T + 10 inside their join (lockstep_join.h JOIN_NMESH_CATCHUP) */
#define NMESH_MEMBERS 32u                 /* 'async': boxes merged into one rebuild */
#define NMESH_RING 4096u
#define NMESH_JOIN_MAX 1024u
#define NMESH_STUB_SIZE 0x1000u
enum {NMESH_OFF,NMESH_OBSERVE,NMESH_SYNC,NMESH_ASYNC};
enum {NMESH_K_GENERATE,NMESH_K_REGENERATE};
enum {NMESH_GATE_WAIT,NMESH_GATE_ARRIVED,NMESH_GATE_FORCED};
/* Where the builder thread is (under the lock): NATIVE before it came round to our code. */
enum {NS_NATIVE,NS_RUN,NS_PARKED,NS_TAKE_WAIT,NS_BUILD_WAIT,NS_DEFERRED,NS_SNAPSHOT,NS_BACKGROUND,NS_RELEASE_WAIT,NS_RELEASING};
/* The loop's two builds and the builds' five calls are 5-byte calls (e8 rel32 to the function); the wait is a 6-byte import
 * call (ff 15 disp32 to the import's slot). Only the 4-byte displacement at the end changes. */
static const struct {unsigned rva,target,len;} nmesh_sites[NMESH_SITES]={
    {0x108793cu,NMESH_GENERATE,5},{0x1087a76u,NMESH_REGENERATE,5},{0x10878d9u,NMESH_WAIT_IAT,6},
    {0x108bda7u,NMESH_GATHER,5},      /* 3: the generate's gather */
    {0x108b031u,NMESH_GATHER,5},      /* 4: the rebuild's gather */
    {0x108c628u,NMESH_PUBLISH,5},     /* 5: the generate's publish */
    {0x108c2c5u,NMESH_TILE,5},        /* 6: the generate's tile (timing) */
    {0x108b562u,NMESH_TILE,5},        /* 7: the rebuild's tile (taken in 'async') */
    {0x108b65fu,NMESH_POST,5},        /* 8: the rebuild's event */
    {0x1088c5du,NMESH_HIER,5},        /* 9: the gather's link of a component to the object */
    {0x1088ff2u,NMESH_PART_POSE,5}};  /* 10: the gather's animated part */
/* The sizes the thread's emptiness test reads (0x1087adb): the four priority sets and the rebuild list. */
static const unsigned nmesh_count_offsets[5]={0x248u,0x288u,0x2c8u,0x308u,0x328u};
static const struct {unsigned rva,size;const char *sha;} nmesh_pins[]={
    {0x1087810u,0x571u,"88483ea207403b2ed3834cc79edef441a64cb5674e5fb1664a7e60fd20ba2ca0"},  /* the thread loop (sites as X4 has them) */
    {0x108bb90u,0xc66u,"e1a9ecc1e6510fc92961c349fbc0525f638d1638b2c4046727be4857c8d63ae3"},  /* the build */
    {0x108c800u,0x26eu,"f148e1529e7c4959a5709d8179c3275ef7afc3b5852629d752b48a924585bc70"},  /* publish and post */
    {0x108adb0u,0xa98u,"96a941cf3aee59be9c745683739639169fdda486b2d24c322468aebd3bff9857"},  /* the rebuild */
    {0x108ca70u,0xbdu,"630db395df5523e2bce2ebd2aac2bae4ea086ca1a4b37631dad4c087c2c6f312"},   /* the busy test */
    {0x1087d90u,0x5du,"ba8bd83cd65fe4a912a7bcbe0a4027e398a34f8172698fb1da6e1e610b55889a"},   /* the frame update: clears the busy sets */
    {0x1088940u,0xd47u,"85dbbbbf0095693df79a08b6f996b9937cc4d31d2015569c19b0a3ef489b4f40"},  /* the gather */
    {0x108a0f0u,0xad9u,"436b5270b6c86350c8f2c3893b455a71046bdb7f2d5fc5f0565b6cb45f335501"},  /* the tile */
    {0x150fc10u,0x86u,"18b2989d38150bac46c88e47fbb790e3dbe3e4f69a3d6fbfb67d3dd9d9f471f1"},   /* Detour: the tile ref at (x, z) */
    {0x150fd90u,0x82u,"3f417a336ccdf99e37368f0b1c312ac4d92b567fa3a2d5e8bbdf4144b0697b08"},   /* Detour: remove a tile (its first block) */
    {0x150f5d0u,0x55u,"cf781b1340024a69e974b85bfeb07d80f3f64ec32751e19d54eeb17761bafc00"},   /* Detour: add a tile (its first block) */
    {0x174f310u,0x5u,"2bfe6841644386f7ccbe96cec53800ac8bd03bbe22208861b894f64db857be9c"},    /* the sized delete */
    {0x1a0e5c0u,0x11u,"908c4bb1d0c171e573fe35aef9c2e1d040862cd2db0e3acdd9ffff345532d722"},   /* Detour's free */
    {0x3dde10u,0x811u,"3b757e4ac925248a081c1a675a3491b28a368289fb7434ced473c75dd073d0eb"},   /* the cached composition (site 9's) */
    {0x3db8a0u,0x465u,"6e28847e1ab6eb2e206ec564645b32dee94a0fdd2eefe0884bdedad46da1ad90"},   /* the live composition */
    {0x74ccb0u,0x73u,"807ca854ea3743262faddda76137759a9df753dc9ae90e5e574c69d62a311eaf"},    /* the published part pose (site 10's) */
    {0x74c2d0u,0x242u,"0f7247795dc7a948cbc5595117b28914ea8ef3a33e090b93fddd55017f6ff6ed"}};  /* GetNodeTransform */
/* The watch's request hook: the entry's first instructions (mov rax,rsp; mov [rax+0x18],rbx) go on a trampoline. */
static const unsigned char nmesh_req_head[7]={0x48,0x8b,0xc4,0x48,0x89,0x58,0x18};
#define NMESH_REQ_PIN_SIZE 0x40u
#define NMESH_REQ_PIN_SHA "062420351f4cf2bdef308e4216adc78576e5991ffaca7d87fa8b4bd7dc2e4eb7"
/* The bounds call (ff 90 c0 14 00 00): the watch's five bytes are a call to its stub, the sixth stays. */
static const unsigned char nmesh_bounds_original[6]={0xff,0x90,0xc0,0x14,0x00,0x00};
typedef uint64_t (*nmesh_generate_fn)(void *,uint64_t);
typedef uint64_t (*nmesh_regenerate_fn)(void *,uint64_t,void *);
typedef unsigned char (*nmesh_busy_fn)(void *,uint64_t);
typedef unsigned char *(*nmesh_tls_fn)(void);
typedef void (*nmesh_gather_fn)(void *,void *,void *,void *,void *);
typedef uint64_t (*nmesh_publish_fn)(void *,uint64_t,void *);
typedef void *(*nmesh_tile_fn)(int,int,void *,int *,void *,void *,void *,void *,void *);
typedef uint64_t (*nmesh_post_fn)(void *,void *,double);
typedef uint32_t (*nmesh_tile_ref_fn)(void *,int,int);
typedef uint32_t (*nmesh_tile_remove_fn)(void *,uint32_t);
typedef uint32_t (*nmesh_tile_add_fn)(void *,void *,int);
typedef void (*nmesh_free_fn)(void *);
typedef void (*nmesh_delete_fn)(void *,size_t);
typedef void *(*nmesh_hier_fn)(void *,float *,void *,uint64_t);
typedef void (*nmesh_gtr_fn)(void *,float *,double,void *,unsigned char);
typedef float *(*nmesh_part_pose_fn)(void *,void *);
typedef float *(*nmesh_node_fn)(void *,float *,void *,double,unsigned char,unsigned char,void *);
typedef void (*nmesh_request_fn)(void *,void *);
typedef struct {uint64_t tick,id,us,time,take,gather_us,prep_us,wait_us,stall_us,tiles,kept,skipped,geoms,est_us,k,merged,snap;uint8_t kind,joined,async;} nmesh_row;
/* 'async': the release model (native_gate_nav_mesh_model 'base:geom:tile:safety:kmin:kmax:sync:coalesce[:pair]', microseconds
 * and percent; every client the same, its hash in the receipt). The estimate: base + geom x parts + tile x tiles + pair x tiles x
 * parts (a tile is rasterised against the object's parts, so a dense station costs more a tile: the busy wharf's generate
 * 44 ms a tile with 482 parts, the rooms station's 2.3 ms with 92).
 * Built in, fitted to 136 builds of the busy wharf and the rooms station (27 Nov, async3 and rooms): 150 ms + 1 ms a tile +
 * 70 us a tile and part, 150%: 7 of 136 releases waited (at most 0.1 s, 0.5 s together), a mesh came late by 0.18 s at the
 * median, 0.28 s p90, 13 s at most (the wharf's 703-part rebuild). 100 ms + 70 ms a tile (the first fit, wharf only) put the
 * rooms station's first helper 28 s after its 0.6 s build, after its player had docked there. */
typedef struct {uint32_t base_us,geom_us,tile_us,safety_pct,kmin,kmax,sync_us,coalesce,pair_us;} nmesh_model_t;
static const nmesh_model_t nmesh_model_default={150000u,0u,1000u,150u,2u,1800u,0u,1u,70u};
static nmesh_model_t nmesh_model={150000u,0u,1000u,150u,2u,1800u,0u,1u,70u};
/* The build the cache's thread runs now (one at a time: the build lock +0x30). Written by that thread; its state under the lock. */
typedef struct {int x,z,size;void *data;} nmesh_tile;
typedef struct {
    unsigned char *cache;uint64_t id,take,release,k,est_us,geoms,tiles_est,tiles,kept,skipped,merged,gather_us,prep_us,work_us,wait_us,stall_us,snap;
    double release_time;unsigned kind,members;int active,async,snapped,released,tiled;
    LARGE_INTEGER t0,gather_end;
    float lo[NMESH_MEMBERS][2],hi[NMESH_MEMBERS][2];   /* x, z of each merged box */
    nmesh_tile *tiles_held;unsigned nheld,held_cap;
} nmesh_build;
static nmesh_build nmesh_b;
/* 'agreed' release (native_gate_nav_mesh_release): the take of the build waiting for agreement (0 none; set inside its take's
 * join, cleared at the admission that agrees or at its release), this client's report (the take of the latest build that
 * arrived at its release wait here) and every slot's latest report. Under the lock. */
#define NMESH_AGREE_BYTES 4u
#define NMESH_AGREE_CAP 900u                /* ticks: a build not agreed by T + max(K, cap) is released there */
static int nmesh_agreed;                    /* set before arming */
static uint64_t nmesh_ag_take,nmesh_ready_take,nmesh_slot_ready[GATE_CLIENTS_MAX];
static uint8_t nmesh_slot_seen[GATE_CLIENTS_MAX];
static uint64_t nmesh_agreements,nmesh_agree_wait,nmesh_agree_max_wait,nmesh_agree_capped,nmesh_agree_unheard,nmesh_agree_admissions,
                nmesh_agree_reports,nmesh_agree_flushed;
static unsigned nmesh_agree_silent;
/* Test only (native_gate_nav_mesh_slow_ms with _slot): this client's background builds wait this long before their release
 * wait, as a slow PC's would (a hot join that arrives while a build is in flight; 'agreed' with one late client). Wall clock
 * only: what a build makes and when it is released are as before ('agreed': the others wait for this client's report). */
static volatile LONG nmesh_slow_ms;
static uint64_t nmesh_slowed;
static void nmesh_slow_down(void) {
    const LONG ms=InterlockedCompareExchange(&nmesh_slow_ms,0,0);
    if(ms>0 && nmesh_b.active && nmesh_b.async && nmesh_b.snapped && nmesh_b.k && !nmesh_b.released) {++nmesh_slowed;Sleep((DWORD)ms);}
}
static int nmesh_mode,nmesh_installed,nmesh_restored,nmesh_lock_ready;
static unsigned nmesh_done;
static unsigned char *nmesh_stubs;
static CRITICAL_SECTION nmesh_lock;
static HANDLE nmesh_open;                 /* manual reset; signaled = builds may run */
static int nmesh_closed,nmesh_busy_now,nmesh_held,nmesh_deferred,nmesh_joining,nmesh_gate,nmesh_tstate;
static uint64_t nmesh_held_id,nmesh_join_tick,nmesh_join_seq,nmesh_deferred_seq;   /* every join opens a new sequence */
static nmesh_busy_fn nmesh_held_busy;     /* the busy test the held build uses (X4's, or a test's) */
static double nmesh_time;                 /* the join's game time, the builder's TLS time inside it */
static LARGE_INTEGER nmesh_join_opened;   /* when the open join opened ('async': a build arriving late at its R stalled it this long) */
static uint64_t nmesh_join_ids[NMESH_JOIN_MAX];static uint8_t nmesh_join_kinds[NMESH_JOIN_MAX];static unsigned nmesh_join_count;
static int nmesh_win_on;static uint64_t nmesh_win_from,nmesh_win_until;   /* 'async': a hot join's window */
static nmesh_row nmesh_ring[NMESH_RING];
static volatile LONG64 nmesh_rows,nmesh_failures;
static uint64_t nmesh_generated,nmesh_regenerated,nmesh_join_builds,nmesh_free_builds,nmesh_waited,nmesh_deferrals,nmesh_held_deferred,
                nmesh_joins,nmesh_join_passes,nmesh_join_us,nmesh_max_join_us,nmesh_build_us,nmesh_max_build_us,nmesh_last_pending,
                nmesh_max_pending,nmesh_tls_set,nmesh_tls_inits,nmesh_tls_missing,nmesh_receipt_builds,nmesh_unkeyed,nmesh_gated,
                nmesh_pre_gate,nmesh_released,nmesh_gone;
static uint64_t nmesh_async_builds,nmesh_async_inline,nmesh_stalls,nmesh_stall_us,nmesh_max_stall_us,nmesh_gather_total_us,nmesh_max_gather_us,
                nmesh_merged,nmesh_merges,nmesh_tiles_swapped,nmesh_tiles_dropped,nmesh_tiles_skipped,nmesh_tiles_failed,nmesh_max_k,
                nmesh_flushed,nmesh_resets,nmesh_wait_us;
static uint64_t nmesh_receipt=0xcbf29ce484222325ull;
/* A build of an object X4 no longer has (the receipt leaves it out): the menu's world. A client that loads the session save
 * while its cache thread still holds IDs of the start menu's scene (asked for there, the objects torn down by the load) builds
 * them at its first joins as no-ops: X4's build finds no object by that ID. Another client, whose thread had come round
 * before the load, has none. Folded, they parted the receipt from tick 1 for the whole session while the world, the runtime
 * IDs and the census stayed equal (SWI test 3 Dec 2026, run 20261203-042207: client 2 built seven such IDs at ticks 0 and
 * 9, client 1 none; all 168 keyed builds equal). So at the join that closes a build, an ID with no object in X4's component
 * map (lockstep_join_world.h join_object, the lookup X4's own build makes) is counted (gone=) and left out of the fold and of
 * the hot join's terms. A build of an object that exists, keyed or not, folds as before: the world is the same on every
 * client at a join, so whether its object exists is too. NULL (tests, before arming): every build folds. */
typedef int (*nmesh_exists_fn)(uint64_t id);
static nmesh_exists_fn nmesh_exists;
static unsigned char *join_object(uint64_t runtime);   /* lockstep_join_world.h */
static int nmesh_exists_native(uint64_t id) {return join_object(id)!=NULL;}
/* Hot join (lockstep_join.h NMESH): every build term the receipt folded, sorted, each once (every client), and a joiner's
 * catch-up: the session's terms, each left out of the fold once at the joiner's joins up to nmesh_skip_until. A joiner's load
 * builds the helpers the session built long before (j1-141: the session's sixteen at ticks 1..3 and 366, the joiner's twelve
 * of them at 634), so its receipt started from the FNV basis and folded them; with the session's receipt adopted and those
 * builds left out it reads as the session's. A later build folds on both (j1-141: 176b36 at 1144 on both). */
static uint64_t *nmesh_known,*nmesh_skip;static unsigned char *nmesh_skip_used;
static uint32_t nmesh_nknown,nmesh_known_cap,nmesh_nskip;static uint64_t nmesh_skip_until,nmesh_skipped;
static const char *nmesh_stage="idle";
static unsigned char *nmesh_tls_native(void);
static nmesh_tls_fn nmesh_tls=nmesh_tls_native;   /* a test's own block */
/* X4's functions the hooks call (a test's own). */
static nmesh_gather_fn nmesh_gather_call;static nmesh_publish_fn nmesh_publish_call;static nmesh_tile_fn nmesh_tile_call;
static nmesh_post_fn nmesh_post_call;static nmesh_tile_ref_fn nmesh_tile_ref_call;static nmesh_tile_remove_fn nmesh_tile_remove_call;
static nmesh_tile_add_fn nmesh_tile_add_call;static nmesh_free_fn nmesh_free_call;static nmesh_delete_fn nmesh_delete_call;
static nmesh_hier_fn nmesh_hier_call;static nmesh_gtr_fn nmesh_gtr_call;static nmesh_part_pose_fn nmesh_part_pose_call;static nmesh_node_fn nmesh_node_call;
static volatile const unsigned char *nmesh_app_flags;
static void nmesh_calls_native(void) {
    nmesh_hier_call=(nmesh_hier_fn)(void *)(X4P(NMESH_HIER));nmesh_gtr_call=(nmesh_gtr_fn)(void *)(X4P(NMESH_GTR));
    nmesh_part_pose_call=(nmesh_part_pose_fn)(void *)(X4P(NMESH_PART_POSE));nmesh_node_call=(nmesh_node_fn)(void *)(X4P(NMESH_NODE));
    nmesh_gather_call=(nmesh_gather_fn)(void *)(X4P(NMESH_GATHER));nmesh_publish_call=(nmesh_publish_fn)(void *)(X4P(NMESH_PUBLISH));
    nmesh_tile_call=(nmesh_tile_fn)(void *)(X4P(NMESH_TILE));nmesh_post_call=(nmesh_post_fn)(void *)(X4P(NMESH_POST));
    nmesh_tile_ref_call=(nmesh_tile_ref_fn)(void *)(X4P(NMESH_TILE_REF));nmesh_tile_remove_call=(nmesh_tile_remove_fn)(void *)(X4P(NMESH_TILE_REMOVE));
    nmesh_tile_add_call=(nmesh_tile_add_fn)(void *)(X4P(NMESH_TILE_ADD));nmesh_free_call=(nmesh_free_fn)(void *)(X4P(NMESH_FREE));
    nmesh_delete_call=(nmesh_delete_fn)(void *)(X4P(NMESH_DELETE));nmesh_app_flags=X4P(NMESH_APP_FLAGS);
    nmesh_exists=nmesh_exists_native;
}
static int nmesh_gated_mode(void) {return nmesh_mode==NMESH_SYNC || nmesh_mode==NMESH_ASYNC;}
/* 'sim' poses: the gather hand-over (the cache's thread posts, the join's thread runs it) and what it counted. */
enum {NMESH_GQ_NONE,NMESH_GQ_PENDING,NMESH_GQ_RUNNING,NMESH_GQ_DONE};
typedef struct {void *object,*list,*bounds,*obstacles,*config;volatile LONG state;} nmesh_gq_t;
static int nmesh_pose_sim;                  /* native_gate_nav_mesh_pose 'sim' (set before arming) */
static nmesh_gq_t nmesh_gq;
static HANDLE nmesh_gq_wake,nmesh_gq_done;  /* auto reset: a gather posted; a gather done */
static volatile DWORD nmesh_gq_thread;      /* the join's thread while it runs a handed-over gather */
static DWORD nmesh_join_thread;             /* the thread of the last join (the gate's) */
static uint64_t nmesh_gathers,nmesh_gathers_native,nmesh_pose_links,nmesh_pose_parts,nmesh_pose_failed;
static __declspec(align(16)) float nmesh_pose_out[16];   /* site 10's answer (the gather reads it at once; one gather at a time) */
/* Watch (diagnostic): the request hook, the bounds hook, the rows. */
#define NMESH_REQ_STUB 0x400u               /* on the stubs page: jmp [rip] to the request entry */
#define NMESH_BOUNDS_STUB 0x420u            /* jmp [rip] to the bounds entry */
#define NMESH_REQ_RING 4096u
#define NMESH_GEOM_RING 16384u
#define NMESH_WATCH_OWNERS 512u             /* components noted per gather */
#define NMESH_WATCH_PARTS 2048u             /* geometries noted per gather */
#define NMESH_NAME 40u
typedef struct {uint64_t tick,owner,listener_id;float box[4];uint32_t thread,scope,site,listener_class,frames[8];} nmesh_req_row;
typedef struct {uint64_t take,id,owner,hash;uint32_t index,count,owner_class,kind,source,children,live_children;float pose_diff,link_diff;char name[NMESH_NAME];uint8_t gkind;} nmesh_geom_row;
enum {NMESH_SRC_NONE,NMESH_SRC_BANK,NMESH_SRC_OWN};   /* an animated part's stock pose: the published bank, the part's own +0xf0 */
static int nmesh_watch_on,nmesh_req_installed,nmesh_bounds_installed;
static unsigned char nmesh_req_patched[5],nmesh_bounds_patched[5];
static nmesh_req_row *nmesh_req_ring;static nmesh_geom_row *nmesh_geom_ring;
static volatile LONG64 nmesh_req_rows,nmesh_geom_rows;
/* Per gather (one at a time, on the thread that runs it): the owners in loop order with the entry count before each, and per
 * entry the animated part's notes. */
typedef struct {void *component;uint32_t start;float link_diff;} nmesh_owner_note;
typedef struct {uint8_t source;float diff;} nmesh_part_note;
static nmesh_owner_note nmesh_owners[NMESH_WATCH_OWNERS];static unsigned nmesh_nowners;
static nmesh_part_note nmesh_parts[NMESH_WATCH_PARTS];
static const unsigned char *nmesh_watch_list;   /* the gather's parts vector while it runs */
static volatile DWORD nmesh_watch_thread;        /* the thread running the noted gather */
#define NMESH_WATCH_JOIN 0xffffffffu             /* handed over: the join's thread takes the notes */
static int nmesh_fail(const char *why) {nmesh_stage=why;InterlockedIncrement64(&nmesh_failures);return 0;}
static uint64_t nmesh_fnv(uint64_t hash,uint64_t value) {for(unsigned i=0;i<8;i++) {hash^=(value>>(8*i))&0xffu;hash*=0x100000001b3ull;}return hash;}
static uint32_t nmesh_model_hash(void) {
    const uint32_t *f=&nmesh_model.base_us;uint64_t h=0xcbf29ce484222325ull;
    for(unsigned i=0;i<sizeof(nmesh_model)/sizeof(uint32_t);i++) h=nmesh_fnv(h,f[i]);
    if(nmesh_pose_sim) h=nmesh_fnv(h,0x65736f70u);   /* 'pose': the gather reads simulation poses */
    if(nmesh_agreed) h=nmesh_fnv(h,0x64726761u);     /* 'agrd': released when every client built it */
    return (uint32_t)(h^(h>>32));
}
/* 'base:geom:tile:safety:kmin:kmax:sync:coalesce[:pair]' (decimal; no pair: 0); 0 refused. */
static int nmesh_model_parse(const char *text,size_t length,nmesh_model_t *out) {
    uint32_t v[9];unsigned n=0;size_t i=0;
    if(!text || !length || length>180) return 0;
    while(i<length && n<9) {
        uint64_t x=0;size_t from=i;
        while(i<length && text[i]>='0' && text[i]<='9') {x=x*10u+(uint64_t)(text[i]-'0');if(x>0xffffffffull) return 0;i++;}
        if(i==from) return 0;
        v[n++]=(uint32_t)x;
        if(i<length) {if(text[i]!=':') return 0;i++;if(i==length) return 0;}
    }
    if((n!=8 && n!=9) || i!=length || v[3]<100u || v[3]>1000u || v[4]>v[5] || v[5]>100000u || v[7]>1u) return 0;
    out->base_us=v[0];out->geom_us=v[1];out->tile_us=v[2];out->safety_pct=v[3];out->kmin=v[4];out->kmax=v[5];out->sync_us=v[6];out->coalesce=v[7];
    out->pair_us=n==9?v[8]:0u;
    return 1;
}
static int64_t nmesh_term_find(const uint64_t *a,uint32_t n,uint64_t v) {
    uint32_t lo=0,hi=n;
    while(lo<hi) {uint32_t mid=lo+(hi-lo)/2u;if(a[mid]<v) lo=mid+1u;else hi=mid;}
    return lo<n && a[lo]==v?(int64_t)lo:-1;
}
static void nmesh_known_add(uint64_t term) {
    uint32_t lo=0,hi=nmesh_nknown;
    while(lo<hi) {uint32_t mid=lo+(hi-lo)/2u;if(nmesh_known[mid]<term) lo=mid+1u;else hi=mid;}
    if(lo<nmesh_nknown && nmesh_known[lo]==term) return;
    if(nmesh_nknown==nmesh_known_cap) {
        uint32_t cap=nmesh_known_cap?nmesh_known_cap*2u:64u;uint64_t *grown=realloc(nmesh_known,(size_t)cap*sizeof(*grown));
        if(!grown) return;
        nmesh_known=grown;nmesh_known_cap=cap;
    }
    memmove(nmesh_known+lo+1,nmesh_known+lo,(size_t)(nmesh_nknown-lo)*sizeof(*nmesh_known));nmesh_known[lo]=term;++nmesh_nknown;
}
static void nmesh_join_forget(void) {
    free(nmesh_known);free(nmesh_skip);free(nmesh_skip_used);nmesh_known=nmesh_skip=NULL;nmesh_skip_used=NULL;
    nmesh_nknown=nmesh_known_cap=nmesh_nskip=0;nmesh_skip_until=nmesh_skipped=0;
}
static uint64_t nmesh_us(LARGE_INTEGER from,LARGE_INTEGER to,LARGE_INTEGER frequency) {
    return frequency.QuadPart && to.QuadPart>=from.QuadPart?(uint64_t)((to.QuadPart-from.QuadPart)*1000000/frequency.QuadPart):0;
}
static uint64_t nmesh_us_since(LARGE_INTEGER from) {
    LARGE_INTEGER now,frequency;QueryPerformanceCounter(&now);QueryPerformanceFrequency(&frequency);return nmesh_us(from,now,frequency);
}
/* The builder thread's TLS block (slot 0), made on demand as X4's own code makes it. */
static unsigned char *nmesh_tls_native(void) {
    void **slots=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    if(!slots || !slots[0]) return NULL;
    unsigned char *block=slots[0];
    if(!block[0x10]) {((void(*)(void))(void *)(X4P(NMESH_TLS_INIT)))();++nmesh_tls_inits;}
    return block[0x10]?block:NULL;
}
/* IDs waiting in the four sets and the rebuild list (-1 unreadable). */
static int64_t nmesh_pending(const unsigned char *cache) {
    uint64_t total=0;
    for(unsigned i=0;i<5;i++) {uint64_t n=0;if(!cache || !read_local(cache+nmesh_count_offsets[i],&n,8)) return -1;total+=n;}
    return (int64_t)total;
}
/* ---- the builder thread's side ---- */
/* The cache's shutdown cleared its run flag: it waits for this thread, which must not wait for a join. */
static int nmesh_stopping(const unsigned char *cache) {return !cache || !*(volatile const unsigned char *)(cache+NMESH_RUN_FLAG);}
/* The world is torn down (0x9ec1d0 sets the flag first, then its cache clear takes the build lock a waiting build holds). */
static int nmesh_resetting(void) {return nmesh_app_flags && (*nmesh_app_flags&8u);}
/* Under the lock: let the thread go for good (the session cannot go on deterministically). */
static void nmesh_release_locked(void) {
    ++nmesh_released;nmesh_closed=0;nmesh_joining=0;if(nmesh_open) SetEvent(nmesh_open);nmesh_fail("shutdown");
}
/* Under the lock, gated modes only: the thread came round to its wait, or the load was requested before it did; from now
 * on it takes and builds only inside joins. A failed module stays open. */
static void nmesh_gate_close_locked(int how) {
    if(nmesh_gate!=NMESH_GATE_WAIT) return;
    nmesh_gate=how;
    if(!InterlockedCompareExchange64(&nmesh_failures,0,0) && !nmesh_joining) {nmesh_closed=1;if(nmesh_open) ResetEvent(nmesh_open);}
}
/* Under the lock: true while a take or build before the gate closed may run natively (the menu, before the load). */
static int nmesh_pre_gate_locked(void) {
    if(!nmesh_gated_mode() || nmesh_gate!=NMESH_GATE_WAIT) return 0;
    if(boot_mode && !boot_phase && !stats.issued) return 1;
    nmesh_gate_close_locked(NMESH_GATE_FORCED);return 0;
}
/* Under the lock: wait while the builds are closed, or until the cache shuts down; the counter counts a take or build
 * once however many joins it waits for. */
static void nmesh_wait_closed_locked(const unsigned char *cache,uint64_t *counter,int *counted) {
    while(nmesh_gated_mode() && nmesh_closed) {
        if(nmesh_stopping(cache)) {nmesh_release_locked();break;}
        if(!*counted) {++*counter;*counted=1;}
        LeaveCriticalSection(&nmesh_lock);WaitForSingleObject(nmesh_open,NMESH_POLL_MS);EnterCriticalSection(&nmesh_lock);
    }
}
/* 'async', under the lock: the join the build in flight is released at (a hot join's T releases what is in flight then). */
static uint64_t nmesh_release_eff_locked(void) {
    uint64_t r=nmesh_b.release;
    if(nmesh_win_on && nmesh_b.take<nmesh_win_from && r>nmesh_win_from) r=nmesh_win_from;
    return r;
}
/* 'async', under the lock: wait until the join the build is released at (or the builds are open for good, the module
 * failed, the cache shuts down, the world is torn down). 1 inside its join. */
static int nmesh_release_wait_locked(const unsigned char *cache) {
    nmesh_tstate=NS_RELEASE_WAIT;
    if(nmesh_b.snapped && nmesh_b.take>nmesh_ready_take) nmesh_ready_take=nmesh_b.take;   /* 'agreed': this client's report */
    LARGE_INTEGER w0;QueryPerformanceCounter(&w0);int in=0;
    if(nmesh_joining && nmesh_join_tick>=nmesh_release_eff_locked() && nmesh_b.k && nmesh_join_opened.QuadPart)
        nmesh_b.stall_us=nmesh_us_since(nmesh_join_opened);   /* its R is open already: that join waited for it */
    for(;;) {
        if(!nmesh_gated_mode() || InterlockedCompareExchange64(&nmesh_failures,0,0)) break;
        if(!nmesh_closed && !nmesh_joining) break;   /* open for good (a stop) */
        if(nmesh_stopping(cache)) {nmesh_release_locked();break;}
        if(nmesh_resetting()) {++nmesh_resets;nmesh_closed=0;nmesh_joining=0;if(nmesh_open) SetEvent(nmesh_open);nmesh_fail("reset");break;}
        if(nmesh_joining && nmesh_join_tick>=nmesh_release_eff_locked()) {in=1;break;}
        LeaveCriticalSection(&nmesh_lock);
        if(nmesh_joining) Sleep(1);else WaitForSingleObject(nmesh_open,NMESH_POLL_MS);   /* a join before R closes soon */
        EnterCriticalSection(&nmesh_lock);
    }
    const uint64_t waited=nmesh_us_since(w0);nmesh_b.wait_us+=waited;nmesh_wait_us+=waited;
    if(in && nmesh_b.take<nmesh_win_from && nmesh_b.release>nmesh_join_tick) ++nmesh_flushed;
    if(nmesh_ag_take && nmesh_ag_take==nmesh_b.take) {   /* 'agreed': released without an agreement (window, cap, escape) */
        nmesh_ag_take=0;
        if(in && nmesh_b.take<nmesh_win_from && nmesh_b.release>nmesh_join_tick) ++nmesh_agree_flushed;else if(in) ++nmesh_agree_capped;
        if(in && nmesh_join_tick>nmesh_b.take) nmesh_b.k=nmesh_join_tick-nmesh_b.take;   /* the row's k: when it was released */
    }
    nmesh_b.release_time=nmesh_time;nmesh_tstate=NS_RELEASING;
    return in;
}
/* The thread's wait on its semaphore (X4's call at 0x10878d9 through our pointer cell): its first arrival closes the
 * gate; after the wait it takes nothing while the builds are closed. 'async': inside a join it parks only when nothing is
 * signaled (the join counts a parked thread as done). */
static DWORD nmesh_wait_on(const unsigned char *cache,HANDLE semaphore,DWORD ms) {
    int park=0;
    if(nmesh_lock_ready) {
        EnterCriticalSection(&nmesh_lock);
        if(nmesh_gated_mode()) nmesh_gate_close_locked(NMESH_GATE_ARRIVED);
        park=nmesh_mode==NMESH_ASYNC;
        LeaveCriticalSection(&nmesh_lock);
    }
    DWORD result;
    if(park) {
        result=WaitForSingleObject(semaphore,0);
        if(result==WAIT_TIMEOUT) {
            EnterCriticalSection(&nmesh_lock);nmesh_tstate=NS_PARKED;LeaveCriticalSection(&nmesh_lock);
            result=WaitForSingleObject(semaphore,ms);
        }
    } else result=WaitForSingleObject(semaphore,ms);
    if(nmesh_lock_ready) {
        EnterCriticalSection(&nmesh_lock);
        if(result==WAIT_OBJECT_0) {
            int counted=0;nmesh_tstate=NS_TAKE_WAIT;
            if(!nmesh_pre_gate_locked()) nmesh_wait_closed_locked(cache,&nmesh_gated,&counted);
            nmesh_tstate=NS_RUN;
        } else if(!park) nmesh_tstate=NS_RUN;   /* a timed out wait comes straight back (X4 waits without a limit) */
        LeaveCriticalSection(&nmesh_lock);
    }
    return result;
}
static DWORD WINAPI nmesh_wait(HANDLE semaphore,DWORD ms) {
    return nmesh_wait_on(*(unsigned char *volatile *)(X4P(NMESH_CACHE)),semaphore,ms);
}
static uint64_t nmesh_original(unsigned kind,void *cache,uint64_t id,void *params,void *original) {
    return kind==NMESH_K_GENERATE?((nmesh_generate_fn)original)(cache,id):((nmesh_regenerate_fn)original)(cache,id,params);
}
/* A box of the rebuild list (half extents at +0, centre at +0x10: the rebuild reads x and z of both) as x, z bounds. */
static int nmesh_box(const unsigned char *box,float lo[2],float hi[2]) {
    float e[4],c[4];memcpy(e,box,16);memcpy(c,box+16,16);
    lo[0]=c[0]-e[0];hi[0]=c[0]+e[0];lo[1]=c[2]-e[2];hi[1]=c[2]+e[2];
    return isfinite(lo[0]) && isfinite(hi[0]) && isfinite(lo[1]) && isfinite(hi[1]) && lo[0]<=hi[0] && lo[1]<=hi[1];
}
/* 'async', a rebuild taken inside its join: every later list entry of the same ID merges into this one (its box the
 * union, written into the loop's copy the rebuild reads; the entries unlinked and freed as the unregister 0x1088050 does). */
static void nmesh_coalesce(unsigned char *cache,uint64_t id,unsigned char *params) {
    nmesh_b.members=0;
    if(!params || !nmesh_box(params,nmesh_b.lo[0],nmesh_b.hi[0])) return;
    nmesh_b.members=1;
    if(!nmesh_model.coalesce) return;
    CRITICAL_SECTION *lock=(CRITICAL_SECTION *)(void *)(cache+NMESH_LIST_LOCK);
    EnterCriticalSection(lock);
    unsigned char *head=*(unsigned char **)(cache+NMESH_LIST),*front=head?*(unsigned char **)head:NULL;
    float lo[2]={nmesh_b.lo[0][0],nmesh_b.lo[0][1]},hi[2]={nmesh_b.hi[0][0],nmesh_b.hi[0][1]};unsigned merged=0;
    if(front && front!=head && *(uint64_t *)(front+0x10)==id) {
        for(unsigned char *node=*(unsigned char **)front,*next;node && node!=head;node=next) {
            next=*(unsigned char **)node;
            if(*(uint64_t *)(node+0x10)!=id || nmesh_b.members>=NMESH_MEMBERS) continue;
            float l[2],h[2];
            if(!nmesh_box(node+0x20,l,h)) continue;
            const unsigned m=nmesh_b.members++;
            nmesh_b.lo[m][0]=l[0];nmesh_b.lo[m][1]=l[1];nmesh_b.hi[m][0]=h[0];nmesh_b.hi[m][1]=h[1];
            for(unsigned a=0;a<2;a++) {if(l[a]<lo[a]) lo[a]=l[a];if(h[a]>hi[a]) hi[a]=h[a];}
            unsigned char *prev=*(unsigned char **)(node+8);
            *(unsigned char **)prev=next;*(unsigned char **)(next+8)=prev;--*(uint64_t *)(cache+NMESH_LIST_SIZE);
            nmesh_delete_call(node,0x50);++merged;
        }
    }
    LeaveCriticalSection(lock);
    if(!merged) return;
    /* The union: a little wider than the boxes (the tiles near one of them are what is built, site 7). */
    float e[4],c[4];memcpy(e,params,16);memcpy(c,params+16,16);
    const float m0=(hi[0]-lo[0])*1e-6f+1e-3f,m1=(hi[1]-lo[1])*1e-6f+1e-3f;
    c[0]=(lo[0]+hi[0])*0.5f;e[0]=(hi[0]-lo[0])*0.5f+m0;c[2]=(lo[1]+hi[1])*0.5f;e[2]=(hi[1]-lo[1])*0.5f+m1;
    memcpy(params,e,16);memcpy(params+16,c,16);
    nmesh_b.merged=merged;nmesh_merged+=merged;++nmesh_merges;
}
/* What the gather copied, as a hash: of every part (0x90) x, y and z of its transform rows (+0x10..+0x50), its kind (+0x50),
 * x, y and z of its geometry's bounds (+0x60, +0x70) and the float +0x80; of the bounds (0x30) x, y and z of +0 and +0x10
 * and the float +0x20; of every obstacle (0x70) x, y and z of its first six vectors and the float +0x60. Left out: process
 * addresses (+0) and the lanes the gather does not write as floats (each vector's w; +0x84..+0x8c of a part, +0x24..+0x2c
 * of the bounds, +0x64..+0x6c of an obstacle: stack bytes and a word that is one value a process, 0x2a4 on one client and
 * 0x29c on the other in parts2, 27 Nov, where everything else of 5,096 entries of 48 builds was equal). Equal on every
 * client, or what a build reads differs between them. */
static uint64_t nmesh_snap_bytes(uint64_t h,const unsigned char *v,unsigned n) {for(unsigned i=0;i<n;i++) {h^=v[i];h*=0x100000001b3ull;}return h;}
static uint64_t nmesh_snap_xyz(uint64_t h,const unsigned char *v,unsigned vectors) {
    for(unsigned k=0;k<vectors;k++) h=nmesh_snap_bytes(h,v+16u*k,12u);   /* x, y, z; w is not written */
    return h;
}
static uint64_t nmesh_snap_hash(const unsigned char *list,const unsigned char *bounds,const unsigned char *obstacles) {
    uint64_t h=nmesh_snap_bytes(nmesh_snap_xyz(0xcbf29ce484222325ull,bounds,2),bounds+0x20,4u),begin=0,end=0;
    memcpy(&begin,list,8);memcpy(&end,list+8,8);
    for(uint64_t at=begin;at && end>=begin && at+0x90u<=end;at+=0x90u) {
        const unsigned char *e=(const unsigned char *)(uintptr_t)at;
        h=nmesh_snap_xyz(h,e+0x10,4);h=nmesh_snap_bytes(h,e+0x50,1u);h=nmesh_snap_xyz(h,e+0x60,2);h=nmesh_snap_bytes(h,e+0x80,4u);
    }
    if(obstacles) {
        memcpy(&begin,obstacles,8);memcpy(&end,obstacles+8,8);
        for(uint64_t at=begin;at && end>=begin && at+0x70u<=end;at+=0x70u) {
            const unsigned char *o=(const unsigned char *)(uintptr_t)at;
            h=nmesh_snap_bytes(nmesh_snap_xyz(h,o,6),o+0x60,4u);
        }
    }
    return h;
}
/* The tile grid of the gathered bounds (half extents +0, centre +0x10) at the config's tile size (+4, cells) and cell (+0xc). */
static uint64_t nmesh_mul_sat(uint64_t a,uint64_t b) {return a && b>UINT64_MAX/a?UINT64_MAX:a*b;}
static uint64_t nmesh_add_sat(uint64_t a,uint64_t b) {return a>UINT64_MAX-b?UINT64_MAX:a+b;}
static void nmesh_estimate(const unsigned char *list,const unsigned char *bounds,const unsigned char *config) {
    uint64_t begin=0,end=0;memcpy(&begin,list,8);memcpy(&end,list+8,8);
    nmesh_b.geoms=end>=begin?(end-begin)/0x90u:0;
    float e[4];int ts=0;float cs=0;memcpy(e,bounds,16);memcpy(&ts,config+4,4);memcpy(&cs,config+0xc,4);
    uint64_t tx=0,tz=0;
    if(ts>0 && cs>0 && isfinite(e[0]) && isfinite(e[2]) && e[0]>=0 && e[2]>=0) {
        const float w=2.0f*e[0]/cs+0.5f,d=2.0f*e[2]/cs+0.5f;
        if(w<1e8f && d<1e8f) {tx=((uint64_t)w+(uint64_t)ts-1u)/(uint64_t)ts;tz=((uint64_t)d+(uint64_t)ts-1u)/(uint64_t)ts;}
    }
    uint64_t tiles=tx*tz;
    if(nmesh_b.kind==NMESH_K_REGENERATE && nmesh_b.members && ts>0 && cs>0) {
        const float tw=(float)ts*cs;uint64_t sum=0;
        for(unsigned m=0;m<nmesh_b.members;m++) {
            const float fx=(nmesh_b.hi[m][0]-nmesh_b.lo[m][0])/tw,fz=(nmesh_b.hi[m][1]-nmesh_b.lo[m][1])/tw;
            uint64_t nx=fx<1e6f?(uint64_t)fx+2u:tx,nz=fz<1e6f?(uint64_t)fz+2u:tz;
            if(tx && nx>tx) nx=tx;
            if(tz && nz>tz) nz=tz;
            sum+=nx*nz;
        }
        if(sum<tiles || !tiles) tiles=sum;
    }
    nmesh_b.tiles_est=tiles;
    /* Saturating: a tile or part count from a broken object makes a long K (kmax), never a wrapped short one. */
    const uint64_t g=nmesh_b.geoms,m=nmesh_model.pair_us;
    uint64_t est=nmesh_add_sat(nmesh_model.base_us,nmesh_mul_sat(nmesh_model.geom_us,g));
    est=nmesh_add_sat(est,nmesh_mul_sat(nmesh_model.tile_us,tiles));
    nmesh_b.est_us=nmesh_add_sat(est,nmesh_mul_sat(nmesh_mul_sat(m,tiles),g));
}
/* 'async', under the lock: the build's K from its snapshot. */
static uint64_t nmesh_k_locked(void) {
    if(nmesh_win_on && nmesh_b.take>=nmesh_win_from && nmesh_b.take<=nmesh_win_until) return 0;
    if(nmesh_b.est_us<=nmesh_model.sync_us) return 0;
    const uint64_t tick_us=gate_tick_hz?1000000u/gate_tick_hz:16667u;
    const uint64_t scaled=nmesh_mul_sat(nmesh_b.est_us,nmesh_model.safety_pct)/100u;
    uint64_t k=scaled/tick_us+(scaled%tick_us?1u:0u);
    if(k<nmesh_model.kmin) k=nmesh_model.kmin;
    if(k>nmesh_model.kmax) k=nmesh_model.kmax;
    return k;
}
/* ---- 'sim' poses: the gather on the join's thread ---- */
/* Sites 9 and 10 answer with simulation poses only inside a handed-over gather, on the join's thread. */
static int nmesh_pose_here(void) {return nmesh_pose_sim && nmesh_gq_thread && nmesh_gq_thread==GetCurrentThreadId();}
static float nmesh_max_diff(const float *a,const float *b,unsigned n) {
    float m=0;for(unsigned i=0;i<n;i++) {const float d=fabsf(a[i]-b[i]);if(!(d<=m)) m=d;}   /* a NaN counts as the largest */
    return m;
}
/* The cache's thread, site 3/4: a build taken inside the open join gives its gather to the join's thread and waits for it.
 * 0: run it here (not gated, no join, 'stock', the join gone: a stop). */
static int nmesh_gather_delegate(void *object,void *list,void *bounds,void *obstacles,void *config) {
    if(!nmesh_pose_sim || !nmesh_lock_ready || !nmesh_gq_wake || !nmesh_gq_done) return 0;
    EnterCriticalSection(&nmesh_lock);
    const int ok=nmesh_b.active && nmesh_gated_mode() && nmesh_joining && nmesh_b.take==nmesh_join_tick &&
                 !InterlockedCompareExchange64(&nmesh_failures,0,0) && nmesh_gq.state==NMESH_GQ_NONE;
    if(ok) {nmesh_gq.object=object;nmesh_gq.list=list;nmesh_gq.bounds=bounds;nmesh_gq.obstacles=obstacles;nmesh_gq.config=config;
            InterlockedExchange(&nmesh_gq.state,NMESH_GQ_PENDING);}
    LeaveCriticalSection(&nmesh_lock);
    if(!ok) return 0;
    SetEvent(nmesh_gq_wake);
    for(;;) {
        if(WaitForSingleObject(nmesh_gq_done,NMESH_POLL_MS)==WAIT_OBJECT_0 && nmesh_gq.state==NMESH_GQ_DONE) break;
        /* Not taken and the join is gone or failed (a stop opened the builds): take it back and run it here. */
        EnterCriticalSection(&nmesh_lock);
        const int back=(!nmesh_joining || InterlockedCompareExchange64(&nmesh_failures,0,0) || nmesh_stopping(nmesh_b.cache)) &&
                       InterlockedCompareExchange(&nmesh_gq.state,NMESH_GQ_NONE,NMESH_GQ_PENDING)==NMESH_GQ_PENDING;
        LeaveCriticalSection(&nmesh_lock);
        if(back) return 0;
    }
    InterlockedExchange(&nmesh_gq.state,NMESH_GQ_NONE);
    return 1;
}
/* The join's thread, every pass of its wait: runs a posted gather (X4's, with sites 9 and 10 answering simulation poses). */
static int nmesh_gq_serve(void) {
    if(!nmesh_gq_done || InterlockedCompareExchange(&nmesh_gq.state,NMESH_GQ_RUNNING,NMESH_GQ_PENDING)!=NMESH_GQ_PENDING) return 0;
    nmesh_gq_thread=GetCurrentThreadId();
    if(nmesh_watch_thread==NMESH_WATCH_JOIN) nmesh_watch_thread=GetCurrentThreadId();
    nmesh_gather_call(nmesh_gq.object,nmesh_gq.list,nmesh_gq.bounds,nmesh_gq.obstacles,nmesh_gq.config);
    nmesh_gq_thread=0;++nmesh_gathers;
    InterlockedExchange(&nmesh_gq.state,NMESH_GQ_DONE);SetEvent(nmesh_gq_done);
    return 1;
}
/* The watch's notes of the running gather. */
static uint32_t nmesh_watch_count(void) {
    const unsigned char *l=nmesh_watch_list;uint64_t begin=0,end=0;
    if(!l || !read_local(l,&begin,8) || !read_local(l+8,&end,8) || end<begin) return 0;
    return (uint32_t)((end-begin)/0x90u);
}
static int nmesh_watch_here(void) {return nmesh_watch_on && nmesh_watch_thread && nmesh_watch_thread==GetCurrentThreadId();}
/* Site 9: a component's transform to the object. */
static void *nmesh_hier(void *component,float *out,void *space,uint64_t flag) {
    const int watch=nmesh_watch_here();
    if(!nmesh_pose_here() || (flag&0xff) || !out) {
        void *r=nmesh_hier_call(component,out,space,flag);
        if(watch && nmesh_nowners) nmesh_owners[nmesh_nowners-1].link_diff=-1.0f;   /* stock (no comparison) */
        return r;
    }
    __declspec(align(16)) float stock[16];
    if(watch) {memcpy(stock,out,sizeof(stock));nmesh_hier_call(component,stock,space,flag);}
    nmesh_gtr_call(component,out,nmesh_time,space,0);
    ++nmesh_pose_links;
    if(watch && nmesh_nowners) nmesh_owners[nmesh_nowners-1].link_diff=nmesh_max_diff(stock,out,16);
    return out;
}
/* Site 10: an animated component's part, in the component's frame (published layout: three axis rows, then the translation). */
static float *nmesh_part_pose(void *component,unsigned char *part) {
    const int watch=nmesh_watch_here();const uint32_t at=watch?nmesh_watch_count():0;
    if(!nmesh_pose_here()) {
        float *r=nmesh_part_pose_call(component,part);
        if(watch && at<NMESH_WATCH_PARTS) {nmesh_parts[at].source=(unsigned char*)r==part+0xf0?NMESH_SRC_OWN:NMESH_SRC_BANK;nmesh_parts[at].diff=-1.0f;}
        return r;
    }
    __declspec(align(16)) float node[16];
    if(!nmesh_node_call(component,node,part,nmesh_time,1,1,NULL)) {++nmesh_pose_failed;return nmesh_part_pose_call(component,part);}
    memcpy(nmesh_pose_out,node+4,12*sizeof(float));memcpy(nmesh_pose_out+12,node,4*sizeof(float));
    ++nmesh_pose_parts;
    if(watch && at<NMESH_WATCH_PARTS) {
        const float *stock=nmesh_part_pose_call(component,part);
        nmesh_parts[at].source=(const unsigned char*)stock==part+0xf0?NMESH_SRC_OWN:NMESH_SRC_BANK;
        nmesh_parts[at].diff=stock?nmesh_max_diff(stock,nmesh_pose_out,16):-1.0f;
    }
    return nmesh_pose_out;
}
/* Live children of a component (its two child containers +0xa0/+0xa8, each {.., blocks begin +0x08, end +0x10, .., count +0x20}
 * with a block {vector begin, end, ..} every 0x20: the walk X4's attention pass 0x3d5880 makes through 0x314fa0), for the
 * watch's comparison with the cached list. -1 unreadable. */
static int nmesh_live_children(const unsigned char *component) {
    int n=0;
    for(unsigned b=0;b<2;b++) {
        unsigned char *blocks=NULL;
        if(!read_local(component+(b?0xa8:0xa0),&blocks,8)) return -1;
        if(!blocks) continue;
        uint64_t first=0,last=0;uint32_t count=0;
        if(!read_local(blocks+0x20,&count,4)) return -1;
        if(!count) continue;
        if(!read_local(blocks+8,&first,8) || !read_local(blocks+0x10,&last,8) || last<first || last-first>0x100000) return -1;
        for(uint64_t at=first;at<last;at+=0x20) {
            uint64_t vb=0,ve=0;
            if(!read_local((const void*)(uintptr_t)at,&vb,8) || !read_local((const void*)(uintptr_t)(at+8),&ve,8) || ve<vb || ve-vb>0x100000) return -1;
            for(uint64_t e=vb;e<ve;e+=8) {uint64_t c=0;if(read_local((const void*)(uintptr_t)e,&c,8) && c) ++n;}
        }
    }
    return n;
}
/* The watch's bounds hook (site 0x1088bf6, through its stub): the gather's loop takes its next component. */
static void nmesh_bounds_note(void *component) {
    if(!nmesh_watch_here() || nmesh_nowners>=NMESH_WATCH_OWNERS) return;
    nmesh_owners[nmesh_nowners].component=component;nmesh_owners[nmesh_nowners].start=nmesh_watch_count();
    nmesh_owners[nmesh_nowners].link_diff=-2.0f;   /* no link (the object itself, or over 500 m) */
    ++nmesh_nowners;
}
/* After a noted gather: a NAV_MESH_GEOM_ROW per geometry (owner by the bounds notes, kind, name, transform, the part notes). */
static void nmesh_watch_rows(const unsigned char *list) {
    uint64_t begin=0,end=0;
    if(!nmesh_geom_ring || !list || !read_local(list,&begin,8) || !read_local(list+8,&end,8) || end<begin) return;
    const uint32_t count=(uint32_t)((end-begin)/0x90u);unsigned owner=0;
    for(uint32_t i=0;i<count;i++) {
        const unsigned char *e=(const unsigned char *)(uintptr_t)(begin+0x90u*i);
        while(owner+1<nmesh_nowners && nmesh_owners[owner+1].start<=i) ++owner;
        nmesh_geom_row r;memset(&r,0,sizeof(r));
        r.take=nmesh_b.take;r.id=nmesh_b.id;r.gkind=(uint8_t)nmesh_b.kind;r.index=i;r.count=count;r.source=NMESH_SRC_NONE;r.pose_diff=-1.0f;r.link_diff=-2.0f;
        if(owner<nmesh_nowners) {
            const unsigned char *c=nmesh_owners[owner].component;uintptr_t vt=0;
            if(c) {read_local(c+8,&r.owner,8);if(read_local(c,&vt,8) && vt>=(uintptr_t)image && vt<(uintptr_t)X4P(0x6fa9000u)) r.owner_class=(uint32_t)(X4R(vt));}
            r.link_diff=nmesh_owners[owner].link_diff;
            if(c) {
                unsigned idx=0;read_local(X4P(0x38f4eb4u),&idx,4);   /* g_ComponentViewCacheIndex: the bank the gather walked */
                uint64_t cb=0,ce=0;
                if(idx<2 && read_local(c+0xf0+idx*0x80u,&cb,8) && read_local(c+0xf8+idx*0x80u,&ce,8) && ce>=cb) r.children=(uint32_t)((ce-cb)/8u);
                const int live=nmesh_live_children(c);r.live_children=live<0?0xffffffffu:(uint32_t)live;
            }
        }
        if(i<NMESH_WATCH_PARTS && nmesh_parts[i].source) {r.source=nmesh_parts[i].source;r.pose_diff=nmesh_parts[i].diff;}
        uint8_t k=0;read_local(e+0x50,&k,1);r.kind=k;
        uint64_t h=0xcbf29ce484222325ull;unsigned char m[0x40];
        if(read_local(e+0x10,m,0x40)) for(unsigned row=0;row<4;row++) h=nmesh_snap_bytes(h,m+16u*row,12u);
        r.hash=h;
        const unsigned char *geometry=NULL;
        if(read_local(e,&geometry,8) && geometry) {
            uint64_t size=0,cap=0;const unsigned char *text=geometry+0xb8;
            if(read_local(geometry+0xc8,&size,8) && read_local(geometry+0xd0,&cap,8)) {
                if(cap>0xf) read_local(geometry+0xb8,&text,8);
                size_t n=size<NMESH_NAME-1?(size_t)size:NMESH_NAME-1;
                if(n && read_local(text,r.name,n)) r.name[n]=0;else r.name[0]=0;
                for(size_t j=0;j<n;j++) if(r.name[j]<=' ' || r.name[j]>'~') r.name[j]='_';
            }
        }
        LONG64 at=InterlockedIncrement64(&nmesh_geom_rows)-1;nmesh_geom_ring[(uint64_t)at%NMESH_GEOM_RING]=r;
    }
}
/* Site 3/4: the gather. In 'async' the build is past its snapshot when it returns: the rest runs in the background. */
static void nmesh_gather(void *object,void *list,void *bounds,void *obstacles,void *config) {
    LARGE_INTEGER g0;QueryPerformanceCounter(&g0);
    const int watch=nmesh_watch_on && nmesh_lock_ready && nmesh_b.active && nmesh_geom_ring;
    if(watch) {nmesh_nowners=0;memset(nmesh_parts,0,sizeof(nmesh_parts));nmesh_watch_list=list;}
    if(nmesh_pose_sim && nmesh_lock_ready && nmesh_b.active) {
        if(watch) nmesh_watch_thread=NMESH_WATCH_JOIN;   /* the join's thread notes it (nmesh_gq_serve puts its own ID) */
        if(!nmesh_gather_delegate(object,list,bounds,obstacles,config)) {
            ++nmesh_gathers_native;if(watch) nmesh_watch_thread=GetCurrentThreadId();
            nmesh_gather_call(object,list,bounds,obstacles,config);
        }
    } else {
        if(watch) nmesh_watch_thread=GetCurrentThreadId();
        nmesh_gather_call(object,list,bounds,obstacles,config);
    }
    if(watch) {nmesh_watch_thread=0;nmesh_watch_rows(list);nmesh_watch_list=NULL;}
    if(!nmesh_lock_ready || !nmesh_b.active) return;
    nmesh_b.gather_us=nmesh_us_since(g0);QueryPerformanceCounter(&nmesh_b.gather_end);
    if(list && bounds && config) {nmesh_estimate(list,bounds,config);nmesh_b.snap=nmesh_snap_hash(list,bounds,obstacles);}
    EnterCriticalSection(&nmesh_lock);
    nmesh_gather_total_us+=nmesh_b.gather_us;if(nmesh_b.gather_us>nmesh_max_gather_us) nmesh_max_gather_us=nmesh_b.gather_us;
    if(nmesh_b.async && nmesh_tstate==NS_SNAPSHOT) {
        nmesh_b.k=nmesh_k_locked();nmesh_b.release=nmesh_b.take+nmesh_b.k;nmesh_b.snapped=1;
        if(nmesh_b.k>nmesh_max_k) nmesh_max_k=nmesh_b.k;
        /* 'agreed': released at the admission every playing client reported it done, at the latest at the cap. */
        if(nmesh_agreed && nmesh_b.k) {nmesh_b.release=nmesh_b.take+(nmesh_b.k>NMESH_AGREE_CAP?nmesh_b.k:NMESH_AGREE_CAP);nmesh_ag_take=nmesh_b.take;}
        if(!nmesh_b.k) ++nmesh_async_inline;
        nmesh_tstate=NS_BACKGROUND;
    }
    LeaveCriticalSection(&nmesh_lock);
}
/* 'async', a rebuild with merged boxes: only the tiles near one of the boxes (the tile's bounds rcConfig +0x18/+0x24, its
 * size +8 cells of +0x10; a tile's width around each box), a superset of what each box's own rebuild builds. */
static int nmesh_tile_wanted(const unsigned char *rc) {
    if(nmesh_b.members<=1 || !rc) return 1;
    float bmin[3],bmax[3],cs=0;int ts=0;memcpy(bmin,rc+0x18,12);memcpy(bmax,rc+0x24,12);memcpy(&ts,rc+8,4);memcpy(&cs,rc+0x10,4);
    const float tw=(float)ts*cs;
    if(!(tw>0) || !isfinite(tw)) return 1;
    for(unsigned m=0;m<nmesh_b.members;m++)
        if(bmax[0]>=nmesh_b.lo[m][0]-tw && bmin[0]<=nmesh_b.hi[m][0]+tw && bmax[2]>=nmesh_b.lo[m][1]-tw && bmin[2]<=nmesh_b.hi[m][1]+tw) return 1;
    return 0;
}
static void *nmesh_tile_common(int x,int z,void *a3,int *size,void *parts,void *rc,void *a7,void *a8,void *a9,int rebuild) {
    if(!nmesh_b.active) return nmesh_tile_call(x,z,a3,size,parts,rc,a7,a8,a9);
    if(!nmesh_b.tiled) {nmesh_b.tiled=1;if(nmesh_b.gather_end.QuadPart) nmesh_b.prep_us=nmesh_us_since(nmesh_b.gather_end);}
    if(rebuild && nmesh_b.async && !nmesh_tile_wanted(rc)) {++nmesh_b.skipped;return NULL;}
    void *data=nmesh_tile_call(x,z,a3,size,parts,rc,a7,a8,a9);
    ++nmesh_b.tiles;
    if(!rebuild || !nmesh_b.async || !data || !nmesh_b.snapped) return data;
    /* Held until the release: the rebuild sees no tile and swaps nothing. */
    if(nmesh_b.nheld==nmesh_b.held_cap) {
        unsigned cap=nmesh_b.held_cap?nmesh_b.held_cap*2u:64u;nmesh_tile *grown=realloc(nmesh_b.tiles_held,(size_t)cap*sizeof(*grown));
        if(!grown) {nmesh_fail("tiles");return data;}   /* swapped now; the module stops at the next tick */
        nmesh_b.tiles_held=grown;nmesh_b.held_cap=cap;
    }
    nmesh_b.tiles_held[nmesh_b.nheld++]=(nmesh_tile){x,z,size?*size:0,data};++nmesh_b.kept;
    return NULL;
}
static void *nmesh_tile_generate(int x,int z,void *a3,int *size,void *parts,void *rc,void *a7,void *a8,void *a9) {
    return nmesh_tile_common(x,z,a3,size,parts,rc,a7,a8,a9,0);
}
static void *nmesh_tile_rebuild(int x,int z,void *a3,int *size,void *parts,void *rc,void *a7,void *a8,void *a9) {
    return nmesh_tile_common(x,z,a3,size,parts,rc,a7,a8,a9,1);
}
/* The ID's record in the published map (under its lock, as the rebuild finds it). */
static unsigned char *nmesh_map_find(unsigned char *cache,uint64_t id) {
    CRITICAL_SECTION *lock=(CRITICAL_SECTION *)(void *)(cache+NMESH_MAP_LOCK);
    EnterCriticalSection(lock);
    unsigned char *head=cache+NMESH_MAP,*node=*(unsigned char **)(head+8),*best=head,*record=NULL;
    while(node) {if(*(uint64_t *)(node+0x20)<id) node=*(unsigned char **)(node+0x10);else {best=node;node=*(unsigned char **)(node+8);}}
    if(best!=head && *(uint64_t *)(best+0x20)<=id) record=*(unsigned char **)(best+0x28);
    LeaveCriticalSection(lock);
    return record;
}
/* At the release: the held tiles into the navmesh the map holds now, in X4's order and calls, under the record's lock. */
static void nmesh_swap_held(void) {
    if(!nmesh_b.nheld) return;
    unsigned char *record=nmesh_b.cache?nmesh_map_find(nmesh_b.cache,nmesh_b.id):NULL;void *navmesh=record?*(void **)record:NULL;
    if(navmesh) {
        CRITICAL_SECTION *lock=(CRITICAL_SECTION *)(void *)(record+NMESH_RECORD_LOCK);
        EnterCriticalSection(lock);
        for(unsigned i=0;i<nmesh_b.nheld;i++) {
            const nmesh_tile *t=&nmesh_b.tiles_held[i];
            nmesh_tile_remove_call(navmesh,nmesh_tile_ref_call(navmesh,t->x,t->z));
            if(nmesh_tile_add_call(navmesh,t->data,t->size)&0x80000000u) {nmesh_free_call(t->data);++nmesh_tiles_failed;}
            else ++nmesh_tiles_swapped;
        }
        LeaveCriticalSection(lock);
    } else {for(unsigned i=0;i<nmesh_b.nheld;i++) nmesh_free_call(nmesh_b.tiles_held[i].data);nmesh_tiles_dropped+=nmesh_b.nheld;}
    nmesh_b.nheld=0;
}
static void nmesh_tls_time(double time) {unsigned char *tls=nmesh_tls?nmesh_tls():NULL;if(tls) memcpy(tls+NMESH_TLS_TIME,&time,8);}
static void nmesh_mark_ready(void) {if(!nmesh_b.work_us && nmesh_b.t0.QuadPart) nmesh_b.work_us=nmesh_us_since(nmesh_b.t0);}
/* Site 5: the generate's publish, at its release in 'async' (the record's time and the event's are the release's). */
static uint64_t nmesh_publish(void *cache,uint64_t id,void *record) {
    if(!nmesh_lock_ready) return nmesh_publish_call(cache,id,record);
    nmesh_slow_down();
    EnterCriticalSection(&nmesh_lock);
    const int gate=nmesh_b.active && nmesh_b.async && nmesh_b.snapped && !nmesh_b.released;int in=0;double time=0;
    if(gate) {nmesh_mark_ready();in=nmesh_release_wait_locked(cache);time=nmesh_time;}
    LeaveCriticalSection(&nmesh_lock);
    if(in) {if(record) memcpy((unsigned char *)record+NMESH_RECORD_TIME,&time,8);nmesh_tls_time(time);}
    uint64_t r=nmesh_publish_call(cache,id,record);
    if(gate) {EnterCriticalSection(&nmesh_lock);nmesh_b.released=1;LeaveCriticalSection(&nmesh_lock);}
    return r;
}
/* Site 8: the rebuild's event, at its release in 'async': first the held tiles, then the event at the release's time. */
static uint64_t nmesh_post(void *object,void *event,double time) {
    if(!nmesh_lock_ready) return nmesh_post_call(object,event,time);
    if(nmesh_b.kind==NMESH_K_REGENERATE) nmesh_slow_down();
    EnterCriticalSection(&nmesh_lock);
    const int gate=nmesh_b.active && nmesh_b.async && nmesh_b.snapped && !nmesh_b.released && nmesh_b.kind==NMESH_K_REGENERATE;int in=0;double at=0;
    if(gate) {nmesh_mark_ready();in=nmesh_release_wait_locked(nmesh_b.cache);at=nmesh_time;}
    LeaveCriticalSection(&nmesh_lock);
    if(gate) nmesh_swap_held();
    if(in) {time=at;nmesh_tls_time(at);}
    uint64_t r=nmesh_post_call(object,event,time);
    if(gate) {EnterCriticalSection(&nmesh_lock);nmesh_b.released=1;LeaveCriticalSection(&nmesh_lock);}
    return r;
}
static uint64_t nmesh_run(unsigned kind,void *cache,uint64_t id,void *params,void *original,nmesh_busy_fn busy) {
    if(!nmesh_lock_ready) return nmesh_original(kind,cache,id,params,original);
    EnterCriticalSection(&nmesh_lock);
    if(nmesh_pre_gate_locked()) {++nmesh_pre_gate;LeaveCriticalSection(&nmesh_lock);return nmesh_original(kind,cache,id,params,original);}
    nmesh_held=1;nmesh_held_id=id;nmesh_held_busy=busy;nmesh_deferred=0;nmesh_tstate=NS_BUILD_WAIT;
    int waited=0;
    for(;;) {
        nmesh_wait_closed_locked(cache,&nmesh_waited,&waited);
        /* Open (a join, or for good): an ID in the busy sets would Sleep(10) inside X4's build until a UniverseFrameUpdate
         * clears it; gated, it waits for a later join instead (the join does not wait for it). */
        if(!nmesh_gated_mode() || !busy || !nmesh_joining || !busy(cache,id)) break;
        uint64_t seq=nmesh_join_seq;nmesh_deferred=1;nmesh_deferred_seq=seq;++nmesh_deferrals;nmesh_tstate=NS_DEFERRED;
        /* until this join closes or the next one opens (that one tries again: a deferral counts only in its own join) or
         * the builds are opened for good (stop, failure) */
        while(nmesh_gated_mode() && !nmesh_closed && nmesh_joining && nmesh_join_seq==seq) {
            LeaveCriticalSection(&nmesh_lock);Sleep(1);EnterCriticalSection(&nmesh_lock);
        }
        nmesh_deferred=0;nmesh_tstate=NS_BUILD_WAIT;
    }
    int joined=nmesh_gated_mode() && nmesh_joining;double time=nmesh_time;
    uint64_t tick=joined?nmesh_join_tick:*(volatile uint64_t*)&stats.issued;
    nmesh_busy_now=1;
    free(nmesh_b.tiles_held);memset(&nmesh_b,0,sizeof(nmesh_b));
    nmesh_b.active=1;nmesh_b.cache=cache;nmesh_b.id=id;nmesh_b.kind=kind;nmesh_b.take=nmesh_b.release=tick;
    nmesh_b.async=nmesh_mode==NMESH_ASYNC && joined;QueryPerformanceCounter(&nmesh_b.t0);
    nmesh_tstate=nmesh_b.async?NS_SNAPSHOT:NS_RUN;
    if(nmesh_b.async) ++nmesh_async_builds;
    LeaveCriticalSection(&nmesh_lock);
    /* The rebuild's boxes (and 'async': the merge), inside the take's join. */
    if(kind==NMESH_K_REGENERATE && params) {
        if(nmesh_b.async) nmesh_coalesce(cache,id,params);
        else if(nmesh_box(params,nmesh_b.lo[0],nmesh_b.hi[0])) nmesh_b.members=1;
    }
    unsigned char *tls=nmesh_tls?nmesh_tls():NULL;double saved=0,seen=0;
    if(tls) memcpy(&saved,tls+NMESH_TLS_TIME,8);
    if(joined && tls) memcpy(tls+NMESH_TLS_TIME,&time,8);
    if(tls) memcpy(&seen,tls+NMESH_TLS_TIME,8);
    uint64_t result=nmesh_original(kind,cache,id,params,original);
    EnterCriticalSection(&nmesh_lock);
    nmesh_mark_ready();
    /* 'async': past its snapshot without a publish or an event (an error, a world torn down): returns at its release. */
    if(nmesh_b.async && nmesh_b.snapped && !nmesh_b.released) {nmesh_release_wait_locked(cache);nmesh_b.released=1;}
    /* Tiles held without an event (never: the rebuild posts after its tile loop) are dropped: X4's build lock is free now and
     * a world reset may be clearing the records. */
    if(nmesh_b.nheld) {for(unsigned i=0;i<nmesh_b.nheld;i++) nmesh_free_call(nmesh_b.tiles_held[i].data);nmesh_tiles_dropped+=nmesh_b.nheld;nmesh_b.nheld=0;}
    const int released_in=nmesh_b.async && nmesh_gated_mode() && nmesh_joining;   /* the release's join (or its take's) */
    if(nmesh_b.async) {
        if(released_in) {tick=nmesh_join_tick;memcpy(&seen,&nmesh_b.release_time,8);if(!nmesh_b.snapped) memcpy(&seen,&time,8);}
        else joined=0;
    }
    nmesh_busy_now=0;nmesh_held=0;nmesh_deferred=0;
    if(kind==NMESH_K_GENERATE) ++nmesh_generated;else ++nmesh_regenerated;
    const uint64_t us=nmesh_b.work_us;
    nmesh_build_us+=us;if(us>nmesh_max_build_us) nmesh_max_build_us=us;
    if(joined) {
        ++nmesh_join_builds;if(tls) ++nmesh_tls_set;else ++nmesh_tls_missing;
        if(nmesh_join_count>=NMESH_JOIN_MAX) nmesh_fail("join_full");
        else {nmesh_join_ids[nmesh_join_count]=id;nmesh_join_kinds[nmesh_join_count++]=(uint8_t)kind;}
    } else ++nmesh_free_builds;
    uint64_t bits;memcpy(&bits,&seen,8);
    LONG64 at=InterlockedIncrement64(&nmesh_rows)-1;
    nmesh_ring[(uint64_t)at%NMESH_RING]=(nmesh_row){tick,id,us,tls?bits:0,nmesh_b.take,nmesh_b.gather_us,nmesh_b.prep_us,nmesh_b.wait_us,nmesh_b.stall_us,
        nmesh_b.tiles,nmesh_b.kept,nmesh_b.skipped,nmesh_b.geoms,nmesh_b.est_us,nmesh_b.k,nmesh_b.merged,nmesh_b.snap,(uint8_t)kind,(uint8_t)joined,(uint8_t)nmesh_b.async};
    nmesh_b.active=0;nmesh_tstate=NS_RUN;
    LeaveCriticalSection(&nmesh_lock);
    if(tls) memcpy(tls+NMESH_TLS_TIME,&saved,8);
    return result;
}
static uint64_t nmesh_generate(void *cache,uint64_t id) {
    return nmesh_run(NMESH_K_GENERATE,cache,id,NULL,(void *)(X4P(NMESH_GENERATE)),(nmesh_busy_fn)(void *)(X4P(NMESH_BUSY)));
}
static uint64_t nmesh_regenerate(void *cache,uint64_t id,void *params) {
    return nmesh_run(NMESH_K_REGENERATE,cache,id,params,(void *)(X4P(NMESH_REGENERATE)),(nmesh_busy_fn)(void *)(X4P(NMESH_BUSY)));
}
/* ---- 'agreed' release: the reports and the agreement ---- */
/* This client's 'navmesh' section: 8 hex (u32 little endian, the take it built), 0 while no build waits for agreement or this
 * client's is not done. Local (the proposal). */
static int nmesh_report_text(char *out,size_t cap) {
    if(!nmesh_agreed || nmesh_mode!=NMESH_ASYNC || !nmesh_installed || !nmesh_lock_ready || cap<2*NMESH_AGREE_BYTES+1) return 0;
    EnterCriticalSection(&nmesh_lock);
    const uint64_t waiting=nmesh_ag_take,ready=nmesh_ready_take;
    LeaveCriticalSection(&nmesh_lock);
    if(!waiting || ready<waiting || ready>0xffffffffull) return 0;
    for(unsigned i=0;i<NMESH_AGREE_BYTES;i++) snprintf(out+2*i,3,"%02x",(unsigned)((ready>>(8*i))&0xffu));
    ++nmesh_agree_reports;
    return 2*NMESH_AGREE_BYTES;
}
static int nmesh_hex_byte(const char *h,unsigned *v) {
    unsigned x=0;for(unsigned i=0;i<2;i++) {char c=h[i];unsigned d=c>='0'&&c<='9'?(unsigned)(c-'0'):c>='a'&&c<='f'?(unsigned)(c-'a'+10):16;if(d>15) return 0;x=x<<4|d;}
    *v=x;return 1;
}
/* Admission of tick A, every client with the identical blobs: payloads are the slots' 'navmesh' sections, comma separated
 * ('' for none); silent: bit k-1 for a slot whose blob is not its own client's. The build waiting for agreement is released at
 * the join of A when every other slot covers it. The receipt (NMA_1) or 0 when refused. MoveWorker. */
static int nmesh_agree_text(uint64_t tick,unsigned clients,const char *payloads,unsigned silent,char *out,size_t cap) {
    if(!nmesh_agreed || nmesh_mode!=NMESH_ASYNC || !nmesh_installed || !nmesh_lock_ready || !payloads || clients<1 || clients>GATE_CLIENTS_MAX) return 0;
    const unsigned all=(1u<<clients)-1u;silent&=all;
    uint64_t parsed[GATE_CLIENTS_MAX];int has[GATE_CLIENTS_MAX];memset(has,0,sizeof(has));
    const char *at=payloads;
    for(unsigned k=0;k<clients;k++) {
        size_t n=strcspn(at,",");
        if(n==2*NMESH_AGREE_BYTES) {
            uint64_t v=0;
            for(unsigned i=0;i<NMESH_AGREE_BYTES;i++) {unsigned b;if(!nmesh_hex_byte(at+2*i,&b)) return 0;v|=(uint64_t)b<<(8*i);}
            parsed[k]=v;has[k]=1;
        } else if(n) return 0;
        at+=n;
        if(k+1<clients) {if(*at!=',') return 0;++at;}
    }
    if(*at) return 0;
    EnterCriticalSection(&nmesh_lock);
    ++nmesh_agree_admissions;
    for(unsigned k=0;k<clients;k++) if(has[k] && (!nmesh_slot_seen[k] || parsed[k]>nmesh_slot_ready[k])) {nmesh_slot_ready[k]=parsed[k];nmesh_slot_seen[k]=1;}
    nmesh_agree_silent=silent;
    if(nmesh_ag_take && silent!=all) {   /* nobody plays: nothing to agree on (the cap releases it) */
        int every=1;
        for(unsigned k=0;k<clients && every;k++) every=(silent>>k&1u) || (nmesh_slot_seen[k] && nmesh_slot_ready[k]>=nmesh_ag_take);
        if(every) {
            const uint64_t release=tick>nmesh_ag_take?tick:nmesh_ag_take+1u;
            if(nmesh_b.active && nmesh_b.async && nmesh_b.snapped && nmesh_b.take==nmesh_ag_take && release<nmesh_b.release) {
                nmesh_b.release=release;nmesh_b.k=release-nmesh_b.take;
            }
            const uint64_t wait=release-nmesh_ag_take;
            ++nmesh_agreements;nmesh_agree_wait+=wait;if(wait>nmesh_agree_max_wait) nmesh_agree_max_wait=wait;
            if(silent) ++nmesh_agree_unheard;
            nmesh_ag_take=0;
        }
    }
    LeaveCriticalSection(&nmesh_lock);
    int n=snprintf(out,cap,"NMA_1");
    return n>0 && (size_t)n<cap?n:0;
}
/* ---- the main thread's join (MoveWorker joined, before the frame's tick report) ---- */
/* Under the lock: the thread holds nothing this join must wait for. */
static int nmesh_idle_locked(const unsigned char *cache,uint64_t tick,int64_t pending,int *due_background,int *busy_fail) {
    *due_background=0;*busy_fail=0;
    /* A running build whose ID is busy sleeps in X4's build until a UniverseFrameUpdate this join holds back. */
    const int at_start=nmesh_mode!=NMESH_ASYNC || nmesh_tstate==NS_SNAPSHOT || nmesh_tstate==NS_NATIVE;
    if(at_start && nmesh_busy_now && nmesh_held && nmesh_held_busy && nmesh_held_busy((void *)cache,nmesh_held_id)) {*busy_fail=1;return 0;}
    if(nmesh_mode!=NMESH_ASYNC || nmesh_tstate==NS_NATIVE)
        return !nmesh_busy_now && (nmesh_held?nmesh_deferred && nmesh_deferred_seq==nmesh_join_seq:pending==0);
    switch(nmesh_tstate) {
    case NS_PARKED: return pending==0;   /* an ID asked for since it parked has signaled it: it is on its way to the take */
    case NS_DEFERRED: return nmesh_deferred && nmesh_deferred_seq==nmesh_join_seq;
    case NS_BACKGROUND: case NS_RELEASE_WAIT:
        if(nmesh_release_eff_locked()>tick) return 1;
        *due_background=nmesh_tstate==NS_BACKGROUND && nmesh_b.k;return 0;   /* K = 0: its own join's work, not a stall */
    default: return 0;   /* RUN, TAKE_WAIT, BUILD_WAIT (open: on its way), SNAPSHOT, RELEASING */
    }
}
static int nmesh_join_with(unsigned char *cache,uint64_t tick,double now,unsigned timeout_ms) {
    if(!nmesh_installed || !nmesh_lock_ready || !nmesh_gated_mode()) return 1;
    if(InterlockedCompareExchange64(&nmesh_failures,0,0)) return 0;
    LARGE_INTEGER t0,t,frequency,stall0={0};QueryPerformanceCounter(&t0);QueryPerformanceFrequency(&frequency);
    nmesh_join_thread=GetCurrentThreadId();
    EnterCriticalSection(&nmesh_lock);
    nmesh_gate_close_locked(NMESH_GATE_FORCED);   /* a join is never before the gate */
    nmesh_time=now;nmesh_join_tick=tick;nmesh_join_count=0;++nmesh_join_seq;nmesh_joining=1;nmesh_closed=0;nmesh_join_opened=t0;SetEvent(nmesh_open);
    LeaveCriticalSection(&nmesh_lock);
    uint64_t passes=0,us=0,stall=0;int stalled=0;
    for(;;) {
        nmesh_gq_serve();   /* 'sim' poses: a build's gather, handed over by the cache's thread */
        EnterCriticalSection(&nmesh_lock);
        int64_t pending=nmesh_pending(cache);
        if(pending<0) {nmesh_joining=0;LeaveCriticalSection(&nmesh_lock);return nmesh_fail("counts");}   /* left open */
        if(!passes) {nmesh_last_pending=(uint64_t)pending;if((uint64_t)pending>nmesh_max_pending) nmesh_max_pending=(uint64_t)pending;}
        int due=0,busy_fail=0;const int idle=nmesh_idle_locked(cache,tick,pending,&due,&busy_fail);
        if(busy_fail) {nmesh_joining=0;LeaveCriticalSection(&nmesh_lock);return nmesh_fail("build_busy");}   /* left open */
        if(due && !stall0.QuadPart) QueryPerformanceCounter(&stall0);
        if(!due && stall0.QuadPart) {stall+=nmesh_us_since(stall0);stall0.QuadPart=0;stalled=1;}
        if(idle) {if(nmesh_held && nmesh_deferred) ++nmesh_held_deferred;nmesh_joining=0;nmesh_closed=1;ResetEvent(nmesh_open);}
        LeaveCriticalSection(&nmesh_lock);
        QueryPerformanceCounter(&t);us=nmesh_us(t0,t,frequency);
        if(idle) break;
        const uint64_t limit=(uint64_t)timeout_ms*1000u+(due || stalled?(uint64_t)NMESH_RELEASE_MS*1000u:0u);
        if(us>limit) {
            EnterCriticalSection(&nmesh_lock);nmesh_joining=0;LeaveCriticalSection(&nmesh_lock);   /* left open */
            return nmesh_fail("join_timeout");
        }
        if(passes++<64) Sleep(0);
        else if(nmesh_gq_wake) WaitForSingleObject(nmesh_gq_wake,1);   /* a posted gather wakes the wait at once */
        else Sleep(1);
    }
    if(stalled) {++nmesh_stalls;nmesh_stall_us+=stall;if(stall>nmesh_max_stall_us) nmesh_max_stall_us=stall;}
    if(InterlockedCompareExchange64(&nmesh_failures,0,0)) return 0;   /* join_full, shutdown, reset */
    /* The builds of this join, closed: their portable keys, folded order-independently. */
    if(nmesh_join_count) {
        uint64_t sum=0;unsigned folded=0;
        for(unsigned i=0;i<nmesh_join_count;i++) {
            unsigned klass=WORLD_KEY_NONE;uint64_t key=world_identity_key(nmesh_join_ids[i],&klass);
            if(klass==WORLD_KEY_NONE) ++nmesh_unkeyed;
            if(nmesh_exists && !nmesh_exists(nmesh_join_ids[i])) {++nmesh_gone;continue;}   /* no object: the menu's (above) */
            const uint64_t term=nmesh_fnv(nmesh_fnv(nmesh_fnv(0xcbf29ce484222325ull,key),klass),nmesh_join_kinds[i]);
            nmesh_known_add(term);
            if(tick<=nmesh_skip_until) {   /* a hot joiner's catch-up build of a helper the session had (lockstep_join.h NMESH) */
                const int64_t k=nmesh_term_find(nmesh_skip,nmesh_nskip,term);
                if(k>=0 && !nmesh_skip_used[k]) {nmesh_skip_used[k]=1;++nmesh_skipped;continue;}
            }
            sum+=term;++folded;
        }
        if(folded) {nmesh_receipt=nmesh_fnv(nmesh_fnv(nmesh_fnv(nmesh_receipt,tick),folded),sum);nmesh_receipt_builds+=folded;}
    }
    nmesh_join_passes+=passes;++nmesh_joins;nmesh_join_us+=us;if(us>nmesh_max_join_us) nmesh_max_join_us=us;
    return 1;
}
static int nmesh_join(uint64_t tick,unsigned timeout_ms) {
    unsigned char *cache=NULL;double now=0;
    if(!nmesh_installed || !nmesh_gated_mode()) return 1;
    if(!read_local(X4P(NMESH_CACHE),&cache,8) || !cache) return nmesh_fail("cache");
    if(!pnat_time_tls(&now)) return nmesh_fail("time");
    return nmesh_join_with(cache,tick,now,timeout_ms);
}
/* Builds and takes run freely (stop, failure, restore). */
static void nmesh_open_builds(void) {
    if(!nmesh_lock_ready) return;
    EnterCriticalSection(&nmesh_lock);nmesh_closed=0;nmesh_joining=0;if(nmesh_open) SetEvent(nmesh_open);LeaveCriticalSection(&nmesh_lock);
}
/* 'async': a hot join's T (every session client at its SAVE_AT; a joiner at its admission, from 0): in flight at T released
 * at T, taken from T to T + NMESH_JOIN_WINDOW built inside their join. */
static void nmesh_window_set(uint64_t from,uint64_t until) {
    if(!nmesh_lock_ready) return;
    EnterCriticalSection(&nmesh_lock);nmesh_win_on=1;nmesh_win_from=from;nmesh_win_until=until;LeaveCriticalSection(&nmesh_lock);
}
static int nmesh_window_at(uint64_t t) {
    if(!nmesh_installed || nmesh_mode!=NMESH_ASYNC) return 0;
    nmesh_window_set(t,t+NMESH_JOIN_WINDOW);return 1;
}
/* ---- sites, stubs, pins ---- */
/* A call site's stub is a jump to our function; the wait site's is the pointer cell its import call reads. */
static unsigned char *nmesh_stub(unsigned i) {return nmesh_stubs+0x20u*i;}
static int32_t nmesh_rel_to(unsigned i,const void *target) {return (int32_t)((intptr_t)target-(intptr_t)(X4P(nmesh_sites[i].rva)+nmesh_sites[i].len));}
/* The site's bytes as X4 has them (call or import call, its displacement to the function or the import's slot). */
static void nmesh_site_original(unsigned i,unsigned char *out) {
    int32_t d=nmesh_rel_to(i,X4P(nmesh_sites[i].target));
    if(nmesh_sites[i].len==5) out[0]=0xe8;else {out[0]=0xff;out[1]=0x15;}
    memcpy(out+nmesh_sites[i].len-4,&d,4);
}
/* 0 original, 1 ours (its stub), -1 anything else. */
static int nmesh_site_state(unsigned i) {
    unsigned len=nmesh_sites[i].len;unsigned char now[6];int32_t d;
    if(!read_local(X4P(nmesh_sites[i].rva),now,len) || (len==5?now[0]!=0xe8:(now[0]!=0xff || now[1]!=0x15))) return -1;
    memcpy(&d,now+len-4,4);
    if(d==nmesh_rel_to(i,X4P(nmesh_sites[i].target))) return 0;
    return nmesh_stubs && d==nmesh_rel_to(i,nmesh_stub(i))?1:-1;
}
static int nmesh_pins_ok(void) {
    static unsigned char copy[0xd80];
    for(unsigned p=0;p<sizeof(nmesh_pins)/sizeof(*nmesh_pins);p++) {
        if(nmesh_pins[p].size>sizeof(copy) || !read_local(X4P(nmesh_pins[p].rva),copy,nmesh_pins[p].size)) return 0;
        for(unsigned i=0;i<NMESH_SITES;i++) {
            unsigned at=nmesh_sites[i].rva;if(at<nmesh_pins[p].rva || at+nmesh_sites[i].len>nmesh_pins[p].rva+nmesh_pins[p].size) continue;
            if(nmesh_site_state(i)<0) return 0;
            nmesh_site_original(i,copy+(at-nmesh_pins[p].rva));
        }
        /* The watch's bounds call while it is ours: its X4 bytes (anything else fails the hash). */
        if(nmesh_bounds_installed && NMESH_BOUNDS_SITE>=nmesh_pins[p].rva && NMESH_BOUNDS_SITE+6u<=nmesh_pins[p].rva+nmesh_pins[p].size &&
           !memcmp(copy+(NMESH_BOUNDS_SITE-nmesh_pins[p].rva),nmesh_bounds_patched,5))
            memcpy(copy+(NMESH_BOUNDS_SITE-nmesh_pins[p].rva),nmesh_bounds_original,5);
        if(!hash_ok(copy,nmesh_pins[p].size,nmesh_pins[p].sha)) return 0;
    }
    return 1;
}
static unsigned char *nmesh_alloc_near(unsigned size) {
    uintptr_t at=(uintptr_t)(X4P(nmesh_sites[0].rva))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            uintptr_t candidate=sign<0?at-distance:at+distance;
            unsigned char *p=VirtualAlloc((void*)candidate,size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            int fits=1;
            for(unsigned i=0;fits && i<NMESH_SITES;i++) {
                intptr_t next=(intptr_t)(X4P(nmesh_sites[i].rva)+nmesh_sites[i].len);
                fits=(intptr_t)p-next>=INT32_MIN && (intptr_t)(p+size)-next<=INT32_MAX;
            }
            if(fits) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static void *nmesh_target(unsigned i) {
    switch(i) {
    case 0: return (void *)nmesh_generate;
    case 1: return (void *)nmesh_regenerate;
    case NMESH_WAIT_SITE: return (void *)nmesh_wait;
    case 3: case 4: return (void *)nmesh_gather;
    case 5: return (void *)nmesh_publish;
    case 6: return (void *)nmesh_tile_generate;
    case 7: return (void *)nmesh_tile_rebuild;
    case 8: return (void *)nmesh_post;
    case 9: return (void *)nmesh_hier;
    default: return (void *)nmesh_part_pose;
    }
}
static int nmesh_write_stubs(void) {
    /* executable throughout: the stubs are live once a site points at them (a re-arming, the watch's stubs) */
    DWORD old,ignored;if(!VirtualProtect(nmesh_stubs,NMESH_STUB_SIZE,PAGE_EXECUTE_READWRITE,&old)) return 0;
    for(unsigned i=0;i<NMESH_SITES;i++) {
        static const unsigned char jump[6]={0xff,0x25,0,0,0,0};void *target=nmesh_target(i);
        if(i==NMESH_WAIT_SITE) memcpy(nmesh_stub(i),&target,8);
        else {memcpy(nmesh_stub(i),jump,6);memcpy(nmesh_stub(i)+6,&target,8);}
    }
    int ok=VirtualProtect(nmesh_stubs,NMESH_STUB_SIZE,PAGE_EXECUTE_READ,&ignored)!=0;
    FlushInstructionCache(GetCurrentProcess(),nmesh_stubs,NMESH_STUB_SIZE);return ok;
}
/* ---- the watch: rebuild requests and gathered geometries (diagnostic, native_gate_nav_mesh_watch) ---- */
static void nmesh_req_hook(void *owner,void *box,void *rsi,void *r15);
__attribute__((used)) static void (*nmesh_req_hook_ptr)(void *,void *,void *,void *)=nmesh_req_hook;
__attribute__((used)) static void *nmesh_req_resume;   /* X4's request after the two instructions on the trampoline */
__attribute__((used)) static void (*nmesh_bounds_note_ptr)(void *)=nmesh_bounds_note;
/* Entered as X4's request (its entry jumps here through the stubs page): the caller's rsi and r15 (where the listener sites
 * keep their listener) as the third and fourth argument, then a plain jump: the hook's caller is X4's, and a stack walk from
 * it sees X4's frames only. */
__attribute__((naked)) static void nmesh_req_entry(void) {
    __asm__ volatile("movq %rsi, %r8\n\tmovq %r15, %r9\n\tjmpq *nmesh_req_hook_ptr(%rip)\n\t");
}
/* X4's first two instructions of the request (mov rax,rsp; mov [rax+0x18],rbx: no RIP-relative operand), then on. */
__attribute__((naked)) static void nmesh_req_trampoline(void) {
    __asm__ volatile(".byte 0x48,0x8b,0xc4,0x48,0x89,0x58,0x18\n\tjmpq *nmesh_req_resume(%rip)\n\t");
}
/* The gather's bounds call (five of X4's six bytes call here; the sixth is skipped on the way back): note the component, then
 * X4's own call [rax+0x14c0] with every argument register as it was. Entered as X4 calls (rsp 8 mod 16). */
__attribute__((naked)) static void nmesh_bounds_entry(void) {
    __asm__ volatile("incq (%rsp)\n\t"
        "pushq %rcx\n\tpushq %rdx\n\tpushq %r8\n\tpushq %r9\n\tsubq $0x28, %rsp\n\t"
        "callq *nmesh_bounds_note_ptr(%rip)\n\t"
        "addq $0x28, %rsp\n\tpopq %r9\n\tpopq %r8\n\tpopq %rdx\n\tpopq %rcx\n\t"
        "movq (%rcx), %rax\n\tjmpq *0x14c0(%rax)\n\t");
}
/* The six calls of the request (X4 9.00) by their return address; where the caller keeps its listener (1 rsi, 2 r15, 0 none).
 * The listener's component is the runtime ID at its +0x18 (each handler resolves that handle first). */
static const struct {uint32_t back;uint8_t reg;} nmesh_req_sites[]={
    {0x116e7e6u,1},   /* DockingBayFenceStateListener slot 569 0x116e660 (call 0x116e7e1): the listener in rsi, its component in rbx */
    {0x116e278u,2},   /* CockpitStateListener slot 569 0x116e230 (call 0x116e273): the listener in r15 */
    {0x116e4aeu,2},   /* its second request (call 0x116e4a9), a dock area or build module */
    {0x116e0e6u,2},   /* ActivationStateListener slot 569 0x116dc00 (call 0x116e0e1): the listener in r15 */
    {0x544eb3u,0},    /* the docking bay's platform update 0x544cc0 (call 0x544eae) */
    {0xc9664au,0}};   /* CreatePropAction 0xc961e0 (call 0xc96645) */
static uint32_t nmesh_image_rva(const void *p) {
    const uintptr_t v=(uintptr_t)p;return image && v>=(uintptr_t)image && v<(uintptr_t)X4P(0x6fa9000u)?(uint32_t)(X4R(v)):0;
}
static void nmesh_req_hook(void *owner,void *box,void *rsi,void *r15) {
    if(nmesh_req_ring) {
        nmesh_req_row r;memset(&r,0,sizeof(r));
        r.tick=*(volatile uint64_t*)&stats.issued;
        const DWORD me=GetCurrentThreadId();r.thread=me==ui_thread?1u:me==nmesh_join_thread?2u:0u;
        void *frames[24];const USHORT got=unwind_capture(0,24,frames,NULL);unsigned k=0;
        for(USHORT i=0;i<got && k<8;i++) {const uint32_t f=nmesh_image_rva(frames[i]);if(f) r.frames[k++]=f;}
        r.site=r.frames[0];
        r.scope=me==ui_thread?view_ui_scope():VIEW_UI_NONE;
        if(r.scope==VIEW_UI_NONE && animl_under_cache(frames,got)) r.scope=VIEW_UI_SCOPES;   /* a cache build on the stack */
        if(owner) read_local((unsigned char*)owner+8,&r.owner,8);
        if(box) {float e[4],c[4];if(read_local(box,e,16) && read_local((unsigned char*)box+16,c,16)) {r.box[0]=c[0];r.box[1]=c[2];r.box[2]=e[0];r.box[3]=e[2];}}
        for(unsigned i=0;i<sizeof(nmesh_req_sites)/sizeof(*nmesh_req_sites);i++) {
            if(nmesh_req_sites[i].back!=r.site || !nmesh_req_sites[i].reg) continue;
            const unsigned char *listener=nmesh_req_sites[i].reg==1?rsi:r15;uintptr_t vt=0;
            if(listener && read_local(listener,&vt,8)) {r.listener_class=nmesh_image_rva((const void*)vt);read_local(listener+0x18,&r.listener_id,8);}
        }
        const LONG64 at=InterlockedIncrement64(&nmesh_req_rows)-1;nmesh_req_ring[(uint64_t)at%NMESH_REQ_RING]=r;
    }
    ((nmesh_request_fn)(void*)nmesh_req_trampoline)(owner,box);
}
static int nmesh_rel_fits(const void *from_next,const void *to) {const intptr_t d=(intptr_t)to-(intptr_t)from_next;return d>INT32_MIN+0x10000 && d<INT32_MAX-0x10000;}
static void nmesh_watch_uninstall(void) {
    if(nmesh_req_installed && view_cas_bytes(NMESH_REQUEST,nmesh_req_patched,nmesh_req_head,5)) nmesh_req_installed=0;
    if(nmesh_bounds_installed && view_cas_bytes(NMESH_BOUNDS_SITE,nmesh_bounds_patched,nmesh_bounds_original,5)) nmesh_bounds_installed=0;
    if(!nmesh_req_installed && !nmesh_bounds_installed) nmesh_watch_on=0;
}
/* gate.nav_mesh_watch(): after the arming (the stubs page), before the first admitted frame. 1 armed. */
static int nmesh_watch_arm(void) {
    if(nmesh_watch_on) return 1;
    if(!nmesh_installed || !nmesh_stubs || stats.issued) {nmesh_stage="watch_state";return 0;}
    if(!nmesh_req_ring) nmesh_req_ring=calloc(NMESH_REQ_RING,sizeof(*nmesh_req_ring));
    if(!nmesh_geom_ring) nmesh_geom_ring=calloc(NMESH_GEOM_RING,sizeof(*nmesh_geom_ring));
    if(!nmesh_req_ring || !nmesh_geom_ring) {nmesh_stage="watch_memory";return 0;}
    if(memcmp(X4P(NMESH_REQUEST),nmesh_req_head,sizeof(nmesh_req_head)) || !hash_ok(X4P(NMESH_REQUEST),NMESH_REQ_PIN_SIZE,NMESH_REQ_PIN_SHA) ||
       memcmp(X4P(NMESH_BOUNDS_SITE),nmesh_bounds_original,sizeof(nmesh_bounds_original))) {nmesh_stage="watch_pins";return 0;}
    if(!nmesh_rel_fits(X4P(NMESH_REQUEST)+5,nmesh_stubs+NMESH_REQ_STUB) || !nmesh_rel_fits(X4P(NMESH_BOUNDS_SITE)+5,nmesh_stubs+NMESH_BOUNDS_STUB))
        {nmesh_stage="watch_reach";return 0;}
    /* executable throughout: the sites' stubs on this page are live */
    DWORD old,ignored;if(!VirtualProtect(nmesh_stubs,NMESH_STUB_SIZE,PAGE_EXECUTE_READWRITE,&old)) {nmesh_stage="watch_stubs";return 0;}
    static const unsigned char jump[6]={0xff,0x25,0,0,0,0};void *t=(void *)nmesh_req_entry;
    memcpy(nmesh_stubs+NMESH_REQ_STUB,jump,6);memcpy(nmesh_stubs+NMESH_REQ_STUB+6,&t,8);
    t=(void *)nmesh_bounds_entry;memcpy(nmesh_stubs+NMESH_BOUNDS_STUB,jump,6);memcpy(nmesh_stubs+NMESH_BOUNDS_STUB+6,&t,8);
    if(!VirtualProtect(nmesh_stubs,NMESH_STUB_SIZE,PAGE_EXECUTE_READ,&ignored)) {nmesh_stage="watch_stubs";return 0;}
    FlushInstructionCache(GetCurrentProcess(),nmesh_stubs,NMESH_STUB_SIZE);
    nmesh_req_resume=X4P(NMESH_REQUEST)+sizeof(nmesh_req_head);
    int32_t rel=(int32_t)((intptr_t)(nmesh_stubs+NMESH_REQ_STUB)-(intptr_t)(X4P(NMESH_REQUEST)+5));
    nmesh_req_patched[0]=0xe9;memcpy(nmesh_req_patched+1,&rel,4);
    rel=(int32_t)((intptr_t)(nmesh_stubs+NMESH_BOUNDS_STUB)-(intptr_t)(X4P(NMESH_BOUNDS_SITE)+5));
    nmesh_bounds_patched[0]=0xe8;memcpy(nmesh_bounds_patched+1,&rel,4);
    nmesh_watch_on=1;
    if(view_cas_bytes(NMESH_BOUNDS_SITE,nmesh_bounds_original,nmesh_bounds_patched,5)) nmesh_bounds_installed=1;
    if(nmesh_bounds_installed && view_cas_bytes(NMESH_REQUEST,nmesh_req_head,nmesh_req_patched,5)) nmesh_req_installed=1;
    if(!nmesh_req_installed) {nmesh_watch_uninstall();nmesh_watch_on=0;nmesh_stage="watch_cas";return 0;}
    return 1;
}
static int nmesh_watch_owned(void) {
    if(!nmesh_watch_on) return 1;
    unsigned char a[5],b[5];
    return read_local(X4P(NMESH_REQUEST),a,5) && !memcmp(a,nmesh_req_patched,5) && read_local(X4P(NMESH_BOUNDS_SITE),b,5) && !memcmp(b,nmesh_bounds_patched,5);
}
static int nmesh_req_row_text(uint64_t index,char *out,size_t cap) {
    const LONG64 count=InterlockedCompareExchange64(&nmesh_req_rows,0,0);int n;
    if(!nmesh_req_ring || (LONG64)index>=count) return 0;
    if(count>(LONG64)NMESH_REQ_RING && index<(uint64_t)(count-(LONG64)NMESH_REQ_RING)) return (n=snprintf(out,cap,"index=%llu evicted=1",(unsigned long long)index))>0 && (size_t)n<cap?n:0;
    const nmesh_req_row r=nmesh_req_ring[index%NMESH_REQ_RING];
    unsigned klass=WORLD_KEY_NONE,lklass=WORLD_KEY_NONE;const uint64_t key=r.owner?world_identity_key(r.owner,&klass):0,lkey=r.listener_id?world_identity_key(r.listener_id,&lklass):0;
    n=snprintf(out,cap,"index=%llu tick=%llu thread=%u scope=%u key=%016llx klass=%u box=%.3f,%.3f,%.3f,%.3f site=%x listener=%x lkey=%016llx lklass=%u "
               "frames=%x,%x,%x,%x,%x,%x,%x,%x",(unsigned long long)index,(unsigned long long)r.tick,r.thread,r.scope,(unsigned long long)key,klass,
               (double)r.box[0],(double)r.box[1],(double)r.box[2],(double)r.box[3],r.site,r.listener_class,(unsigned long long)lkey,lklass,
               r.frames[0],r.frames[1],r.frames[2],r.frames[3],r.frames[4],r.frames[5],r.frames[6],r.frames[7]);
    return n>0 && (size_t)n<cap?n:0;
}
static int nmesh_geom_row_text(uint64_t index,char *out,size_t cap) {
    const LONG64 count=InterlockedCompareExchange64(&nmesh_geom_rows,0,0);int n;
    if(!nmesh_geom_ring || (LONG64)index>=count) return 0;
    if(count>(LONG64)NMESH_GEOM_RING && index<(uint64_t)(count-(LONG64)NMESH_GEOM_RING)) return (n=snprintf(out,cap,"index=%llu evicted=1",(unsigned long long)index))>0 && (size_t)n<cap?n:0;
    const nmesh_geom_row r=nmesh_geom_ring[index%NMESH_GEOM_RING];
    unsigned klass=WORLD_KEY_NONE,oklass=WORLD_KEY_NONE;const uint64_t key=world_identity_key(r.id,&klass),okey=r.owner?world_identity_key(r.owner,&oklass):0;
    static const char *sources[]={"-","bank","own"};
    char name[NMESH_NAME];memcpy(name,r.name,NMESH_NAME);name[NMESH_NAME-1]=0;
    n=snprintf(out,cap,"index=%llu take=%llu kind=%s key=%016llx klass=%u i=%u/%u gkind=%u owner=%016llx oklass=%u oclass=%x children=%u live=%d src=%s "
               "pose_diff=%.5f link_diff=%.5f hash=%016llx name=%s",(unsigned long long)index,(unsigned long long)r.take,
               r.gkind==NMESH_K_GENERATE?"generate":"regenerate",(unsigned long long)key,klass,r.index,r.count,r.kind,(unsigned long long)okey,oklass,
               r.owner_class,r.children,r.live_children==0xffffffffu?-1:(int)r.live_children,sources[r.source<3?r.source:0],(double)r.pose_diff,
               (double)r.link_diff,(unsigned long long)r.hash,name[0]?name:"-");
    return n>0 && (size_t)n<cap?n:0;
}
static int nmesh_stubs_owned(void) {
    for(unsigned i=0;i<NMESH_SITES;i++) {
        void *t=NULL;
        if(i==NMESH_WAIT_SITE) {if(!read_local(nmesh_stub(i),&t,8) || t!=nmesh_target(i)) return 0;continue;}
        if(!read_local(nmesh_stub(i)+6,&t,8) || t!=nmesh_target(i) || nmesh_stub(i)[0]!=0xff || nmesh_stub(i)[1]!=0x25) return 0;
    }
    return 1;
}
/* A call site whose displacement crosses a 16-byte block (9.00: 0x108793c the generate's call, 0x1088c5d the gather's
 * link). One aligned 16-byte CAS cannot change it, and two in turn leave a torn displacement between them that X4's
 * builder can call through: 4 Dec, u4b client 3, at the gate's stop, c0000005 executing X4's 0x108bb90 + 0x10000000
 * (the low three bytes X4's again, the high byte still the stub's) from 0x108793c. Such a site is rewritten the way
 * code is patched under running threads: a jump to itself over the call's first two bytes (a thread arriving waits
 * there), every processor of the process serialized, the far block's bytes, serialized again, then the call with its
 * new near bytes. A thread that read the old call before the jump has its whole old call; one after it waits. */
static int nmesh_split(unsigned i) {return nmesh_sites[i].len==5 && (((uintptr_t)X4P(nmesh_sites[i].rva)+1u)&15u)>12u;}
static int nmesh_split_cas(unsigned i,int32_t expected,int32_t value) {
    unsigned char *site=X4P(nmesh_sites[i].rva),*nblk=(unsigned char*)((uintptr_t)site&~(uintptr_t)15),*fblk=nblk+16;
    const unsigned at=(unsigned)(site-nblk),k=15u-at;   /* the opcode at 12..14, k displacement bytes (3..1) in the near block */
    if(!nmesh_split(i) || at<12u || at>14u) return 0;
    unsigned char e[4],v[4];memcpy(e,&expected,4);memcpy(v,&value,4);
    DWORD old,ignored;if(!VirtualProtect(nblk,32,PAGE_EXECUTE_READWRITE,&old)) return 0;
    unsigned __int128 n0,n1,n2,f0,f1;memcpy(&n0,(const void*)nblk,16);memcpy(&f0,(const void*)fblk,16);
    unsigned char *nb=(unsigned char*)&n0,*fb=(unsigned char*)&f0;
    int ok=nb[at]==0xe8 && !memcmp(nb+at+1,e,k) && !memcmp(fb,e+k,4u-k);
    if(ok && expected!=value) {
        n1=n0;((unsigned char*)&n1)[at]=0xeb;((unsigned char*)&n1)[at+1]=0xfe;   /* jmp $ */
        f1=f0;memcpy((unsigned char*)&f1,v+k,4u-k);
        n2=n0;memcpy((unsigned char*)&n2+at+1,v,k);
        ok=__sync_val_compare_and_swap((unsigned __int128*)nblk,n0,n1)==n0;
        if(ok) {
            FlushProcessWriteBuffers();
            if(__sync_val_compare_and_swap((unsigned __int128*)fblk,f0,f1)!=f0) {ok=0;n2=n0;}   /* the far block changed: the call as it was */
            else FlushProcessWriteBuffers();
            /* the jump is ours: the call goes back over it whatever else the block's other bytes now hold */
            for(unsigned __int128 now=n1;;) {
                unsigned __int128 want=now;memcpy((unsigned char*)&want+at,(const unsigned char*)&n2+at,k+1u);
                unsigned __int128 seen=__sync_val_compare_and_swap((unsigned __int128*)nblk,now,want);
                if(seen==now) break;
                now=seen;
            }
        }
    }
    VirtualProtect(nblk,32,old,&ignored);FlushInstructionCache(GetCurrentProcess(),nblk,32);
    return ok;
}
/* The displacement only: one 16-byte block for the wait site (0x10878db..0x10878de) and the call sites that fit one;
 * a split call site by nmesh_split_cas. */
static int nmesh_cas(unsigned i,int32_t expected,int32_t value) {
    if(nmesh_split(i)) return nmesh_split_cas(i,expected,value);
    unsigned char e[4],v[4];memcpy(e,&expected,4);memcpy(v,&value,4);return view_cas_bytes(nmesh_sites[i].rva+nmesh_sites[i].len-4,e,v,4);
}
static int nmesh_unpatch(void) {
    for(unsigned i=0;i<NMESH_SITES;i++) if(nmesh_done&(1u<<i)) {
        int state=nmesh_site_state(i);
        if(state==1 && nmesh_cas(i,nmesh_rel_to(i,nmesh_stub(i)),nmesh_rel_to(i,X4P(nmesh_sites[i].target)))) nmesh_done&=~(1u<<i);
        else if(state==0) nmesh_done&=~(1u<<i);
    }
    return !nmesh_done;
}
static void nmesh_reset_counters(void) {
    nmesh_closed=nmesh_busy_now=nmesh_held=nmesh_deferred=nmesh_joining=0;nmesh_gate=NMESH_GATE_WAIT;nmesh_held_id=nmesh_join_tick=nmesh_join_seq=nmesh_deferred_seq=0;nmesh_held_busy=NULL;
    nmesh_time=0;nmesh_join_count=0;nmesh_rows=nmesh_failures=0;nmesh_tstate=NS_NATIVE;
    nmesh_generated=nmesh_regenerated=nmesh_join_builds=nmesh_free_builds=nmesh_waited=nmesh_deferrals=nmesh_held_deferred=0;
    nmesh_joins=nmesh_join_passes=nmesh_join_us=nmesh_max_join_us=nmesh_build_us=nmesh_max_build_us=nmesh_last_pending=nmesh_max_pending=0;
    nmesh_tls_set=nmesh_tls_inits=nmesh_tls_missing=nmesh_receipt_builds=nmesh_unkeyed=nmesh_gated=nmesh_pre_gate=nmesh_released=nmesh_gone=0;
    nmesh_async_builds=nmesh_async_inline=nmesh_stalls=nmesh_stall_us=nmesh_max_stall_us=nmesh_gather_total_us=nmesh_max_gather_us=0;
    nmesh_merged=nmesh_merges=nmesh_tiles_swapped=nmesh_tiles_dropped=nmesh_tiles_skipped=nmesh_tiles_failed=nmesh_max_k=nmesh_flushed=nmesh_resets=nmesh_wait_us=0;
    nmesh_win_on=0;nmesh_win_from=nmesh_win_until=0;
    nmesh_ag_take=nmesh_ready_take=0;memset(nmesh_slot_ready,0,sizeof(nmesh_slot_ready));memset(nmesh_slot_seen,0,sizeof(nmesh_slot_seen));
    nmesh_agreements=nmesh_agree_wait=nmesh_agree_max_wait=nmesh_agree_capped=nmesh_agree_unheard=nmesh_agree_admissions=nmesh_agree_reports=0;
    nmesh_agree_flushed=0;nmesh_agree_silent=0;
    free(nmesh_b.tiles_held);memset(&nmesh_b,0,sizeof(nmesh_b));
    nmesh_gathers=nmesh_gathers_native=nmesh_pose_links=nmesh_pose_parts=nmesh_pose_failed=0;nmesh_gq.state=NMESH_GQ_NONE;nmesh_gq_thread=0;
    nmesh_receipt=0xcbf29ce484222325ull;nmesh_restored=0;nmesh_join_forget();
}
/* Under the lock: the mode's first state. Gated modes start open with the gate waiting for the thread's arrival (or the
 * load's request); 'observe' never closes. */
static void nmesh_begin_locked(int mode) {
    nmesh_mode=mode;nmesh_closed=0;nmesh_gate=mode==NMESH_SYNC || mode==NMESH_ASYNC?NMESH_GATE_WAIT:NMESH_GATE_ARRIVED;if(nmesh_open) SetEvent(nmesh_open);
}
/* Before the first admitted frame, on the MoveWorker (the probe's arming). */
static int nmesh_arm(int mode) {
    if(nmesh_installed) return stats.active && nmesh_mode==mode;
    if(!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId()!=ui_thread ||
       (mode!=NMESH_OBSERVE && mode!=NMESH_SYNC && mode!=NMESH_ASYNC)) return 0;
    for(unsigned i=0;i<NMESH_SITES;i++) if(nmesh_site_state(i)!=0) {nmesh_stage="site";return 0;}
    if(!nmesh_pins_ok()) {nmesh_stage="pins";return 0;}
    unsigned char *cache=NULL;HANDLE semaphore=NULL;
    if(!read_local(X4P(NMESH_CACHE),&cache,8) || !cache || nmesh_pending(cache)<0 || !read_local(cache+NMESH_SEMAPHORE,&semaphore,8) ||
       !semaphore || nmesh_stopping(cache)) {nmesh_stage="cache";return 0;}
    if(!nmesh_stubs) nmesh_stubs=nmesh_alloc_near(NMESH_STUB_SIZE);
    if(!nmesh_stubs) {nmesh_stage="memory";return 0;}
    if(!nmesh_write_stubs()) {nmesh_stage="stubs";return 0;}
    if(!nmesh_open) nmesh_open=CreateEventW(NULL,TRUE,TRUE,NULL);
    if(!nmesh_open) {nmesh_stage="event";return 0;}
    if(!nmesh_gq_wake) nmesh_gq_wake=CreateEventW(NULL,FALSE,FALSE,NULL);
    if(!nmesh_gq_done) nmesh_gq_done=CreateEventW(NULL,FALSE,FALSE,NULL);
    if(!nmesh_gq_wake || !nmesh_gq_done) {nmesh_stage="event";return 0;}
    if(mode==NMESH_OBSERVE) nmesh_pose_sim=0;   /* 'observe' changes nothing */
    if(!nmesh_lock_ready) {InitializeCriticalSection(&nmesh_lock);nmesh_lock_ready=1;}
    EnterCriticalSection(&nmesh_lock);nmesh_reset_counters();nmesh_begin_locked(mode);LeaveCriticalSection(&nmesh_lock);
    nmesh_tls=nmesh_tls_native;nmesh_calls_native();
    for(unsigned i=0;i<NMESH_SITES;i++) {
        if(!nmesh_cas(i,nmesh_rel_to(i,X4P(nmesh_sites[i].target)),nmesh_rel_to(i,nmesh_stub(i)))) {
            nmesh_unpatch();nmesh_mode=NMESH_OFF;nmesh_stage="cas";return 0;
        }
        nmesh_done|=1u<<i;
    }
    nmesh_installed=1;nmesh_stage="armed";
    /* An idle thread sits in X4's own wait (called before the patch): one empty pass brings it round to ours. */
    if(mode==NMESH_SYNC || mode==NMESH_ASYNC) ReleaseSemaphore(semaphore,1,NULL);
    return 1;
}
/* 'async': the release model, before arming (0 refused). */
static int nmesh_set_model(const char *text,size_t length) {
    nmesh_model_t m;
    if(!nmesh_model_parse(text,length,&m)) return 0;
    if(nmesh_installed) return !memcmp(&m,&nmesh_model,sizeof(m));   /* the probe arms again after a UI reload: the same model */
    nmesh_model=m;return 1;
}
/* native_gate_nav_mesh_release before arming: 1 'agreed', 0 'model' (0 refused: another rule once armed). */
static int nmesh_set_release(int agreed) {
    if(nmesh_installed) return nmesh_agreed==(agreed!=0);
    nmesh_agreed=agreed!=0;return 1;
}
/* native_gate_nav_mesh_pose before arming: 1 'sim', 0 'stock' (0 refused: another rule once armed). */
static int nmesh_set_pose(int sim) {
    if(nmesh_installed) return nmesh_pose_sim==(sim!=0);
    nmesh_pose_sim=sim!=0;return 1;
}
static int nmesh_owned(void) {
    if(!nmesh_installed) return 1;
    for(unsigned i=0;i<NMESH_SITES;i++) if((nmesh_done&(1u<<i)) && nmesh_site_state(i)!=1) return 0;
    return nmesh_stubs_owned() && nmesh_watch_owned();
}
/* Main-thread tick check; any failure stops the gate with reason 186. */
static int nmesh_check(void) {
    if(InterlockedCompareExchange64(&nmesh_failures,0,0)) {nmesh_open_builds();return 0;}
    const char *why=!nmesh_owned()?"site_changed":!nmesh_pins_ok()?"block_changed":NULL;
    if(why) {nmesh_open_builds();return nmesh_fail(why);}
    return 1;
}
static void nmesh_restore(void) {
    if(!nmesh_installed) return;
    nmesh_open_builds();
    nmesh_watch_uninstall();
    if(nmesh_unpatch() && !nmesh_watch_on) {nmesh_installed=0;nmesh_restored=1;}
}
static const char *nmesh_mode_name(void) {return nmesh_mode==NMESH_ASYNC?"async":nmesh_mode==NMESH_SYNC?"sync":nmesh_mode==NMESH_OBSERVE?"observe":"off";}
static const char *nmesh_gate_name(void) {return nmesh_gate==NMESH_GATE_ARRIVED?"arrived":nmesh_gate==NMESH_GATE_FORCED?"forced":"wait";}
static const char *nmesh_tstate_name(void) {
    static const char *names[]={"native","run","parked","take_wait","build_wait","deferred","snapshot","background","release_wait","releasing"};
    return nmesh_tstate>=0 && nmesh_tstate<(int)(sizeof(names)/sizeof(*names))?names[nmesh_tstate]:"?";
}
/* Hot join: the receipt, its build count and the folded terms (gated modes; the saver's package). */
static int nmesh_join_state(uint64_t *receipt,uint64_t *builds,const uint64_t **terms,uint32_t *n) {
    if(!nmesh_installed || !nmesh_gated_mode()) return 0;
    *receipt=nmesh_receipt;*builds=nmesh_receipt_builds;*terms=nmesh_known;*n=nmesh_nknown;return 1;
}
/* A joiner's admission: the session's receipt and count, its terms left out once each at the joins up to until; 'async':
 * its builds up to until inside their joins (its catch-up as in 'sync', the session's window the same). */
static int nmesh_join_adopt(uint64_t receipt,uint64_t builds,const uint64_t *terms,uint32_t n,uint64_t until) {
    if(!nmesh_installed || !nmesh_gated_mode()) return 0;
    uint64_t *skip=n?malloc((size_t)n*sizeof(*skip)):NULL;unsigned char *used=n?calloc(n,1):NULL;
    if(n && (!skip || !used)) {free(skip);free(used);return 0;}
    if(n) memcpy(skip,terms,(size_t)n*sizeof(*skip));
    free(nmesh_skip);free(nmesh_skip_used);nmesh_skip=skip;nmesh_skip_used=used;nmesh_nskip=n;nmesh_skip_until=until;nmesh_skipped=0;
    for(uint32_t i=0;i<n;i++) nmesh_known_add(terms[i]);
    nmesh_receipt=receipt;nmesh_receipt_builds=builds;
    if(nmesh_mode==NMESH_ASYNC) nmesh_window_set(0,until);
    return 1;
}
/* The receipt for the declared state (gated modes; 'async' names its model). */
static int nmesh_frame_text(char *out,size_t cap) {
    if(!nmesh_installed || !nmesh_gated_mode()) return 0;
    int n=nmesh_mode==NMESH_ASYNC?
        snprintf(out,cap,"NMESH_A1:%08x:%llu:%016llx",nmesh_model_hash(),(unsigned long long)nmesh_receipt_builds,(unsigned long long)nmesh_receipt):
        snprintf(out,cap,"NMESH_1:%llu:%016llx",(unsigned long long)nmesh_receipt_builds,(unsigned long long)nmesh_receipt);
    return n>0 && (size_t)n<cap?n:0;
}
/* On the MoveWorker: the object's portable key is resolved here. */
static int nmesh_row_text(uint64_t index,char *out,size_t cap) {
    LONG64 count=InterlockedCompareExchange64(&nmesh_rows,0,0);int n;
    if((LONG64)index>=count) return 0;
    if(count>(LONG64)NMESH_RING && index<(uint64_t)(count-(LONG64)NMESH_RING)) return (n=snprintf(out,cap,"index=%llu evicted=1",(unsigned long long)index))>0 && (size_t)n<cap?n:0;
    nmesh_row r;
    if(nmesh_lock_ready) EnterCriticalSection(&nmesh_lock);
    r=nmesh_ring[index%NMESH_RING];
    if(nmesh_lock_ready) LeaveCriticalSection(&nmesh_lock);
    unsigned klass=WORLD_KEY_NONE;uint64_t key=world_identity_key(r.id,&klass);
    n=snprintf(out,cap,"index=%llu tick=%llu kind=%s key=%016llx klass=%u joined=%u time=%016llx us=%llu take=%llu async=%u gather_us=%llu "
               "prep_us=%llu wait_us=%llu stall_us=%llu tiles=%llu kept=%llu skipped=%llu geoms=%llu est_us=%llu k=%llu merged=%llu snap=%016llx",
               (unsigned long long)index,(unsigned long long)r.tick,r.kind==NMESH_K_GENERATE?"generate":"regenerate",(unsigned long long)key,klass,
               r.joined,(unsigned long long)r.time,(unsigned long long)r.us,(unsigned long long)r.take,r.async,(unsigned long long)r.gather_us,
               (unsigned long long)r.prep_us,(unsigned long long)r.wait_us,(unsigned long long)r.stall_us,(unsigned long long)r.tiles,
               (unsigned long long)r.kept,(unsigned long long)r.skipped,(unsigned long long)r.geoms,(unsigned long long)r.est_us,
               (unsigned long long)r.k,(unsigned long long)r.merged,(unsigned long long)r.snap);
    return n>0 && (size_t)n<cap?n:0;
}
static int nmesh_status(char *out,size_t cap) {
    if(nmesh_lock_ready) EnterCriticalSection(&nmesh_lock);
    int n=snprintf(out,cap,"mode=%s installed=%d frame=%llu generated=%llu regenerated=%llu join_builds=%llu free_builds=%llu waited=%llu "
        "gate=%s gated=%llu pre_gate=%llu deferrals=%llu held_deferred=%llu held=%d closed=%d joins=%llu join_passes=%llu join_us=%llu "
        "max_join_us=%llu build_us=%llu max_build_us=%llu last_pending=%llu max_pending=%llu tls_set=%llu tls_inits=%llu tls_missing=%llu "
        "receipt=%llu/%016llx unkeyed=%llu gone=%llu released=%llu rows=%lld restored=%d thread=%s async=%llu:%llu release=%llu stalls=%llu:%llu:%llu "
        "gather_us=%llu:%llu merged=%llu:%llu tiles=%llu:%llu:%llu max_k=%llu wait_us=%llu flushed=%llu window=%d:%llu:%llu resets=%llu "
        "model=%u:%u:%u:%u:%u:%u:%u:%u:%u/%08x pose=%s:%llu:%llu:%llu:%llu:%llu watch=%d:%lld:%lld "
        "release_mode=%s agreed=%llu:%llu:%llu waiting=%llu capped=%llu flushed_agreed=%llu unheard=%llu admissions=%llu reports=%llu silent=%x "
        "slow=%ld:%llu stage=%s failures=%lld",nmesh_mode_name(),nmesh_installed,
        (unsigned long long)stats.issued,(unsigned long long)nmesh_generated,(unsigned long long)nmesh_regenerated,
        (unsigned long long)nmesh_join_builds,(unsigned long long)nmesh_free_builds,(unsigned long long)nmesh_waited,nmesh_gate_name(),
        (unsigned long long)nmesh_gated,(unsigned long long)nmesh_pre_gate,(unsigned long long)nmesh_deferrals,
        (unsigned long long)nmesh_held_deferred,nmesh_held,nmesh_closed,(unsigned long long)nmesh_joins,(unsigned long long)nmesh_join_passes,
        (unsigned long long)nmesh_join_us,(unsigned long long)nmesh_max_join_us,(unsigned long long)nmesh_build_us,
        (unsigned long long)nmesh_max_build_us,(unsigned long long)nmesh_last_pending,(unsigned long long)nmesh_max_pending,
        (unsigned long long)nmesh_tls_set,(unsigned long long)nmesh_tls_inits,(unsigned long long)nmesh_tls_missing,
        (unsigned long long)nmesh_receipt_builds,(unsigned long long)nmesh_receipt,(unsigned long long)nmesh_unkeyed,
        (unsigned long long)nmesh_gone,(unsigned long long)nmesh_released,(long long)nmesh_rows,nmesh_restored,nmesh_tstate_name(),
        (unsigned long long)nmesh_async_builds,(unsigned long long)nmesh_async_inline,(unsigned long long)(nmesh_b.active?nmesh_b.release:0),
        (unsigned long long)nmesh_stalls,(unsigned long long)nmesh_stall_us,(unsigned long long)nmesh_max_stall_us,
        (unsigned long long)nmesh_gather_total_us,(unsigned long long)nmesh_max_gather_us,(unsigned long long)nmesh_merges,
        (unsigned long long)nmesh_merged,(unsigned long long)nmesh_tiles_swapped,(unsigned long long)nmesh_tiles_dropped,
        (unsigned long long)nmesh_tiles_failed,(unsigned long long)nmesh_max_k,(unsigned long long)nmesh_wait_us,
        (unsigned long long)nmesh_flushed,nmesh_win_on,(unsigned long long)nmesh_win_from,(unsigned long long)nmesh_win_until,
        (unsigned long long)nmesh_resets,nmesh_model.base_us,nmesh_model.geom_us,nmesh_model.tile_us,nmesh_model.safety_pct,nmesh_model.kmin,
        nmesh_model.kmax,nmesh_model.sync_us,nmesh_model.coalesce,nmesh_model.pair_us,nmesh_model_hash(),nmesh_pose_sim?"sim":"stock",
        (unsigned long long)nmesh_gathers,(unsigned long long)nmesh_gathers_native,(unsigned long long)nmesh_pose_links,
        (unsigned long long)nmesh_pose_parts,(unsigned long long)nmesh_pose_failed,nmesh_watch_on,(long long)nmesh_req_rows,(long long)nmesh_geom_rows,
        nmesh_agreed?"agreed":"model",(unsigned long long)nmesh_agreements,(unsigned long long)nmesh_agree_wait,(unsigned long long)nmesh_agree_max_wait,
        (unsigned long long)nmesh_ag_take,(unsigned long long)nmesh_agree_capped,(unsigned long long)nmesh_agree_flushed,
        (unsigned long long)nmesh_agree_unheard,(unsigned long long)nmesh_agree_admissions,(unsigned long long)nmesh_agree_reports,nmesh_agree_silent,
        (long)nmesh_slow_ms,(unsigned long long)nmesh_slowed,nmesh_stage,(long long)nmesh_failures);
    if(nmesh_lock_ready) LeaveCriticalSection(&nmesh_lock);
    return n>0 && (size_t)n<cap?n:0;
}
