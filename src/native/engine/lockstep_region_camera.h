/* Determinism fix, DEFAULT OFF: a simulation camera at the first latched
 * viewpoint for the camera-centred parts of the simulation, in three groups:
 *   region   native_gate_region_camera = 'view' | 'sim' (needs native_gate_view_points
 *            and native_gate_region_pass = 'sync'; 'sim' the pass's view point from the simulation, see region 'sim')
 *   fields   native_gate_region_fields = 'view' (needs native_gate_view_points)
 *   traffic  native_gate_mass_traffic_camera = 'view' (needs
 *            native_gate_view_points and native_gate_mass_traffic = 'sync')
 *   effects  native_gate_effect_camera = 'view' (needs native_gate_view_points)
 *   effect_rows  native_gate_effect_rows = true (diagnostic, see below)
 *   highway  native_gate_highway_camera = 'view' (needs native_gate_view_points)
 *   scenes   native_gate_physics_scenes = 'viewpoints' (needs native_gate_view_points)
 *   context  native_gate_camera_context = 'view' (needs native_gate_view_points)
 *   policy   native_gate_viewpoint_policy = 'sector' (needs the traffic or the
 *            highway group); native_gate_viewpoint_standins = 2..4 view points answered
 *            for (default 2: view points 1 and 2)
 *   shape_refresh  native_gate_shape_refresh = 'view' (needs native_gate_view_points)
 *   mining   native_gate_mining_camera = 'view' (needs native_gate_view_points)
 *   xs_detail  native_gate_xs_camera = 'view' (needs native_gate_view_points)
 *   camera_probe  native_gate_camera_probe = true (diagnostic; needs native_gate_view_points)
 *   highway_rows  native_gate_highway_rows = ticks, _from = first tick (diagnostic; needs
 *            native_gate_view_points)
 *   highway_speed  native_gate_highway_speed = 'key' (needs native_gate_view_points and
 *            native_gate_world_identities)
 *   sound_rng  native_gate_sound_rng = 'split' (needs native_gate_view_points)
 *   view_scenes  native_gate_view_scenes = true (needs the scenes group; lockstep_view_scenes.h)
 *   field_fill  native_gate_field_fill = 'view' | 'views' | 'block' (needs the fields group; 'views' every view point)
 *   field_stores  native_gate_field_stores = true (needs region 'sim' and field_fill 'views'; a region store per view point)
 *   region_sim  armed with native_gate_region_camera = 'sim' (the generation's cell zone sector from the live parents)
 *   traffic_views  native_gate_traffic_views = 'block' (needs native_gate_view_points)
 *   traffic_rows   native_gate_traffic_rows = true (diagnostic; lockstep_traffic_rows.h)
 *   traffic_pass   native_gate_traffic_views = 'observe' | 'view' (needs traffic_rows; lockstep_traffic_rows.h)
 *
 * region: U::Regions::RegionManager::Run 0xef30b0 -> 0xeea8a0 generates region
 * content (asteroid fields and the temp zones holding them) around the active
 * camera (the cutscene manager's camera [0x3d19900]+0xb0, else the player
 * camera g_Universe+0x3d0): the parent of its view bank (camera+0x30+i*0x2b0),
 * that parent's class-0x58 ancestor (0xcd350), its region holder (0x490040)
 * and the camera position from the bank's cached transforms (0x9fcc10 ->
 * 0x979ef0: entries {key, translation, three rows} of 0x50 bytes inline at
 * bank+0x40, capacity bank+0x2c0, count bank+0x2d0). cam-B6: only the
 * offset client drew (34 at tick 4) and created three temp zones; cam-B7 with
 * this group: region draws and centres equal on both clients.
 * fields: U::Region::Move 0x767410 (simulation thread) calls slot 10 of every
 * field of an active region. The base Field::vfunc10 0xedc540 removes field
 * objects (asteroids, debris) farther than the field's radius from the camera,
 * in the camera's zone (0x9fc950) at Camera::GetOffset 0x97a300 (anchor +0x770,
 * +0x778, mode +0x868, local PosRot +0x590..+0x5cf); EffectField::vfunc10
 * 0xee07c0 and VolumetricCloudField::vfunc10 0xee2740 spawn effects (U::Effect-
 * Object components) when the local player object g_Universe+0x230 is near
 * them. cam-B7: client 1 alone connected 15..32 unmapped EffectObjects per
 * effect tick from tick 15 (ConnectTo rows, level 9); the player object's
 * position follows the camera (view points 'ship' source).
 * traffic: mass traffic decides near the camera: 0x83ef20 (from Zone::Move
 * 0x834950, MassTrafficUpdateTask::Run 0x8c06d0, Zone::vfunc693 via 0x82f1e0)
 * tests a component against the active camera (bank parent, 0x3e35d0, the
 * camera's sector 0x9fcad0, 0x3e2ca0 -> GetOffset); 0x8ab1e0 (MassTraffic
 * thread, from 0x831440) places the camera (0x9f9eb0) in the player's zone
 * (g_Universe+0x230); 0x8be450 (Zone::Move) removes a zone's temp components
 * farther from the camera (0x3e3a60) unless the player camera is anchored to
 * them. cam-B7: the mass-traffic status still sampled the real camera.
 * effects: every EffectObject is created by 0xd717a0 (from SpawnEffect 0xd73e00
 * via 0xd73060, and from ActivateEffectEvent::Dispatch via EffectObjectCreator
 * slot 206). A short-lived, non-persistent effect (duration below a constant)
 * is not created when the active camera is farther from it than the effect's
 * visible distance (0x9fcb90 -> GetOffset, counters 0x6adfd28 attempts and
 * 0x6adfd2c culled). The culled ones never draw their placement RNG, never get
 * a component ID and never connect. cam-B8b (chain= rows): client 1 alone
 * created 9..32 EffectObjects per tick from tick 15 (weapon fire 0x8185b0 and
 * 0x8132d0, bullet impacts 0xd519e0, ActivateEffectEvent); long-L12 (equal
 * cameras) parts in the same rows from tick 31, since the camera's local
 * PosRot is rewritten every frame from game and real time.
 * effect_rows (diagnostic): cam-B9 with the effects group still parted at tick
 * 20: per weapon salvo the same effects were split differently between
 * immediate creation and an ActivateEffectEvent one tick later. That split is
 * made by 0xd73060 before 0xd717a0: an element whose shot time + delay
 * (+0x68) is still ahead of the thread's game time (TLS+0x300) is deferred.
 * The call 0xd74ac6 in SpawnEffect goes through a stub that records one row
 * per element (owner portable key from the spawn context +0x38, delay bits,
 * shot time bits, game time bits, deferred) and calls 0xd73060 unchanged, so
 * two clients' rows name the input that differs.
 * highway: cam-B15 (motion watch target rows): a214c's tick-194 flight model
 * target (Agent_UpdatePathing 0xe8f250 -> 0xe8c380 -> SetTarget) is its path
 * point (zone 0x72f, equal on both clients) expressed in highway 0x72a; only
 * its z differed in the last bits on the camera-moved client. A Highway's frame
 * carries its current spline parameter: Highway::GetLocalTransform 0x5f79f0
 * adds the spline position at it (+0x570, set with the parameter +0x560 by
 * 0x5f7a50), and the children's transforms go through the highway's slot
 * 0x1520/0x1530 spline maps, so the conversion's rounding depends on that
 * parameter. Highway::vfunc674 0x5f4a40 (Zone::Move of the highway, simulation
 * thread) sets it, for a highway in the player object's sector
 * (g_Universe+0x230, load 0x5f4a85) with attention 5..7, from the closest spline
 * point to the player camera: Camera::GetOffset 0x97a300 of g_Universe+0x3d0
 * (load 0x5f4d30) relative to the highway at 0x5f4d7a, so the camera 70 km off
 * moved the parameter on client 2. Both loads read the shadow universe (the
 * viewpoint and the stand-in camera at its origin). U::UniverseFrameUpdate
 * (slot 3) sets the parameter of a highway with attention >= 8 that holds the
 * camera anchor's controllable (0x9f9da0: the outermost class-0x75 object with
 * the anchor, through class-0x6f parents) from that controllable's position
 * (0x9fe3fd): each client's own ship in a session (the same ship in the camera
 * test). Its two calls of 0x9f9da0 (0x9fe2e0, 0x9fe337) go through stubs that
 * answer the same walk for the viewpoint while the stand-in is set, else call
 * the original (its other callers, HighwayScene and the render, stay native).
 * scenes: XPhys::CreateGlobalScenes 0x83f7d0 always creates physics scenes A
 * and B (and a third); U::UniverseFrameUpdate steps A and B every frame. A
 * zone's scene is U::Zone::vfunc943 0x83fe70 (U::Highway::vfunc943 0x5f9680
 * for highways): A when the player object (g_Universe+0x230; slot 1's ship on
 * every client) is in the zone's class-0x58 ancestor, B when a cutscene
 * camera ([0x3d19900]+0xb0, other than the player camera) is there (0x9fca10
 * / 0x9fc950 / 0x9f9eb0: the active camera's class-0x58 / class-0x6d
 * ancestor, the active camera), else none. Natively B is never used here, so
 * nothing near slot 2's ship has physics on any client. With this group the
 * three cutscene-manager loads of the two functions read a second stand-in
 * manager whose camera is a stand-in at viewpoint 2 (view point 1 of the
 * latched list, slot 2's ship) while it is latched, NULL otherwise, and their
 * five active-camera calls (0x83ff84, 0x5f975e, 0x5f97fa, 0x5f9809, 0x5f9923)
 * answer for viewpoint 2 (its class-0x58 / class-0x6d ancestors, the stand-in)
 * or call the original: scene A follows slot 1, scene B slot 2, on every
 * client. Rendering and the real cutscene manager stay native, so a
 * presentation camera on a client does not change any scene.
 * context: U::Object::SetParent 0x6cdab0 tests whether the re-parented object
 * is the player camera's anchor or one of the anchor's ancestors (g_Universe
 * +0x3d0, +0x770, walked up +0x70; load 0x6ce5cc) and if so calls 0x97dff0
 * (0x6ce60d: camera, old parent, new parent), which posts CameraLeftEvent and
 * CameraEnteredEvent immediately (not through the schedule) to the old and new
 * parents' ancestors. The handlers re-evaluate attention (Ship slots 366/367
 * also start and stop the ship's sounds, Zone/Highway 0x83a3d0 also its
 * class-6 children, Sector/Space/Galaxy 0x6b8540 by tail call, Cluster
 * 0x3ba8b0). cam-C1c: with client 2's camera anchored at slot 2's ship, that
 * ship's start warp at tick 22 (WarpEvent, re-parented into sector001) posted
 * them on client 2 alone; 12 objects there started their attention timers at
 * tick 22 on client 2 and at tick 23 (the next view point latch) on client 1,
 * and the world parted from tick 22. With this group the load reads the shadow
 * universe, so the test walks up from viewpoint 1 (slot 1's ship, the player
 * object) on every client, as client 1's own camera does, and the call goes
 * through a stub that hands 0x97dff0 the live player camera when the test read
 * a stand-in (0x97dff0 compares it with the cutscene manager's cameras and the
 * player camera and puts its +0x874 into the events); no live camera: no call
 * (counted). Native camera changes (view switches through 0x97de40) still post
 * per client; native_gate_view_triggers = 'block' keeps their attention out.
 * policy: the traffic and highway groups answer for view point 1 everywhere, so
 * nothing near slot 2's ship (in another sector) gets camera-centred mass
 * traffic or highway parameters on any client. With the policy each camera
 * read of those groups that has its object at hand answers for the view point
 * in the object's sector: view point 2 when the object's class-0x58 ancestor
 * (Sector; 0x6d is Zone, 0xf Cluster, 0x57 any Space) is view point 2's and
 * view point 1's is another, else view point 1, identically on every client:
 *  - the ten loads of the traffic and highway groups (0x83ef20 component r12;
 *    0x8ab1e0 traffic object r12 through its zone +0x108, else +0x100;
 *    0x8be450 component rdi; Highway::vfunc674 highway rdi) become
 *    call rel32 + 66 90 into a thunk that saves rax..r11, flags and
 *    xmm0..xmm5, calls rc_pick(object, site) and returns the chosen slot's
 *    value (the shadow universe or manager of view point 1, or the second
 *    shadow universe / manager at view point 2) in the load's register;
 *  - the camera-cluster call 0x83f2ff and the active-camera call 0x8ab40a get
 *    the object through their stubs (mov r8, r12 / mov rcx, r12);
 *  - UniverseFrameUpdate's highway parameter (one controllable per frame,
 *    0x9fe2e0/0x9fe337): X4's block sets view point 1's highway, and the first
 *    stub sets every other stand-in's highway before it, the same way (below,
 *    'every player's highway frame'), so each highway that holds a slot ship
 *    is set in every frame, as X4 sets its one player's.
 * Every player's highway frame (3 Dec, the user's 0.25.2 game as player 3: riding
 * superhighways stuttered a lot, and highway ships flashed in the map).
 * A highway's frame is its spline position at its parameter (Highway::GetLocalTransform
 * 0x5f79f0 adds +0x570), and the ships in it are posed relative to that frame. Until
 * now the stand-ins took UniverseFrameUpdate's one controllable by turns, one per tick
 * (tick % (2 + further stand-ins)), so a player's highway frame stayed put for one or
 * two ticks and then jumped two or three steps of the ride (1-1.4 km at 11-14 km/s)
 * along the tube, and every ship in it jumped back by as much in the highway's frame
 * while its world position went on smoothly. The user's log: three view points in
 * three sectors (standins=3, alternations +800 per 600 ticks) and exactly 200 jump
 * resets per 600 ticks of the own-ship prediction for each riding player (one per
 * turn: the predictor works in the parent's frame; each reset drew the step frames
 * 0, 1, 2 steps apart: 30 % of the frames stood still), 191-248 with two stand-ins.
 * The render's interpolation of the camera zone's children (lockstep_render_display.h
 * stage 3) drew the highway's other ships across the same jumps. Now the first stub
 * (0x9fe2e0) runs X4's own block for each further stand-in in turn before X4 runs it
 * for view point 1 (rc_hw_others): the stand-in's controllable, its class-0x33
 * ancestor (the highway) when its attention is 8 or more, the controllable's
 * controller (+0x200) slot 6's pose at the thread's game time, its z clamped to
 * 0..1, 0x5f7a50(highway, parameter); a highway already set this frame is skipped.
 * Simulation, identical on every client (the latched stand-ins, the simulation's
 * time). Status highway_others= (settings made).
 * In one sector both view points answer as view point 1 (one parameter per
 * highway, one camera per traffic test). Two stand-ins only, for any client count:
 * view point 2 is the first view point in slot order in another sector than view
 * point 1's, else the second, so 2..N ships in one other sector are covered by
 * whichever comes first. A view point in a third sector gets no scene (no physics
 * near it), no camera-centred traffic and no highway parameter, the same on every
 * client: status uncovered=ticks/now counts it. Asteroid fields stay on view point
 * 1: U::Regions::RegionManager keeps a single holder (the camera's sector,
 * 0xeea8a0 -> 0x490040), a changed holder unloads the regions (0xeeb530),
 * and region content exists only in that holder's sector, so alternating
 * would unload and regenerate both sectors' fields every tick; a second
 * sector's fields need a second RegionManager. Field::vfunc10 removes only
 * that content; EffectField/VolumetricCloudField (player object near) the same.
 * Effects (with the effects group, 24 Nov): EffectObject creation 0xd717a0 culls a short-lived, non-persistent
 * effect farther from the camera than its visible distance (0xd723e8: 0x9fcb90, the camera's GetOffset; the effect's
 * position at [rbp-0x80]; counters 0x6adfd28/0x6adfd2c), and the effects group answers that camera with view point
 * 1's stand-in on every client. So no muzzle flash, impact or short explosion near a player 2..N away from player 1
 * was ever created, on any client, and with it no sound: a shot's sound is its launch effect's element (live,
 * one X4 as player 2 in Sol, 24 Nov: 214 creations in 8 s of firing, 199 culled; 19/8 without firing). With the
 * policy the call 0xd723e8 goes through a stub (mov r8, rbp: 0xd717a0's frame; X4 has the effect's owner in r9 from
 * 0xd723d9) to rc_effect_camera: an owner that lies in a seated player 2..N's ship (its guns, its hull) answers the
 * effect's own position (never culled: in stock the player's camera is at its own ship); else an owner in another
 * view point's sector answers that stand-in camera's GetOffset (0x97a300, as 0x9fcb90 does); else X4's 0x9fcb90
 * (view point 1's stand-in). Identical on every client: the slots' seats and the latched view points are the
 * simulation's. Status effect_policy=calls/own/stand-in/near/first.
 * Every player's surroundings (2 Dec): one stand-in per sector left out an effect of another object in a sector
 * with two or more players far from the one the stand-in follows: NPC fighters fighting 1-2 km from player 2 while
 * player 1 sat 60 km away in the same sector (render_parity, --solo 2 run of 2 Dec: 25.0 of 25.7 effect creations a
 * frame culled at the battle against 9.1 of 20.9 for player 1 at the same spot; their muzzle and impact sounds
 * missing, client 2 13 dB quieter). Now the effect's camera is the latched view point of the owner's sector
 * nearest to the effect (rc_effect_nearest): its transform in the owner's frame at the effect's own time (0xd717a0's
 * seventh argument, [rbp+0x3f0], what X4 hands GetOffset in xmm2), from GetTransformRelativeTo 0x3db8a0 as
 * GetOffset computes a stand-in camera's (anchored at the view point, its own PosRot the identity). So an effect is
 * created when it lies within its visible distance of any player of its sector, as stock X4 creates it near its one
 * player; near= counts the answers of a view point other than view point 1, first= those of view point 1. Simulation
 * state (the effect objects are), identical on every client: latched view points, their transforms, the effect's
 * time and position. No latch or no view point in the owner's sector: the stand-ins and X4's camera as before.
 * The rule of 1 Dec (0.24.1, rc_effect_shared_sector: an effect in view point 1's sector never culled while a
 * seated player 2..N's ship was there) is replaced by this one: it made every short effect of that sector, also
 * those far from every player, and covered view point 1's sector only (not players 2 and 3 in a sector without
 * player 1, nor a player on foot).
 * Effect distance (with the effects group, 3 Dec): the cull's visible distance is the player's "Effect distance"
 * setting (X4's settings object [0x6cf1910], +0x24, 0.0..1.0): 0xd715e0 loads the settings and 0xd715fe reads it, as
 * (100 + 4900 * setting) x the effect's own, or a named effect's distance x setting, kept on the effect (+0x80/+0x84);
 * nothing else of X4 reads that field. A player whose setting differed culled other effects, and an effect that is
 * created draws placement RNG inside a due event's delivery (lockstep_event_rng.h): the live desync of game
 * 1c48af2a (0.25.1, 3 Dec) is one player with 0.30 against the host's 0.50 (121 fewer drawing deliveries by tick
 * 27920, the first census split at 30600). The options menu writes the field at any time (the slider, a graphics
 * preset, restoring the defaults), so a launcher-side value cannot hold it. Now the site loads the page's fourth slot,
 * a settings stand-in whose +0x24 is RC_EFFECT_DISTANCE (0.5, X4's value for a profile without the setting): the
 * simulation creates every client's effects at that one level, the player's own value stays in X4's settings (menu,
 * config) and no longer reaches the simulation. Status effect_distance=simulation/own.
 * The load window: the site is in from the install, after the first admitted frame, but the session's save loads
 * before that, and an effect made then keeps the visible distance of the player's own value (0.25.2 held the
 * simulation from tick 1 only: the 0.30 replay of 1c48af2a still parted from the host at tick 9140). So the effects
 * group's arm, which runs before the load, puts RC_EFFECT_DISTANCE into X4's own field and keeps the player's value
 * (rc_effect_hold); the install gives it back once the site reads the stand-in, unless the menu set another value
 * meanwhile, and rc_restore gives it back when the session ends before the install.
 * Policy rows (native_gate_viewpoint_policy_rows = ticks, diagnostic): one row
 * per policy decision while the tick is within the limit: tick, site (the
 * rc_sites index, 0x100 + call index for the camera-cluster/active-camera
 * stubs), the choice, the object's portable key and runtime ID (a mass
 * traffic object: its zone's) and the thread (mover=1 MoveWorker, 2 main
 * thread, 3 any other: the mass traffic pass, a job or render thread). cam-C1f:
 * picks= parted by 3/3 at tick 93 (client 2 one extra 0x8ab1e0 and one extra
 * 0x83ef20 camera test, all view point 2) and MASS_TRAFFIC's first spawn
 * draws came at tick 93 on client 2 and 96 on client 1, with different
 * schedules after; the rows name the object and site where the two clients'
 * mass traffic near view point 2 first differ. Status: site_picks= (per policy
 * site, table order).
 * cam-C1g (rows): only zone 0x4d4 (zone003_cluster_01_sector001, view point
 * 2's) differed: its traffic object's 0.2 s update (0x8ab1e0's camera step,
 * last update +0x248, first one at activation: +0x248 starts at -1.0) ran at
 * ticks 88, 100, 112 on client 2 and 89, 101, 113 on client 1, so the zone's
 * traffic was activated one mass traffic pass earlier on client 2. A zone's
 * traffic is activated by the pass when 0x83ef20(zone, 1) finds it within
 * 150 km of the camera (0x82ed50 work item, 0x8aacb0 sets +0x1d0). That test
 * (0x83f26f -> 0x3e35d0) and the lane camera (0x8ab419 -> 0x979ef0) take the
 * positions from the published component view caches (0x3dde10 /
 * 0x979ef0: g_ComponentViewCacheIndex off the MoveWorker), the render's
 * double-buffered copies, not the simulation's transforms. Suspected: for
 * view point 2's sector, which no client renders, the cached transform of the
 * moving ship is not the same frame's on both clients, so the 150 km crossing
 * lands one pass apart. With the policy the two calls go through stubs: for
 * view point 2 they compute from the simulation's transforms at the pass's
 * game time (U::Component::GetTransformRelativeTo 0x3db8a0, TLS+0x300; the
 * sync pass runs while the MoveWorker is parked): the zone test as the zone's
 * minus view point 2's position in their common cluster (only the length is
 * used), the lane camera as view point 2's transform in the frame zone (the
 * stand-in sits at its origin). View point 1 keeps the original calls. With
 * policy rows both log their result (site 0x103 zone test, 0x104 lane camera,
 * pos= the vector) for every view point.
 * cam-C1g3: the zone test's vectors now agree on both clients (key 4d4 at tick
 * 100: 68625.5,-29999.9,-37723.7, about 84 km), yet zone 4d4's traffic object
 * was switched on (its first 0x8ab1e0 camera step) at tick 88 on client 1 and
 * 90 on client 2. The switch-on: per pass, for a zone within range,
 * 0x82ed50(network, 0) takes the first inactive traffic object of the network
 * (+0x40, else the list +0x48, count +0x370) and calls 0x8aacb0, which builds
 * its lane network (0x8ad220) and sets +0x1d0 when that succeeds; a failed
 * build that leaves +0x228 set moves the object to the end of the list. The
 * build starts from the zone's objects that have cached waypoints (0x8afaf0:
 * ComponentFilterByHasCachedWaypoints -> object slot 670), and a station's
 * waypoints come from its loaded model. Suspected: those are ready at a
 * wall-clock time (asynchronous asset loading, like the nav octrees of
 * native_gate_nav_octree), so the build succeeds one or two passes apart.
 * Activation rows (policy rows): site 0x105 the pass's call 0x82ee9e, 0x106
 * and 0x107 the traffic update's two (0x831a54, 0x831ab9), each with a= the
 * object's +0x1d0 before and b= after (and +0x228 as pend=); site 0x108 the
 * build's object collection (0x8ad25d -> 0x8afaf0) with a= the number of
 * objects with cached waypoints it found. The key is the traffic object's
 * zone.
 * shape_refresh: st3-P15L/P15B (3 clients, clients 2 and 3 anchored in other
 * sectors): fighters near client 1's camera took collision damage on client 1
 * alone, motion equal everywhere; the physics trace (scene A: the same 37
 * bodies, BodyIDs, masses and velocities) parts on the compound child poses
 * (shape, tick 2, client 1 alone) and Jolt's shape-changed flag (flags). Each
 * step XPhys::Scene::Step 0xba600 calls Body_UpdateShape 0xbff80 per body,
 * which calls 0xc2c00(holder = record+0x20, owner, force): once the holder's
 * due time (+0x28) has passed (or for the player's own chain) it moves every
 * compound child to its part's current pose (NotifyShapeChanged) and sets the
 * next due time to now + 0xc2810(holder, owner). That interval reads the
 * published component view caches (render-side, current only where a client
 * renders): the player object's and the body's class-0x58 ancestors through
 * the cached parents (another sector: 5 s), and the body's position relative
 * to the player's class-0x49 ancestor (0x9fc7b0 -> 0x3dde10); then
 * clamp((distance - size) / size, 0.5, 5) - Random::FloatState(TLS+0x318, 0.1)
 * with size the compound's bounds diagonal. Where clients render differently
 * the children move at different steps and the thread RNG draws differ. With
 * this group:
 *  - the interval call (0xc2dac) goes through a stub to the same rule on the
 *    simulation: +0x70 parents, GetTransformRelativeTo at the thread's game
 *    time in the common sector, measured from the nearest view point latched
 *    in the body's sector (rc_frame; no view point: the player object's
 *    class-0x49 ancestor), exact square roots; the macro flag (0x7ad890, +0x278:
 *    0 s) and the bounds (shape slot 3) stay native, the draw (native FloatState)
 *    takes a word keyed by the tick and the object's portable key instead of the
 *    frame's: sc-h103b's word differs between clients by one draw on 46 of 1800
 *    ticks after the last script row, and in sc-dw108a this is the only group with
 *    the draws to account for that, 4626 of 13411 frame-level draws, while a draw
 *    of the frame's word makes one refresh's jitter every later consumer's in the
 *    frame and each due time depends on what drew before it in the step;
 *  - Body_UpdateShape's call (0xbffb7) goes through a stub that, at the first
 *    call per body record of an object key (saved or created) after the
 *    install, sets the due time to the thread's game time, so the due times set
 *    while loading (per client) give way to one refresh at the same step on
 *    every client. Per record, not per object (rk10, 25 Nov, continues of the
 *    periodic save c3-t18300): an object has a holder per body record (its main
 *    +0x260 and second +0x268 record, and others such as the sensor body of a
 *    build module); keyed by the object alone only the first record called was
 *    aligned. Station BHC-891's build module 0x3f4bd (buildmodule_ter_ships_m_
 *    dockarea_01, next to player 1) has a third record, a sensor with one child
 *    whose loading-time pose lay 67.8 km off; its refresh kept the loading-time
 *    due time, came at tick 2 on one client and later on the other, and its
 *    NotifyShapeChanged moved the body to the module (the centre of mass of the
 *    refreshed child): PHYSICS_BODY pre apart from tick 2, CONTACT_ORIENT apart
 *    by 300, the relay at 1389 in half the boots. The record (0: +0x260, 1:
 *    +0x268, 2: another) goes into the table key (rc_shape_record_key).
 * Status: shape_refresh= the two stubs' calls, aligned=, unmapped= (no key: the
 * due time stays), near= / far= intervals, shape_native= (before the first
 * latch). The key table is insert-only (RC_SHAPE_KEYS); full stops the gate
 * (reason 165).
 * mining: AI mining's region object search 0x7884a0 (from
 * Scripts::FindRegionObjectWithYieldInSectorAction and 0x7880c0) returns
 * nothing when the region's class-0xf (Cluster) ancestor is the player
 * object's (found through the player's cached view-cache parents) and the
 * cutscene camera, else the player camera, is within 50 km (2.5e9 squared) of
 * the requested position (the camera's bank transform in the caller's frame,
 * 0x979ef0): so each client's camera picked the AI miners' asteroids. With
 * this group the block from the player load (0x78854a) to the answer is a
 * jump to a thunk (rc_jump_stub_bytes) that calls rc_mining_near(cluster rdi,
 * position r13, frame rsi) and resumes at 0x788720 in the state of the
 * native no-reference path (bl the answer, r12d 2, r14d 0x17 also in the
 * frame's +0x1e8, [rsp+0x60] 0): near when a view point latched in that
 * cluster (rc_frame, its +0x70 parents) is within 50 km, from
 * GetTransformRelativeTo at the thread's game time in the cluster, the
 * position taken in the frame (translation and rows); a frame outside the
 * cluster answers not near (counted foreign). The same group routes the
 * Crystal pass (0x73f3e0, from Crystal::vfunc9): for an object of the sector
 * whose crystal is due it respawns the crystal (0x9082c0: kill, reason 0xd,
 * then Random::U64 picks the replacement from a list and spawns it at the same
 * spot) only when the object is more than 3 km from the camera (0x73f6a3 ->
 * 0x3e3a60, squared distance against 9e6): each client's camera decided which
 * crystals respawned, and drew the thread RNG. Its distance is now the squared
 * distance to the nearest view point latched in the object's sector (none:
 * 3e38), so a crystal respawns only out of every player's sight; the call is
 * counted by thread with the respawns allowed (status crystal=). Stop reason
 * 166.
 * field_fill: the RegionManager keeps generated content as records by cell (store
 * DAT+0x60: entries {+0x10 tree field -> list of 0xa0-byte nodes, record at +0x10,
 * consumed flag +0x90; +0x8a0 tree of dirty fields; +0x8e0 the cell's zone, 0x785db0 at
 * the cell's centre from 0xee7290; +0x8f0 lock}), drawn as instances. They become real
 * objects in the render pass: Zone::vfunc693 0x8429a0, per view, zone attention >= 8 ->
 * 0xeeb650 tests each node of an active field against the view; a node within the
 * field's radius (the table Field::vfunc10 removes by) and the view's camera being
 * g_Universe+0x3d0 goes into the field's pending tree (+0x50, under +0x20, keyed by the
 * cell's zone), and Field::vfunc10 calls slot 21 for the pending ones in the next
 * Region::Move. So each client's real camera decided which field objects exist.
 * reg-tour: slot 1 warped to cluster_31_sector001 at tick 150; client 1's camera renders
 * it, client 2's stays in Argon Prime, and at tick 156 client 1 alone made 46 U::Asteroid
 * (0xedee30 -> 0xedfaf0 -> the factory; REGION_RNG draws 232 against 84, inside
 * Region::Move; next= 138 apart with their shapes), then the pool (0xedfaf0 keeps removed
 * ones, parent 0) and everything after diverged. Any player near a field does this.
 * The site's universe load (0xeec6f0) reads the shadow universe, whose camera is the
 * stand-in, so the render pass never inserts. 'view' fills instead at rc_frame (slot 6,
 * MoveWorker) from view point 1, the holder of the region content and the centre
 * Field::vfunc10 removes around, entries in store order: the dirty fields refreshed
 * (0xee6a80, which sets the nodes' ware and yield the AI's search reads; the render
 * pass's call now does nothing, so no client's render pass does it first), then with the
 * same zone tests (not class 0x33, attention >= 8) and the cell's zone active, each
 * field's list in order: a node within the radius is inserted as natively and freed at
 * once (natively it stays flagged until the client's next render pass, and the AI's
 * search does not look at the flag). 'views' (2 Dec) takes the nodes near every latched view point whose zone takes them,
 * each entry in its cell's own frame, and Field::vfunc10 keeps what is near any of them (rc_fv_gtr); with field_stores the
 * cells around players 2..N exist too. The tree walks fields by pointer, so a field's
 * decision may not depend on another's: a field takes nodes only while its pending tree
 * is empty, one cell per pass, because Field::vfunc10 walks pending by zone pointer and
 * two cells' nodes would spawn in a per-process order. The refresh walks its dirty fields
 * by pointer too and 0x78a690 draws the thread word when several resource areas fit, so
 * that call runs on a word keyed by the node's position. A node outside its cell's box is
 * left to slot 21, which finds or makes its zone. 'block' only closes the render pass's
 * insert (no field objects from views at all), to tell the two apart in a run. With 'view'
 * view points 2..N make no field objects and none are removed for them: one RegionManager,
 * see below ('views' and field_stores since 2 Dec).
 * traffic_views: mass traffic becomes real ships in the render pass. Zone::vfunc693 0x8429a0
 * (per view of each rendered zone) calls 0x82f1e0(network, zone, view) for a zone with a traffic
 * network (+0x4f0); for every traffic object that calls 0x8aba40(object, view, player view, time),
 * which, when the view's camera (+0x90) is the player camera (0x82f224: the cutscene manager's
 * +0xb0, else 0x82f23c: g_Universe+0x3d0), puts each member within the distance setting
 * (DAT_146cf1538+0x5358) of the view, inside its lane window, into the object's pending tree
 * (+0x290, 0x91eec0); U::Zone::Move's temp-component update 0x8be450 then makes it a real ship
 * (0x8bfb40 -> MassTrafficBehavior::vfunc20, ship, weapons, engines, AI script). So each client's
 * camera decided which mass traffic ships exist. reg-tour4 (caller rows every tick): the first
 * difference at 208, one ship (15 component rows, all through 0x8be450 -> 0x8bfb40) on client 1
 * only, whose camera follows slot 1 through the tour while client 2's renders slot 2's sector;
 * the policy rows show the render pass's zone tests (0x83ef20 sites, every 60 ticks) on the
 * zones each client renders. With this group both loads read the stand-ins: the view's camera is
 * never the stand-in camera, so no view makes a mass traffic ship real; the rest of the render
 * update (instances, the collision filters of ships already real, 0x8c0180) is unchanged.
 * Ships the simulation asks for (0x8bd190 from Zone::Move) still become real. Cost: a mass
 * traffic ship near a player stays mass traffic (no target, no collision), on every client.
 * Residual: 0x8c0180's filter updates for real traffic ships still run only in rendered zones.
 * xs_detail: ShipExtraSmall::vfunc876 0x7e5310 (WantsPhysicsBody's slot 876
 * for XS ships, attention above 8) keeps a body beyond 2 km of the player
 * when IsExternalViewActive (0x7e5412 -> 0x9fc0e0) and the ship is within
 * 2 km of the camera (0x7e541e -> GetCachedDistanceSqToCamera 0x3e40a0): so
 * XS ships near each client's camera had bodies on that client alone. With
 * this group the external view answers yes and the distance is the squared
 * distance to the nearest view point latched in the ship's sector
 * (simulation, as above; none: 3e38): every XS ship within 2 km of a player's
 * ship keeps its body on every client. In a stock session (the virtual
 * players' per-slot view, lockstep_pilot_stock_view.h: vpl_slot_count > 0) the
 * three camera-side inputs follow the slots' replayed records instead: the
 * soft target call (0x7e5346 -> 0x9fcd70, the ship moved into rcx by its stub)
 * answers the ship when it is some slot's soft target (portable IDs; a part of
 * the ship as target does not match), the external view answers whether any
 * slot is in external view, and the distance is the squared distance to the
 * nearest such slot's ship in the ship's sector. The player terms (0x3e1d00,
 * 0x55aeb0) stay the canonical player's. Stop reason 167.
 * sound_rng: sc-dw108a's frame-level draws include eight XSfx stacks: engines
 * (U::Engine::vfunc1025 -> 0x3e7ee0), attention (U::Positional::vfunc868), effect
 * creators (0xd798a8), speech, Lua::PlaySound. All pass 0x14e8ec0 -> 0x14eed60 (its
 * only caller), which draws at two calls, both presentation (pitch, sample choice):
 * FloatState on TLS+0x318 at 0x14eefdf and 0x14f2550 (Random::I32 inside) at 0x14eeee5.
 * Whether a sound starts is the client's: local input, sound voices, the UI. st-C2Ra:
 * keyed ship scopes draw 20 at a time on one client only at ticks that differ between
 * clients (client 2 at 128, 218, 233, 248; client 1 at 263, 268, 273, 283), the static
 * candidate being PlayerController::vfunc33's manual-flight branch into this path; a
 * draw there moves every later draw of that scope, one at frame level every later
 * consumer of the frame. Both calls go through stubs: the float call draws from a
 * private word, the choice runs with TLS+0x318 holding one and puts the caller's back,
 * also when an exception unwinds. The words are seeded from a call counter, never the
 * simulation's, so a sound consumes no simulation draw whichever client plays it. It
 * covers what native_gate_ship_sound_rng covers (slot 1143) and everything else.
 * Its two calls need no stand-in and no pass runs them, so they go in at the first join
 * point whatever the stand-in (RC_EARLY_GROUPS): the gate tick before the first admitted
 * frame, the MoveWorker parked. Written with the others after frame 1 (until 25 Nov),
 * frame 1 ran them native: rk15, a two-PC continue from c3-t18300, split at tick 1 (the
 * census motion part) on every try. The PC's client made 261 draws at frame level before
 * the probe's update, the last one a UI sound of the load (Lua::PlaySound 0xb13210 ->
 * 0x14e94b1 -> 0x14eed60 -> FloatState at 0x14eefdf); the laptop, whose X4 starts no
 * sound at all (sound=0/0 for the whole session), made the first 260 alike and not that
 * one, so every later frame-level draw of frame 1 came one step apart (its probe word
 * was the PC's 260th). That one is the visible part: with the calls written before frame
 * 1, 117 sound starts pass them before the probe's update of frame 1, the rest inside
 * keyed scopes whose words they moved on the PC only. Seen in every two-PC log since rk7
 * (tick 1: 233/234, 227/228, 276/277, 260/261), harmless from c3-t18000 and not from
 * c3-t18300. Solo X4 of this PC from c3-t18300 with the early calls: frame 1 has 260
 * frame-level draws and the laptop's tick-1 word, census state and tick-2 body pose.
 * Status: sound=float calls/choice calls; sound_early=the join point's tick/the joins
 * that found the MoveWorker running ('-' before).
 * camera_probe (diagnostic): pass-through stubs that count, by thread
 * (MoveWorker, main, other), the camera reads of the highway scene's anchor
 * walks (0x9f9da0 from HighwayScene
 * 674/684, HighwaySceneController and HighwayShipController 6/7, 0x5ec543,
 * 0x5ef2c0, 0x5f1110), HighwayBooster::vfunc779's two camera vectors
 * (0x5ec3d1 -> 0x3e35d0, 0x5ec414 -> 0x3e3d80) and Zone::vfunc921's camera
 * offset (0x8408a0 -> GetOffset). Two clients' counts name which of them run
 * in the simulation and depend on the camera. st3-P15M: only Zone::vfunc921
 * ran (MoveWorker, 981 calls on client 1, 6 on clients 2 and 3); it is the
 * HUD's line-of-sight test (callers UI::ICom::VisibilityData::IsObstructed and
 * Scene::vfunc921; camera offset, GetTransformRelativeTo and ray queries 0x8401f0
 * -> 0xbc4d0, no draw), cached per object for the HUD only: presentation.
 * Stop reason 168.
 * highway_rows (diagnostic): sc-highway87a (slot 1's ship, the only view point,
 * in highway02 0x72e of cluster_14_sector001 from tick 1093 to 1694; highway
 * group on) parted in one object: the Argon frigate 0xa214c (Patrol order,
 * NavigationController), equal at 900 and different at 1200, while it rode
 * the sector's other highway (highway01 0x72a, ticks 1154 to 1654) at
 * attention 7. In full-G2, full-G8 and sc-missions70a (same snapshot) it rides
 * highway01 from 1154 to 1607 at attention 5 and stays equal. It is not the
 * highway scene's traffic: HighwayShipController and HighwaySceneController
 * (the camera probe's walks) move the HighwayScene and the effect objects the
 * effect movement factory 0xd64820 (EffectObject creation 0xd717a0, 0xd708b0)
 * and the macro movement factory 0xd67970 build; per-tick walk and stub counts
 * were identical on both clients, whose cameras follow the same ship. A ship in
 * a highway moves in the highway's frame, whose spline parameter (+0x560;
 * +0x570 the spline position at it) 0x5f7a50 sets from two places:
 * Highway::vfunc674 for a highway with attention 5..7 in the player object's
 * sector, from the spline point closest to the camera's GetOffset relative to
 * the highway (0x5f4d7a -> 0x97a300; with the highway group the stand-in at
 * view point 1), call 0x5f4fee; UniverseFrameUpdate for the highway with
 * attention >= 8 that holds the camera anchor's controllable, from that
 * controllable's controller (0x9fe3fd). The census does not cover the player
 * ship's own state (its controller is not a NavigationController: flags 8), so
 * a difference of the view point's position would first show in a covered ship
 * moving in such a frame. With this group the three calls go through stubs that
 * call the originals unchanged and, for ticks from .. from+ticks-1, record one
 * row each: tick, site (offset / move / frame), thread class, the highway's
 * portable key and attention, its parameter before the call (bits), and the
 * GetOffset translation (x, y, z, w bits) or the new parameter and the spline
 * position it set (+0x570..+0x578, bits). Two clients' rows name the first
 * input that differs. Stop reason 169. sc-highway94a: all 4075 rows identical
 * on both clients, so the parameter and its inputs are not the difference.
 * highway_speed: sc-highway94a's motion watch of 0xa214c parts at tick 1154,
 * when the ship enters highway01 at attention 7 and gets a
 * HighwayFlightControlModel (0xe87cf0 -> vfunc8 0xeb07a0): model +0x80 is
 * 0.00844616 on client 1 and 0.0294471 on client 2, with target, reference and
 * path equal; the pose's z and z velocity part from 1155. +0x80 is an AI ship's
 * tube speed jitter: the ship's runtime component ID (+8) through one PCG step
 * (id * 0x5851f42d4c957f2d + 0x14057b7ef767814f, ror 30, low word * 2^-32)
 * times the tube's aifactor speed (0.05 for local highways), and runtime IDs
 * differ between processes (IDs 0x5bcd0 and 0x5bcd9 reproduce both values to
 * the float). With this group the jump at 0xeb0a2c (the multiplier's load)
 * replaces that ID with the ship's portable key before the same PCG step
 * (rc_hw_speed_seed); a ship without one (its creation frame) seeds 0, on every
 * client. A model built while loading keeps its native seed until the ship's
 * next model change (snapshot 005 has no ship in a highway at tick 1). The
 * player branch (+0x80 = 1) and the acceleration factor stay native. Status:
 * highway_speed= keyed/unmapped. A failed check stops the gate with 165.
 * sc-highway97a (keyed +0x80, equal on both clients) still parts at 1155: x and
 * x velocity. The flight step vfunc14 0xeb0b70 seeds two more draws from the same
 * ID: the lateral wobble (0xeb0f19: FloatState on a local state set to the ID, for
 * period and phase) and the bump's sign (0xeb1092: ID as a double times the bump's
 * start time, one PCG step). The same group replaces both with the key.
 *
 * Mechanism: a private page near the image holds two pointer slots, a stand-in
 * cutscene manager (+0xb0 = stand-in camera) and a shadow universe (+0x230 =
 * viewpoint, +0x3d0 = stand-in camera). The listed mov r64,[rip+d32] loads of
 * 0x3d19900 read the manager slot, the listed loads of g_Universe (only used
 * for +0x230/+0x3d0 there) read the universe slot, and three e8 calls (0x9fc950
 * camera zone, 0x9fcad0 camera sector, 0x9f9eb0 active camera; their other
 * callers, Highway::vfunc943 and LookAtPlayerController, stay native) go
 * through jmp stubs on an executable page to replacements that answer for the
 * stand-in and otherwise call the original. The stand-in camera: both view
 * banks parented to the viewpoint with one cached identity entry, anchor and
 * +0x778 the viewpoint, mode 1 (anchor-relative), identity local PosRot, so
 * every reader sees a camera at the viewpoint's origin. Two stand-ins alternate;
 * the manager and universe pointers are swapped in slot 6 of every admitted
 * frame (rc_frame) while the synced passes are parked and the simulation is not
 * running. Without a viewpoint the manager's camera is NULL, the shadow universe
 * holds the live player object and player camera, and the replacements call
 * the originals (counted, native_frames=). One viewpoint (the native code has
 * one camera): with several players these follow pilot slot 1.
 * Arming (before the first admitted frame; needs the pass join, i.e.
 * native_gate_mass_traffic or native_gate_region_pass) checks the pins
 * (SHA-256 with our displacements read as the originals) and allocates the
 * pages. The sites are written at the gate tick after the first rc_frame, right
 * after the synced passes are joined (rc_join_point, main thread): the
 * MoveWorker is parked in its frame-start wait and no armed group's pass runs,
 * so nothing executes the patched code. They are written for every armed group
 * at once by CAS of each aligned 16-byte block a displacement touches (several
 * straddle two blocks). The pass kicked by the last loading frame is not joined
 * before the first admitted frame (cam-B8: busy at the first frame), so if a
 * pass is still running the install waits for a later gate tick (counted,
 * install_waits=, at most RC_INSTALL_WAITS ticks, then stop) and install_tick=
 * names the frame. sound_rng (RC_EARLY_GROUPS) goes in earlier, at the first
 * gate tick that finds the MoveWorker parked (sound_early=). Every gate tick re-checks sites, slots and pins (stop
 * reason 165). Stop withdraws the stand-in at once and restores the sites if no
 * pass runs, else reports not restored. Pages are never freed. */
#define RC_CUTSCENE 0x3d19900u
#define RC_UNIVERSE 0x3d198f8u
#define RC_PAGE_SIZE 0x16000u   /* 0xa000 for stand-ins 0..3, 0x3000 for each of 4..7 (RC_K_BLOCK) */
#define RC_STUB_SIZE 0x2000u
#define RC_STOP_REASON 165u /* 130 until 1 November 2026 (the runtime IDs'); docs/LOCKSTEP-REGISTRY.txt */
#define RC_MANAGER 0x100u   /* stand-in cutscene manager on the page; +0xb0 its camera */
#define RC_SHADOW 0x400u    /* shadow universe; +0x230 the viewpoint, +0x3d0 the stand-in camera */
#define RC_CAMERAS 0x1000u  /* two stand-in cameras, RC_CAMERA_SIZE apart */
#define RC_MANAGER2 0x200u  /* second stand-in manager (scenes); +0xb0 the viewpoint-2 camera */
#define RC_CAMERAS2 0x3000u /* two stand-in cameras at viewpoint 2 */
#define RC_CAMERA_SIZE 0x1000u
#define RC_SHADOW2 0x800u   /* second shadow universe; +0x230 viewpoint 2, +0x3d0 its stand-in camera */
/* Stand-ins by index k: 0 view point 1, 1 view point 2, 2..7 the first view point of a third to an eighth sector
 * (native_gate_viewpoint_standins): their manager (+0xb0 the camera), shadow universe (+0x230, +0x3d0) and camera pair.
 * 0..3 keep their places in the first 0xa000 bytes; 4..7 (more than four players) follow, RC_K_BLOCK(k): the manager at
 * +0, the shadow universe at +0x400 and the two cameras at +0x1000. */
#define RC_K_BLOCK(k) (0xa000u+((k)-4u)*0x3000u)
_Static_assert(VIEW_MAX==8u && RC_K_BLOCK(VIEW_MAX)==RC_PAGE_SIZE,"one stand-in per view point");
static const unsigned rc_k_manager[VIEW_MAX]={RC_MANAGER,RC_MANAGER2,0x300u,0x5000u,RC_K_BLOCK(4),RC_K_BLOCK(5),RC_K_BLOCK(6),RC_K_BLOCK(7)},
    rc_k_shadow[VIEW_MAX]={RC_SHADOW,RC_SHADOW2,0xc00u,0x5400u,RC_K_BLOCK(4)+0x400u,RC_K_BLOCK(5)+0x400u,RC_K_BLOCK(6)+0x400u,RC_K_BLOCK(7)+0x400u},
    rc_k_cameras[VIEW_MAX]={RC_CAMERAS,RC_CAMERAS2,0x6000u,0x8000u,RC_K_BLOCK(4)+0x1000u,RC_K_BLOCK(5)+0x1000u,RC_K_BLOCK(6)+0x1000u,RC_K_BLOCK(7)+0x1000u};
#define RC_THUNKS 0x900u    /* policy thunks on the stub page, RC_THUNK_SIZE apart (after the calls' 0x20 each; 0x740 until 2 Dec) */
#define RC_JUMP_STUBS 0x1000u /* jump thunks (rc_jumps) on the stub page, 0x80 apart (0xe00 until 2 Dec) */
#define RC_MINING_STOP 166u
#define RC_XS_STOP 167u
#define RC_PROBE_STOP 168u
#define RC_HIGHWAY_ROWS_STOP 169u
#define RC_THUNK_SIZE 0xa0u
#define RC_BANK 0x2b0u
#define RC_INSTALL_WAITS 600u
enum {RC_OFF,RC_VIEW};
enum {RC_REGION,RC_FIELDS,RC_TRAFFIC,RC_EFFECTS,RC_EFFECT_ROWS,RC_HIGHWAY,RC_SCENES,RC_CONTEXT,RC_POLICY,RC_SHAPE_REFRESH,
      RC_MINING,RC_XS,RC_PROBE,RC_HIGHWAY_ROWS,RC_HIGHWAY_SPEED,RC_SOUND,RC_VIEW_SCENES,RC_FIELD_FILL,RC_TRAFFIC_VIEWS,RC_TRAFFIC_ROWS,RC_TRAFFIC_PASS,
      RC_FIELD_STORES,RC_REGION_SIM,RC_EFFECT_VIEWS,RC_FIELD_SCAN,RC_QUIET_CELLS,RC_GROUPS};
/* THE 9.00 ADDRESSES OF THE FIELDS WORK (2 Dec: region 'sim', region_sim, field_fill 'views', field_stores), one table
 * for a port to another X4 build: name, RVA in X4.exe 9.00 (SHA-256 19750a65...), what is there. The call, jump and pin
 * tables below and the code take these names; a port maps each row (and recomputes the pins' hashes). */
#define RC_FA_TABLE(X) \
    X(MANAGER,              0x6cf21e0u, "U::Regions::RegionManager *: its store +0x60 (active list +0xa0..+0xb0, lock +0xc8), Run's state") \
    X(RADII,                0x6cf2980u, "{begin, end} of the region radius rows (5 floats: value, -, -, radius, chunk)") \
    X(VIEW_INDEX,           0x38f4eb4u, "g_ComponentViewCacheIndex (the published bank)") \
    X(VIEW_INDEX_ALT,       0x38f4ee0u, "g_ComponentViewCacheIndexAlt (the bank of a thread with TLS+0x314 set)") \
    X(REGION_PASS,          0xeea8a0u,  "the region pass over one store (RegionManager::Run's)") \
    X(RSIM_SECTOR_SITE,     0xeea9c2u,  "0xeea8a0: call 0xcd350(the camera's bank parent, &sector, 1)") \
    X(CACHED_SECTOR,        0x0cd350u,  "the cached class-0x58 ancestor, referenced (through 0x3d91e0)") \
    X(RSIM_CLUSTER_SITE,    0xeeaa15u,  "0xeea8a0: call 0x490040(sector, &cluster, 0)") \
    X(CACHED_CLUSTER,       0x490040u,  "the cached class-0xf ancestor, referenced") \
    X(RSIM_POSITION_SITE,   0xeeaa3du,  "0xeea8a0: call 0x9fcc10(-, &position, cluster)") \
    X(CACHED_POSITION,      0x9fcc10u,  "the camera's cached position in a cluster") \
    X(CACHED_PARENTS,       0x3d91e0u,  "the cached ancestor walk (object +0xe0 + bank * 0x80)") \
    X(EFFECT_FIELD_MOVE,    0xee07c0u,  "U::Regions::EffectField::vfunc10 (Region::Move)") \
    X(EFFECT_DISTANCE_SITE, 0xee096du,  "0xee07c0: call 0x3e0e70(player, &point, region, 1, -, 0.0)") \
    X(CACHED_DISTANCE,      0x3e0e70u,  "GetCachedDistanceSqTo")     X(EFFECT_NEAR_BLOCK,    0xee0a40u,  "0xee07c0's near branch with rbx = the sector: 0x3dde10(-, -, rbx), FindZoneAt(rbx), CreateTempZone(rbx); rbx reloaded at 0xee0d59 (pinned, 0x320)") \
    X(GENERATE,             0xee7290u,  "an entry's generation (0xeea8a0 per entry)") \
    X(QUIET_WALK,           0xee7368u,  "0xee7290 from its work list's reset through its walk of the cluster's regions to the test of the list (pinned, 0x547)") \
    X(QUIET_BOUNDS,         0x7694b0u,  "a region's slot 0x1498: its bounds (half sizes, centre at +0x10) or the shared empty ones (pinned, 0x1b)") \
    X(QUIET_TRANSFORM,      0x3dde10u,  "the transform of an object from its published cache: (object, &out, NULL, 0)") \
    X(QUIET_LIST_LOCK,      0x3946a30u, "the lock of the regions' field lists (+0x288)") \
    X(ZONE_SECTOR_BLOCK,    0xee78d0u,  "0xee7290 from the entry's zone load (+0x8e0) to the sector test's end (pinned, 0x220)") \
    X(ZONE_SECTOR_SITE,     0xee799fu,  "0xee7290: test [rax+rsi+0x11c], 0x10000 (the cell zone's published cache)") \
    X(ZONE_SECTOR_WALK,     0xee79b0u,  "0xee7290: its cached parents walk to the class-0x58 ancestor") \
    X(ZONE_SECTOR_FOUND,    0xee7a6fu,  "0xee7290: the walk found a sector (rbx)") \
    X(ZONE_SECTOR_NONE,     0xee7a13u,  "0xee7290: the walk found none") \
    X(ZONE_SECTOR_UNTESTED, 0xee7aafu,  "0xee7290: no zone, or its cache not published: the entry kept untested") \
    X(ZONE_REMOVED_BLOCK,   0xee7b40u,  "0xee7290 from the holder cluster's load to the removed test's end (pinned, 0x2d0)") \
    X(ZONE_REMOVED_SITE,    0xee7df4u,  "0xee7290: test [rcx+rax+0x11c], 0x40000 (a tested zone removed in its published cache)") \
    X(ZONE_REMOVED_KEEP,    0xee7e05u,  "0xee7290: the entry's generation goes on") \
    X(ZONE_REMOVED_SKIP,    0xee9f3bu,  "0xee7290: the entry left without generation (pinned, 0x30)") \
    X(ACTIVE_PUSH,          0xee7d46u,  "0xee7290: an entry that got its zone onto the manager's active list (pinned, 0x60)") \
    X(VECTOR_INSERT,        0x0b2a30u,  "a std::vector<void *> insert at a position (the growth X4's push calls)") \
    X(FIELD_MOVE,           0xedc540u,  "U::Regions::Field::vfunc10 (Region::Move)") \
    X(FV_OFFSET_SITE,       0xedc629u,  "0xedc540: call Camera::GetOffset 0x97a300(camera, &offset, time, zone)") \
    X(CAMERA_OFFSET,        0x97a300u,  "Camera::GetOffset") \
    X(FV_GTR_SITE,          0xedc734u,  "0xedc540: call 0x3db8a0(object, &out, time, zone, 0), the stub takes the field (mov r8, rsi)") \
    X(GTR,                  0x3db8a0u,  "U::Component::GetTransformRelativeTo") \
    X(FV_FACTOR,            0x2cbe600u, "the 1.0201 Field::vfunc10 multiplies the radius' square by") \
    X(FS_RUN_BLOCK,         0xef3133u,  "RegionManager::Run's pass block (pinned, 0x152)") \
    X(FS_RUN_SITE,          0xef325eu,  "RegionManager::Run: call 0xeea8a0(manager+0x60)") \
    X(FS_REMOVED_SITE,      0xef324au,  "RegionManager::Run: call 0xef2e90(manager), the removed fields") \
    X(REMOVED_FIELDS,       0xef2e90u,  "the removed fields' pass") \
    X(FS_GENERATE_SITE,     0xeeb350u,  "0xeea8a0: call 0xee7290(entry, &centre, &list, sector, &regions, size, flag)") \
    X(FS_GENERATE_LOOP,     0xeeb2a0u,  "0xeea8a0's entry loop (pinned, 0xc0)") \
    X(FS_EXCLUDE_SITE,      0xee9029u,  "0xee7290: call 0xeed4c0(store, a, b, c, size, &position, d), a big object's exclusion") \
    X(FS_EXCLUDE_CALLER,    0xee8fc0u,  "0xee7290 around that call (pinned, 0x80)") \
    X(EXCLUDE,              0xeed4c0u,  "the exclusion of the smaller levels' cells") \
    X(FS_RETURN_SITE,       0xedca2fu,  "0xedc9a0: call 0xeed700(store, field, object, cluster)") \
    X(FIELD_REMOVE_OBJECT,  0xedc9a0u,  "a field's object removal") \
    X(RETURN_RECORD,        0xeed700u,  "an object's record back into the store cell holding it") \
    X(STORE_NEW,            0xeea060u,  "a store's construction (0x90 bytes)") \
    X(STORE_UNLOAD,         0xeeb530u,  "a store's unload: its entries reset, then its active list (+0x40) emptied") \
    X(ENTRY_FIELD_OUT,      0xee66a0u,  "an entry's removal of one field") \
    X(SCAN_SETUP,           0xee908fu,  "0xee7290: the cell's centre and half extents into the candidate loop's registers and frame (pinned, 0xa1)") \
    X(SCAN_LOOP,            0xee917au,  "0xee7290's candidate loop from its counter's reset through the density test (pinned, 0x1be)") \
    X(SCAN_SITE,            0xee92ffu,  "0xee7290: call 0x768f40(region, &position), the stub takes the frame and the field (mov r8, rsp; mov r9, r13)") \
    X(SCAN_TAIL,            0xee9ddfu,  "0xee7290: the loop's tail (the counter's step, the registers' reload, the chain state; pinned, 0x36)") \
    X(SCAN_FIELD_LOAD,      0xee8a0du,  "0xee7290: the draws' range 2.0 into xmm12, the field from [rbp-0x20] into r13 (pinned, 0xd)") \
    X(REGION_DENSITY,       0x768f40u,  "a region's density at a position: 1 without boundaries, 0 outside them, else the falloff") \
    X(FALLOFF_CONTAINS,     0x96e910u,  "the boundaries' containment: in an excluding one 0, in an including one 1, else 0") \
    X(TUBE_CONTAINS,        0x972880u,  "SplineTubeBoundary slot 6: the box around its spline (+0x128), inside it its group of capsules (+0x70)") \
    X(GROUP_TEST,           0x96e800u,  "a tube's group of capsules, slot 1: in an excluding shape 0, in an including one 1, else 0 (pinned, 0x103)") \
    X(SHAPE_CONTAINS,       0x5be660u,  "slot 6 of the cylinder, sphere and box boundaries: the shape at +8, its slot 1") \
    X(CAPSULE_TEST,         0x971440u,  "a capsule shape's slot 1: a +8, b +0x18, radius +0x28") \
    X(SPHERE_TEST,          0x970bd0u,  "a sphere shape's slot 1: centre +8, radius +0x18") \
    X(BOX_TEST,             0x970170u,  "a box shape's slot 1") \
    X(RNG_FLOAT,            0x14ddc90u, "Random::FloatState(&state, range): one step of the state, (float)(u32)state * 2^-32 * range") \
    X(FIELD_OFFSET_OWN,     0xeda3b0u,  "a field's slot 20 (its offset): the object fields' own (+0x1170)") \
    X(FIELD_OFFSET_NONE,    0xeda180u,  "a field's slot 20: the shared zero offset") \
    X(FIELD_OFFSET_FOG,     0xeda970u,  "a field's slot 20: the volumetric fog field's own (+0x1190)") \
    X(FIELD_OFFSET_CLOUD,   0xedaac0u,  "a field's slot 20: the volumetric cloud field's own (+0x11a0)") \
    X(FIELD_TRUE,           0x09c980u,  "a field's slot 27 (candidates near an arrival left out): yes") \
    X(FIELD_FALSE,          0x0b38c0u,  "a field's slot 27: no")
/* The table's names as constants (one #define each, so tools/dev/x4_build_table.py finds the pins and RVAs they name). */
#define RCF_MANAGER 0x6cf21e0u
#define RCF_RADII 0x6cf2980u
#define RCF_VIEW_INDEX 0x38f4eb4u
#define RCF_VIEW_INDEX_ALT 0x38f4ee0u
#define RCF_REGION_PASS 0xeea8a0u
#define RCF_RSIM_SECTOR_SITE 0xeea9c2u
#define RCF_CACHED_SECTOR 0x0cd350u
#define RCF_RSIM_CLUSTER_SITE 0xeeaa15u
#define RCF_CACHED_CLUSTER 0x490040u
#define RCF_RSIM_POSITION_SITE 0xeeaa3du
#define RCF_CACHED_POSITION 0x9fcc10u
#define RCF_CACHED_PARENTS 0x3d91e0u
#define RCF_EFFECT_FIELD_MOVE 0xee07c0u
#define RCF_EFFECT_DISTANCE_SITE 0xee096du
#define RCF_CACHED_DISTANCE 0x3e0e70u
#define RCF_EFFECT_NEAR_BLOCK 0xee0a40u
#define RCF_GENERATE 0xee7290u
#define RCF_QUIET_WALK 0xee7368u
#define RCF_QUIET_BOUNDS 0x7694b0u
#define RCF_QUIET_TRANSFORM 0x3dde10u
#define RCF_QUIET_LIST_LOCK 0x3946a30u
#define RCF_ZONE_SECTOR_BLOCK 0xee78d0u
#define RCF_ZONE_SECTOR_SITE 0xee799fu
#define RCF_ZONE_SECTOR_WALK 0xee79b0u
#define RCF_ZONE_SECTOR_FOUND 0xee7a6fu
#define RCF_ZONE_SECTOR_NONE 0xee7a13u
#define RCF_ZONE_SECTOR_UNTESTED 0xee7aafu
#define RCF_ZONE_REMOVED_BLOCK 0xee7b40u
#define RCF_ZONE_REMOVED_SITE 0xee7df4u
#define RCF_ZONE_REMOVED_KEEP 0xee7e05u
#define RCF_ZONE_REMOVED_SKIP 0xee9f3bu
#define RCF_ACTIVE_PUSH 0xee7d46u
#define RCF_VECTOR_INSERT 0x0b2a30u
#define RCF_FIELD_MOVE 0xedc540u
#define RCF_FV_OFFSET_SITE 0xedc629u
#define RCF_CAMERA_OFFSET 0x97a300u
#define RCF_FV_GTR_SITE 0xedc734u
#define RCF_GTR 0x3db8a0u
#define RCF_FV_FACTOR 0x2cbe600u
#define RCF_FS_RUN_BLOCK 0xef3133u
#define RCF_FS_RUN_SITE 0xef325eu
#define RCF_FS_REMOVED_SITE 0xef324au
#define RCF_REMOVED_FIELDS 0xef2e90u
#define RCF_FS_GENERATE_SITE 0xeeb350u
#define RCF_FS_GENERATE_LOOP 0xeeb2a0u
#define RCF_FS_EXCLUDE_SITE 0xee9029u
#define RCF_FS_EXCLUDE_CALLER 0xee8fc0u
#define RCF_EXCLUDE 0xeed4c0u
#define RCF_FS_RETURN_SITE 0xedca2fu
#define RCF_FIELD_REMOVE_OBJECT 0xedc9a0u
#define RCF_RETURN_RECORD 0xeed700u
#define RCF_STORE_NEW 0xeea060u
#define RCF_STORE_UNLOAD 0xeeb530u
#define RCF_ENTRY_FIELD_OUT 0xee66a0u
#define RCF_SCAN_SETUP 0xee908fu
#define RCF_SCAN_LOOP 0xee917au
#define RCF_SCAN_SITE 0xee92ffu
#define RCF_SCAN_TAIL 0xee9ddfu
#define RCF_SCAN_FIELD_LOAD 0xee8a0du
#define RCF_REGION_DENSITY 0x768f40u
#define RCF_FALLOFF_CONTAINS 0x96e910u
#define RCF_TUBE_CONTAINS 0x972880u
#define RCF_GROUP_TEST 0x96e800u
#define RCF_SHAPE_CONTAINS 0x5be660u
#define RCF_CAPSULE_TEST 0x971440u
#define RCF_SPHERE_TEST 0x970bd0u
#define RCF_BOX_TEST 0x970170u
#define RCF_RNG_FLOAT 0x14ddc90u
#define RCF_FIELD_OFFSET_OWN 0xeda3b0u
#define RCF_FIELD_OFFSET_NONE 0xeda180u
#define RCF_FIELD_OFFSET_FOG 0xeda970u
#define RCF_FIELD_OFFSET_CLOUD 0xedaac0u
#define RCF_FIELD_TRUE 0x09c980u
#define RCF_FIELD_FALSE 0x0b38c0u
#define RC_FA_ROW(name,rva,what) {#name,rva,what},
static const struct {const char *name;unsigned rva;const char *what;} rc_field_addresses[]={RC_FA_TABLE(RC_FA_ROW)};
#include "lockstep_field_scan.h"
/* The object a policy site's thunk reads: none, r12 (component), r12 (mass traffic object: its zone), rdi (component). */
enum {RC_OBJ_NONE,RC_OBJ_R12,RC_OBJ_R12_TRAFFIC,RC_OBJ_RDI};
enum {RC_SLOT_MANAGER,RC_SLOT_UNIVERSE,RC_SLOT_MANAGER2,RC_SLOT_SETTINGS};
/* The effects' visible distance (header, Effect distance): X4's detail settings object (+0x24 the player's effect
 * distance, 0.0..1.0) and the session's stand-in for it on the page, which the page's fourth slot points at. */
#define RC_SETTINGS 0x6cf1910u
#define RC_SETTINGS_SHADOW 0x40u
#define RC_EFFECT_DISTANCE 0.5f   /* X4's own value for a profile without the setting (0x121efb7), every client's */
#define RC_SITES 26u
#define RC_CALLS 70u
#define RC_SCAN_CALL 68u          /* 0xee92ff in 0xee7290's candidate loop: 0x768f40(region, &position) (field_scan) */
#define RC_FILL_AREA_CALL 42u      /* 0xee6d32 in the refresh 0xee6a80: 0x78a690, a node's resource area */
#define RC_FILL_REFRESH_CALL 43u   /* 0xeeb98a in the render pass 0xeeb650: the refresh 0xee6a80 */
#define RC_VIEW_STEP_CALL 41u     /* 0x9fe48b in UniverseFrameUpdate: Scene::Step of B */
#define RC_VIEW_ANCHOR_CALL 54u   /* 0x97e4f9 in 0x97dff0: Scene anchor 0xbd410(scene, &zone, rebase) */
#define RC_SOUND_CALL 39u         /* 39 0x14eefdf FloatState, 40 0x14eeee5 the choice 0x14f2550, both in 0x14eed60 */
#define RC_HWROW_CALL 36u         /* 36 GetOffset 0x5f4d7a in Highway::vfunc674, 37 its 0x5f7a50 at 0x5f4fee, 38 UniverseFrameUpdate's at 0x9fe3fd */
#define RC_HWROW_RING 65536u
#define RC_XS_TARGET_CALL 35u     /* 0x7e5346 in ShipExtraSmall::vfunc876: the soft target 0x9fcd70 (mov rcx, rsi: the ship) */
#define RC_XS_EXTERNAL_CALL 20u   /* 0x7e5412 in ShipExtraSmall::vfunc876: IsExternalViewActive 0x9fc0e0 */
#define RC_XS_DISTANCE_CALL 21u   /* 0x7e541e: GetCachedDistanceSqToCamera 0x3e40a0(ship) */
#define RC_PROBE_CALL 22u         /* 22 the Crystal pass (group mining), 23..31 highway scene anchor walks, 32/33 booster, 34 Zone::vfunc921 */
#define RC_PROBE_SITES 13u
#define RC_JUMPS 10u
#define RC_SHAPE_UPDATE_CALL 18u   /* 0xbffb7 in Body_UpdateShape 0xbff80: 0xc2c00(holder, owner, force) */
#define RC_SHAPE_INTERVAL_CALL 19u /* 0xc2dac in 0xc2c00: 0xc2810(holder, owner), the next refresh's interval */
#define RC_ACTIVATE_CALL 14u    /* 0x82ee9e, 0x831a54, 0x831ab9: 0x8aacb0 (switch a traffic object on); then 0x8ad25d */
#define RC_COLLECT_CALL 17u     /* 0x8ad25d in 0x8ad220: 0x8afaf0, the zone's objects with cached waypoints */
#define RC_ZONE_TEST_CALL 12u   /* 0x83f26f in 0x83ef20: 0x3e35d0, component vs camera (view caches) */
#define RC_LANE_CAMERA_CALL 13u /* 0x8ab419 in 0x8ab1e0: 0x979ef0, the camera in the frame zone (view caches) */
#define RC_PINS 163u
#define RC_THUNK_SITES 10u
#define RC_CONTEXT_CALL 11u /* index of SetParent's 0x97dff0 call in rc_calls */
#define RC_EFFECT_ROW_RING 65536u
#define RC_EFFECT_ATTEMPTS 0x6adfd28u /* EffectObject creations tried (0xd717a0) */
#define RC_EFFECT_CULLS 0x6adfd2cu    /* of which culled by the camera distance */
typedef struct {unsigned rva;unsigned char prefix[3],slot,group,object;} rc_site_t;
static const rc_site_t rc_sites[RC_SITES]={
    {0xeea964u,{0x4c,0x8b,0x0d},RC_SLOT_MANAGER,RC_REGION,RC_OBJ_NONE},
    {0xeea9cbu,{0x4c,0x8b,0x0d},RC_SLOT_MANAGER,RC_REGION,RC_OBJ_NONE},
    {0x9fcc20u,{0x48,0x8b,0x0d},RC_SLOT_MANAGER,RC_REGION,RC_OBJ_NONE},
    {0xedc5ebu,{0x48,0x8b,0x0d},RC_SLOT_MANAGER,RC_FIELDS,RC_OBJ_NONE},
    {0xee086au,{0x48,0x8b,0x05},RC_SLOT_UNIVERSE,RC_FIELDS,RC_OBJ_NONE},
    {0xee0939u,{0x48,0x8b,0x05},RC_SLOT_UNIVERSE,RC_FIELDS,RC_OBJ_NONE},
    {0xee28e5u,{0x48,0x8b,0x05},RC_SLOT_UNIVERSE,RC_FIELDS,RC_OBJ_NONE},
    {0x83f00au,{0x48,0x8b,0x05},RC_SLOT_MANAGER,RC_TRAFFIC,RC_OBJ_R12},
    {0x83f23du,{0x48,0x8b,0x05},RC_SLOT_MANAGER,RC_TRAFFIC,RC_OBJ_R12},
    {0x83f35bu,{0x4c,0x8b,0x05},RC_SLOT_MANAGER,RC_TRAFFIC,RC_OBJ_R12},
    {0x8ab2a7u,{0x48,0x8b,0x05},RC_SLOT_UNIVERSE,RC_TRAFFIC,RC_OBJ_R12_TRAFFIC},
    {0x8ab359u,{0x48,0x8b,0x05},RC_SLOT_MANAGER,RC_TRAFFIC,RC_OBJ_R12_TRAFFIC},
    {0x8be7aeu,{0x48,0x8b,0x05},RC_SLOT_UNIVERSE,RC_TRAFFIC,RC_OBJ_RDI},
    {0x8be7dfu,{0x48,0x8b,0x05},RC_SLOT_UNIVERSE,RC_TRAFFIC,RC_OBJ_RDI},
    {0x8be85bu,{0x48,0x8b,0x15},RC_SLOT_MANAGER,RC_TRAFFIC,RC_OBJ_RDI},
    {0x9fcba0u,{0x48,0x8b,0x0d},RC_SLOT_MANAGER,RC_EFFECTS,RC_OBJ_NONE},
    {0x5f4a85u,{0x48,0x8b,0x05},RC_SLOT_UNIVERSE,RC_HIGHWAY,RC_OBJ_RDI},
    {0x5f4d30u,{0x48,0x8b,0x0d},RC_SLOT_UNIVERSE,RC_HIGHWAY,RC_OBJ_RDI},
    {0x83ff38u,{0x48,0x8b,0x0d},RC_SLOT_MANAGER2,RC_SCENES,RC_OBJ_NONE},
    {0x5f9711u,{0x48,0x8b,0x0d},RC_SLOT_MANAGER2,RC_SCENES,RC_OBJ_NONE},
    {0x5f98d8u,{0x48,0x8b,0x0d},RC_SLOT_MANAGER2,RC_SCENES,RC_OBJ_NONE},
    {0x6ce5ccu,{0x48,0x8b,0x05},RC_SLOT_UNIVERSE,RC_CONTEXT,RC_OBJ_NONE},
    {0xeec6f0u,{0x48,0x8b,0x05},RC_SLOT_UNIVERSE,RC_FIELD_FILL,RC_OBJ_NONE},
    {0x82f224u,{0x48,0x8b,0x05},RC_SLOT_MANAGER,RC_TRAFFIC_VIEWS,RC_OBJ_NONE},
    {0x82f23cu,{0x48,0x8b,0x05},RC_SLOT_UNIVERSE,RC_TRAFFIC_VIEWS,RC_OBJ_NONE},
    {0xd715e0u,{0x48,0x8b,0x05},RC_SLOT_SETTINGS,RC_EFFECTS,RC_OBJ_NONE}};   /* the effect's visible distance: the settings (rax, +0x24 at 0xd715fe) */
typedef struct {unsigned rva,target;unsigned char group,move[6];} rc_call_t;   /* move: one or two register moves of 3 bytes before the jump */
/* e8 call sites (rva of the e8) and their original targets; stub i replaces call i.
 * move: three bytes the stub runs before its jump (the policy's object into a
 * free volatile register: mov r8, r12 / mov rcx, r12), none when zero. */
static const rc_call_t rc_calls[RC_CALLS]={{0xedc57au,0x9fc950u,RC_FIELDS,{0,0,0}},{0x83f2ffu,0x9fcad0u,RC_TRAFFIC,{0x4d,0x89,0xe0}},
    {0x8ab40au,0x9f9eb0u,RC_TRAFFIC,{0x4c,0x89,0xe1}},
    {0xd74ac6u,0xd73060u,RC_EFFECT_ROWS,{0,0,0}},{0x9fe2e0u,0x9f9da0u,RC_HIGHWAY,{0,0,0}},{0x9fe337u,0x9f9da0u,RC_HIGHWAY,{0,0,0}},
    {0x83ff84u,0x9fca10u,RC_SCENES,{0,0,0}},{0x5f975eu,0x9fc950u,RC_SCENES,{0,0,0}},{0x5f97fau,0x9f9eb0u,RC_SCENES,{0,0,0}},
    {0x5f9809u,0x9fca10u,RC_SCENES,{0,0,0}},{0x5f9923u,0x9fca10u,RC_SCENES,{0,0,0}},{0x6ce60du,0x97dff0u,RC_CONTEXT,{0,0,0}},
    {0x83f26fu,0x3e35d0u,RC_POLICY,{0,0,0}},{0x8ab419u,0x979ef0u,RC_POLICY,{0,0,0}},
    {0x82ee9eu,0x8aacb0u,RC_POLICY,{0,0,0}},{0x831a54u,0x8aacb0u,RC_POLICY,{0,0,0}},{0x831ab9u,0x8aacb0u,RC_POLICY,{0,0,0}},
    {0x8ad25du,0x8afaf0u,RC_POLICY,{0,0,0}},{0xbffb7u,0xc2c00u,RC_SHAPE_REFRESH,{0,0,0}},{0xc2dacu,0xc2810u,RC_SHAPE_REFRESH,{0,0,0}},
    {0x7e5412u,0x9fc0e0u,RC_XS,{0,0,0}},{0x7e541eu,0x3e40a0u,RC_XS,{0,0,0}},
    {0x73f6a3u,0x3e3a60u,RC_MINING,{0,0,0}},
    {0x5ec5ccu,0x9f9da0u,RC_PROBE,{0,0,0}},{0x5edf47u,0x9f9da0u,RC_PROBE,{0,0,0}},{0x5ee8ceu,0x9f9da0u,RC_PROBE,{0,0,0}},
    {0x5ef31du,0x9f9da0u,RC_PROBE,{0,0,0}},{0x5f155fu,0x9f9da0u,RC_PROBE,{0,0,0}},{0xda0a6du,0x9f9da0u,RC_PROBE,{0,0,0}},
    {0xda0cf6u,0x9f9da0u,RC_PROBE,{0,0,0}},{0xda0ff1u,0x9f9da0u,RC_PROBE,{0,0,0}},{0xda161bu,0x9f9da0u,RC_PROBE,{0,0,0}},
    {0x5ec3d1u,0x3e35d0u,RC_PROBE,{0,0,0}},{0x5ec414u,0x3e3d80u,RC_PROBE,{0,0,0}},{0x8408a0u,0x97a300u,RC_PROBE,{0,0,0}},
    {0x7e5346u,0x9fcd70u,RC_XS,{0x48,0x89,0xf1}},
    {0x5f4d7au,0x97a300u,RC_HIGHWAY_ROWS,{0,0,0}},{0x5f4feeu,0x5f7a50u,RC_HIGHWAY_ROWS,{0,0,0}},{0x9fe3fdu,0x5f7a50u,RC_HIGHWAY_ROWS,{0,0,0}},
    {0x14eefdfu,0x14ddc90u,RC_SOUND,{0,0,0}},{0x14eeee5u,0x14f2550u,RC_SOUND,{0,0,0}},
    {0x9fe48bu,0xba600u,RC_VIEW_SCENES,{0,0,0}},
    {0xee6d32u,0x78a690u,RC_FIELD_FILL,{0,0,0}},{0xeeb98au,0xee6a80u,RC_FIELD_FILL,{0,0,0}},
    {0x834c95u,0x82d680u,RC_TRAFFIC_ROWS,{0,0,0}}, /* Zone::Move: rdx is the zone already */
    {0x834ca9u,0x831390u,RC_TRAFFIC_ROWS,{0x4c,0x89,0xf2}}, /* Zone::Move: mov rdx, r14 (the zone) */
    {0x8ac5afu,0x91eec0u,RC_TRAFFIC_ROWS,{0,0,0}},
    {0x8abbb4u,0x3dde10u,RC_TRAFFIC_PASS,{0,0,0}},{0x8ac0dau,0x3dde10u,RC_TRAFFIC_PASS,{0,0,0}},{0x8ac6a3u,0x3dde10u,RC_TRAFFIC_PASS,{0,0,0}},
    {0x8ac354u,0x6e59b0u,RC_TRAFFIC_PASS,{0,0,0}},{0x8ac8fcu,0x6e59b0u,RC_TRAFFIC_PASS,{0,0,0}},
    {0x8ac642u,0x8c0180u,RC_TRAFFIC_PASS,{0,0,0}},{0x8acc2cu,0xfb36d0u,RC_TRAFFIC_PASS,{0,0,0}},
    {0x97e4f9u,0xbd410u,RC_VIEW_SCENES,{0,0,0}},
    {0x8be72au,0x3db8a0u,RC_TRAFFIC_ROWS,{0,0,0}},
    {0xd723e8u,0x9fcb90u,RC_POLICY,{0x49,0x89,0xe8}}, /* EffectObject creation's camera: mov r8, rbp (its frame); the owner in r9 */
    {RCF_RSIM_SECTOR_SITE,RCF_CACHED_SECTOR,RC_REGION,{0,0,0}},{RCF_RSIM_CLUSTER_SITE,RCF_CACHED_CLUSTER,RC_REGION,{0,0,0}},
    {RCF_RSIM_POSITION_SITE,RCF_CACHED_POSITION,RC_REGION,{0,0,0}}, /* region 'sim' */
    {RCF_FV_OFFSET_SITE,RCF_CAMERA_OFFSET,RC_FIELD_FILL,{0,0,0}},{RCF_FV_GTR_SITE,RCF_GTR,RC_FIELD_FILL,{0x49,0x89,0xf0}}, /* 'views' in Field::vfunc10: mov r8, rsi (the field) */
    {RCF_FS_RUN_SITE,RCF_REGION_PASS,RC_FIELD_STORES,{0,0,0}},{RCF_FS_REMOVED_SITE,RCF_REMOVED_FIELDS,RC_FIELD_STORES,{0,0,0}},
    {RCF_FS_GENERATE_SITE,RCF_GENERATE,RC_FIELD_STORES,{0,0,0}},{RCF_FS_EXCLUDE_SITE,RCF_EXCLUDE,RC_FIELD_STORES,{0,0,0}},
    {RCF_FS_RETURN_SITE,RCF_RETURN_RECORD,RC_FIELD_STORES,{0,0,0}}, /* field_stores */
    {RCF_EFFECT_DISTANCE_SITE,RCF_CACHED_DISTANCE,RC_REGION,{0,0,0}}, /* region 'sim': EffectField::vfunc10's distance */
    {RCF_SCAN_SITE,RCF_REGION_DENSITY,RC_FIELD_SCAN,{0x49,0x89,0xe0,0x4d,0x89,0xe9}}, /* field_scan: mov r8, rsp (the candidate loop's frame); mov r9, r13 (its field) */
    {0x8be887u,0x3e3a60u,RC_TRAFFIC_ROWS,{0,0,0}}}; /* traffic_keep (TK_CALL): 0x8be450's camera distance of a temp component */
/* Jumps (7-byte instructions replaced by jmp rel32 + 66 90 into a thunk that resumes at a later address). */
typedef struct {unsigned rva,resume;unsigned char original[7],group;} rc_jump_t;
/* A jump site's original bytes as the running build has them (lockstep_builds.h X4EXPECT). */
#define RC_JUMP_ORIGINAL(i) ((const unsigned char *)X4EXPECT(rc_jumps[i].rva,rc_jumps[i].original,7))
static const rc_jump_t rc_jumps[RC_JUMPS]={
    {0x78854au,0x788720u,{0x48,0x8b,0x05,0xa7,0x13,0x59,0x03},RC_MINING}, /* mov rax,[rip -> g_Universe] in 0x7884a0 */
    {0xeb0a2cu,0xeb0a36u,{0x48,0xb8,0x2d,0x7f,0x95,0x4c,0x2d},RC_HIGHWAY_SPEED}, /* movabs rax,PCG multiplier in HighwayFlightControlModel::vfunc8; its imm64 ends at the resume */
    {0xeb0f19u,0xeb0f22u,{0x48,0x8b,0x48,0x08,0x48,0x89,0x4c},RC_HIGHWAY_SPEED}, /* vfunc14: mov rcx,[rax+8]; mov [rsp+0x38],rcx (the wobble's state) */
    {0xeb1092u,0xeb1099u,{0x48,0x8b,0x51,0x08,0x48,0x85,0xd2},RC_HIGHWAY_SPEED}, /* vfunc14: mov rdx,[rcx+8]; test rdx,rdx (the bump's seed) */
    {0x8abf2du,0x8abf34u,{0xff,0x50,0x48,0x84,0xc0,0x75,0x12},RC_TRAFFIC_ROWS}, /* 0x8aba40: call [rax+0x48]; test al,al; jne 0x8abf46 */
    {0x8abd6fu,0x8abd76u,{0x41,0x0f,0x28,0xd4,0x48,0x8b,0xd6},RC_TRAFFIC_PASS}, /* 0x8aba40: movaps xmm2,xmm12; mov rdx,rsi (the hook's args) */
    {0xd7fd81u,0xd7fd88u,{0x48,0x8b,0x1d,0xc0,0x09,0xb7,0x02},RC_VIEW_SCENES},   /* FPC walking update 0xd7f8d0: mov rbx,[rip -> g_PhysicsSceneA] */
    {0xd82c72u,0xd82c79u,{0x48,0x8b,0x1d,0xcf,0xda,0xb6,0x02},RC_VIEW_SCENES},   /* FPC placement 0xd828f0: the same (lockstep_view_scenes.h) */
    {RCF_ZONE_SECTOR_SITE,RCF_ZONE_SECTOR_WALK,{0xf7,0x84,0x30,0x1c,0x01,0x00,0x00},RC_REGION_SIM}, /* 0xee7290: test [rax+rsi+0x11c],0x10000 (7 of its 11 bytes) */
    {RCF_ZONE_REMOVED_SITE,RCF_ZONE_REMOVED_KEEP,{0xf7,0x84,0x01,0x1c,0x01,0x00,0x00},RC_REGION_SIM}}; /* 0xee7290: test [rcx+rax+0x11c],0x40000 */
#define RC_FPC_FRAME_JUMP 6u   /* the first of the two FPC frame jumps (view scenes) */
_Static_assert(RC_CALLS*0x20u<=RC_THUNKS && RC_THUNKS+RC_THUNK_SITES*RC_THUNK_SIZE<=RC_JUMP_STUBS && RC_JUMP_STUBS+0x80u*RC_JUMPS<=RC_STUB_SIZE,
               "the stub page: calls, policy thunks, jump thunks");
static const struct {unsigned rva,size;unsigned char group;const char *sha;} rc_pins[RC_PINS]={
    {0xeea8a0u,0x458u,RC_REGION,"a21ec75c7a77b3202a3e8e43885de755ae239eb90cee363e97c9f495ddc47d4a"},
    {0x9fcc10u,0x80u,RC_REGION,"5a7c74eb919c300afe6fb1455c89d109549804af962026b85c257f3629f4d601"},
    {0x979ef0u,0x264u,RC_REGION,"81de8348fb8fc02d3c34c7a8a35b225a0c29b0a1b2ac668597f57da80ecd88ca"},
    {0xedc540u,0x455u,RC_FIELDS,"34e4832e204a847f65610a507bc6ce8250353de23e40770b0c35f076ed58d8f1"},
    {0xee07c0u,0x280u,RC_FIELDS,"2f82a6e01930a2db0f0cc70ca8d33286b7b5b7551ef23b8213cda3ef5f8cb244"},
    {0xee2740u,0x220u,RC_FIELDS,"b247636b6a142754604f1e3dc360ad27172e9797e9221e9363fb31c57bceb455"},
    {0x97a300u,0x3dcu,RC_FIELDS,"f494c5a2d068a5be0bdf2897a6def0ad99b378c609919e47a7fdc8452374950d"},
    {0x9fc950u,0xb8u,RC_FIELDS,"2def123cc68b8d9f1a3480e6f830671c358bb879355a873255f19de9035a551a"},
    {0x979ef0u,0x264u,RC_FIELDS,"81de8348fb8fc02d3c34c7a8a35b225a0c29b0a1b2ac668597f57da80ecd88ca"},
    {0x83ef20u,0x4b0u,RC_TRAFFIC,"60cad76de849689c8c1cc54b5f8768af178359bab3244b06590cc8db2cdcd4cc"},
    {0x8ab1e0u,0x240u,RC_TRAFFIC,"245598f2ae57a46151b0923a7aa9e06d4bd166f343b87e591e8b50e8dbd98f94"},
    {0x8be780u,0x140u,RC_TRAFFIC,"389b2e30f1efde9e317ef419c52d4c0afa6621694f654caabb61bce2a1a1a4f7"},
    {0x9fcad0u,0xb8u,RC_TRAFFIC,"205f225d403c1f77cc346be368fb230495a37ddfef28395eacd65f24ecc0dbd7"},
    {0x9f9eb0u,0x2du,RC_TRAFFIC,"6f53146b4806047eede8246538dbf147b7fc55a686178b4aa415e0a20299fe0b"},
    {0x3e3a60u,0x2fau,RC_TRAFFIC,"a9c34424ac5ea770397bbc020ef6827f94601886819abe9d7b91aa5070f419fe"},
    {0x3e2ca0u,0x172u,RC_TRAFFIC,"3839d98565b648c49dbdd4d7a85b1d4a7fc3ed9b4520668d97f03c7cb85d3ca5"},
    {0x3e35d0u,0x17du,RC_TRAFFIC,"efba2a969047bbb9c79cb9c45b49db1bae2e45e8a2c413cd835eb04b93927087"},
    {0x97a300u,0x3dcu,RC_TRAFFIC,"f494c5a2d068a5be0bdf2897a6def0ad99b378c609919e47a7fdc8452374950d"},
    {0x979ef0u,0x264u,RC_TRAFFIC,"81de8348fb8fc02d3c34c7a8a35b225a0c29b0a1b2ac668597f57da80ecd88ca"},
    {0x9fcb90u,0x80u,RC_EFFECTS,"e0732e11627447b08a4a04d3685c43021e2e9ea46c2c43ad4e224d43ae85e73f"},
    {0xd72370u,0xf0u,RC_EFFECTS,"7eb648e1190d2199a7c674d9bf8be466bf4b5bfdf78157b3aa407bac6a78344a"},
    {0xd72370u,0xf0u,RC_POLICY,"7eb648e1190d2199a7c674d9bf8be466bf4b5bfdf78157b3aa407bac6a78344a"}, /* the cull: owner, frame, call */
    {0x9fcb90u,0x80u,RC_POLICY,"e0732e11627447b08a4a04d3685c43021e2e9ea46c2c43ad4e224d43ae85e73f"},
    {0x97a300u,0x3dcu,RC_POLICY,"f494c5a2d068a5be0bdf2897a6def0ad99b378c609919e47a7fdc8452374950d"},
    {0x97a300u,0x3dcu,RC_EFFECTS,"f494c5a2d068a5be0bdf2897a6def0ad99b378c609919e47a7fdc8452374950d"},
    {0xd715e0u,0x17au,RC_EFFECTS,"b1bb4b38c3be77c113ed61a9521f417d23f9c8b74c1086d151988afaff5efcc9"}, /* visible distance: settings +0x24 only, rax dead after */
    {0xd74a62u,0x6eu,RC_EFFECT_ROWS,"9fe08a4b063b13010791612d3b4fb5fe657f441b070e602a1841edc586a3f496"},
    {0xd73060u,0xb0u,RC_EFFECT_ROWS,"08300420ff6118795721ed295170e9850dfd0075be3c4ecc8e6028f3d2c1927f"},
    {0x5f4a40u,0x64bu,RC_HIGHWAY,"e7f21cbee34e028483e8f2c1b6c252b28c84b81ce35bf561aabf318ad663e03b"},
    {0x97a300u,0x3dcu,RC_HIGHWAY,"f494c5a2d068a5be0bdf2897a6def0ad99b378c609919e47a7fdc8452374950d"},
    {0x9f9da0u,0x10bu,RC_HIGHWAY,"ed4a7c81450163592f2afd81d87ac3735f1da93b476f23a91baf0e1b53c04023"},
    {0x9fe2dcu,0x126u,RC_HIGHWAY,"8a7555494e8a6a041d969850f40b087a6e2a8d8e88edab42aef2dae5b0dd32c2"},
    {0x5f7a50u,0x492u,RC_HIGHWAY,"a2fa1dfed033a87f578ac2a037ee185eb3ebcaabb492e259b764830c271d366b"}, /* every player's highway frame: the setter */
    {0x83fe70u,0x134u,RC_SCENES,"35042feff4f61e35faab624017af0cf53ccf9eecd4352e0f0ec9ada2342fef0e"},
    {0x5f9680u,0x2cbu,RC_SCENES,"91ce15004a86fefc09156f1ae102e65f8bc57fe5b7a89cdeeecdee97f946b8f8"},
    {0x9fca10u,0xb8u,RC_SCENES,"7fcfee40eaef867110020157dee3cc570b64966a0da60085cc3215e1bc3e6ccc"},
    {0x9fc950u,0xb8u,RC_SCENES,"2def123cc68b8d9f1a3480e6f830671c358bb879355a873255f19de9035a551a"},
    {0x9f9eb0u,0x2du,RC_SCENES,"6f53146b4806047eede8246538dbf147b7fc55a686178b4aa415e0a20299fe0b"},
    {0x6ce5c4u,0x4eu,RC_CONTEXT,"9fc611239cfac8086f39a6d8315bb9cf73fa5514a72ebe1621476a04d07e2bc4"},
    {0x97dff0u,0x2bu,RC_CONTEXT,"6062cf6c43fb0d1d97c3d751976657d863b83ab9fa29b5492fd4cbe143fe60be"},
    {0x97e3ecu,0x47u,RC_CONTEXT,"a1d173836350e752ba89dca44faa526d973b15724127ce8ad30259fde7198660"},
    {0x8be450u,0x330u,RC_POLICY,"840a76f7a89e7ec2f840707c0252561cb9cbef5fbb4b4fa9fbfb6dbe5c4fb171"},
    {0x83ef20u,0x4b0u,RC_POLICY,"60cad76de849689c8c1cc54b5f8768af178359bab3244b06590cc8db2cdcd4cc"},
    {0x8ab1e0u,0x240u,RC_POLICY,"245598f2ae57a46151b0923a7aa9e06d4bd166f343b87e591e8b50e8dbd98f94"},
    {0x3db8a0u,0x40u,RC_POLICY,"bb8585368571f53e76ee392e85d1477845539c1e2db1ad1abf3a37c8c4dec521"},
    {0x82ed50u,0x3b3u,RC_POLICY,"1679bb67caf72e2560802f2607e21792eee8154b51f5207a5f0c9769ba54fc88"},
    {0x831440u,0x6edu,RC_POLICY,"3a08a078266a106b0bc20a1dc18cd71204e31f138c40ede795183ffb1388c0ef"},
    {0x8ad220u,0x100u,RC_POLICY,"b060f65c035fa5188672d2348a8bbfc7d7fc748263e463ac6dc27980a92ec2d9"},
    /* Body_UpdateShape from +8 (lockstep_shape.h may own its first eight bytes), 0xc2c00, the interval 0xc2810. */
    {0xbff88u,0x82u,RC_SHAPE_REFRESH,"abe31c3b4bd459895d03b0cda8d9c375c29852a56a3fe55169be72cd487737fb"},
    {0xc2c00u,0x388u,RC_SHAPE_REFRESH,"ce34f4bbe700f06364ec545aaa2fe9e7be198c751ad0ed0e06239ecf0b56cdf4"},
    {0xc2810u,0x3e4u,RC_SHAPE_REFRESH,"af541073310dc1a7ac2e0d773dd87c041c76021abbda46e9b6309e1ef4d4aee9"},
    {0x7884a0u,0x652u,RC_MINING,"177df54ffb9cbd5b623db8471df40ad59ebc502752dc95c2b8671ee9b8418c88"},
    {0x7e5310u,0x140u,RC_XS,"9b4b87442556ffbdebc25bd8a273edf967966441b661cd551abb987ffb6a3d52"},
    {0x73f3e0u,0x34bu,RC_MINING,"e431da3ed148b419a6b4b7d5abc5c3d673f61f127168ef9162f10ebd042d873e"},
    {0x5ec370u,0x12du,RC_PROBE,"09cdfca58e31fcd5bf451a0f99baefd3368ca08395acc999b9da0428085674ec"},
    {0x5ec5bcu,0x20u,RC_PROBE,"e0c13d39e894645d0fe6464eb9f67f6d405d5f49b3dee981de3f581f3ec12106"},
    {0x5edf37u,0x20u,RC_PROBE,"1fb71ad5524535981c74939e33591ccc9f76099142b6b24d64f0aee3a99181a8"},
    {0x5ee8beu,0x20u,RC_PROBE,"836d32ea8cafe977950d4c1185f7948b50147555e0cb100f5996b4b5f72673c3"},
    {0x5ef30du,0x20u,RC_PROBE,"a56a9f7618ca61938dcfe1ddade6a02abd9f8c2bc069e40c977ff81c9f70a696"},
    {0x5f154fu,0x20u,RC_PROBE,"bf692598f540c6be6842931c4fa70dcb69f502c6bed744bce9d10f5ff46d50c3"},
    {0xda0a5du,0x20u,RC_PROBE,"0de18910a848407d8cec25d4369e89b9bb7c81477879adb0e5e22a2f59b3e78b"},
    {0xda0ce6u,0x20u,RC_PROBE,"b3275f876c8ade2cbeb3855df65bd45c77434f3f80a6780b6008aca41c5dc836"},
    {0xda0fe1u,0x20u,RC_PROBE,"55bd9e852f3e51b480df49d6d9466ff5ec380a2c95f95237cd65c0c759a57eaa"},
    {0xda160bu,0x20u,RC_PROBE,"80342dd70425f28a8551eaca0d4ea0a4f7ec94ba211a4fc7d7b14a21ab686096"},
    {0x840890u,0x20u,RC_PROBE,"47a16fafa4ee1868ac97ec9cdbb55aee383eec52335588977a7f05c18a451bb6"},
    /* highway_rows: Highway::vfunc674, UniverseFrameUpdate's highway block, the parameter setter 0x5f7a50, GetOffset. */
    {0x5f4a40u,0x64bu,RC_HIGHWAY_ROWS,"e7f21cbee34e028483e8f2c1b6c252b28c84b81ce35bf561aabf318ad663e03b"},
    {0x9fe2dcu,0x126u,RC_HIGHWAY_ROWS,"8a7555494e8a6a041d969850f40b087a6e2a8d8e88edab42aef2dae5b0dd32c2"},
    {0x5f7a50u,0x492u,RC_HIGHWAY_ROWS,"a2fa1dfed033a87f578ac2a037ee185eb3ebcaabb492e259b764830c271d366b"},
    {0x97a300u,0x3dcu,RC_HIGHWAY_ROWS,"f494c5a2d068a5be0bdf2897a6def0ad99b378c609919e47a7fdc8452374950d"},
    {0xeb07a0u,0x369u,RC_HIGHWAY_SPEED,"70bec78ee3fdb3a21234a7a99e8bfdb2a699be2ccae1ecc6b988a44a5be06d07"},
    {0xeb0ec5u,0x24bu,RC_HIGHWAY_SPEED,"2d7e4cbbbd902a220954750a498d97ff4a1e14089d0636f21bbe7417444d10f7"},
    /* sound_rng: around the two calls in 0x14eed60, the choice, FloatState. */
    {0x14eefc0u,0x40u,RC_SOUND,"2dc7b0b4b84eb692f448e2652373a31cb94b51b1b5bd0662733187e389f05862"},
    {0x14eeed0u,0x30u,RC_SOUND,"6bfee37e287f7db63fb8add192362b7e1ccb1cd46895c76d1e93ead3e9bf4ef5"},
    {0x14f2550u,0x1fbu,RC_SOUND,"c1b248238316a228ce0baac9df613a6b4da43ef9bd4b196a0bb37c026c92c954"},
    /* view_scenes: the scene constructor, the anchor call, B's step. */
    {0xba090u,0x134u,RC_VIEW_SCENES,"eadb7181c78d1e585fba5a779e4b52232389dbb76f144e1f11079fb7e35925de"},
    {0xbd410u,0x6aau,RC_VIEW_SCENES,"91da8ccfc069e2f2abea63c27479494f0b3a4b3f6401f7817cba8005dbf65e54"},
    {0x9fe480u,0x20u,RC_VIEW_SCENES,"fef2667c24ebedc2aa16a74bf208af697eecb9bd0083774824537f9b9c6898c2"},
    {0x97e4c1u,0x4fu,RC_VIEW_SCENES,"783f08eb44fd13b2fcceeb04f5c74478e59390d30c4cbf98221ac982a423f9df"},
    /* The FPC's frame and its character (lockstep_view_scenes.h): rsi the FPC at both reads of scene A, the room's
     * transform to A's anchor after them; the character made once (+0x81) in the scene of the zone's slot 943 into
     * wrapper+8, kept at +0x270; the wrapper's holder +0 -> the JPH::CharacterVirtual (+8), its PhysicsSystem at +0x18
     * (scene+0x20), no inner body (settings +0x98 zero, ID +0x180 -1); the update sets its position from the pose. */
    {0xd7fd72u,0x5au,RC_VIEW_SCENES,"37fdb2de02e4486f607a9e79da7b53c0034103300005b3d4dea36963584ab41b"},
    {0xd82c6au,0x4fu,RC_VIEW_SCENES,"9d5f1c60dd72bbf23d7969af8cdf685dc535a7afe1f03f913f6abd6650b0ba95"},
    {0xd7cfa3u,0x12u,RC_VIEW_SCENES,"7f7e2638208af8ff40ba11fcf03cee09bee9559c95188e61abcba1001bed5bd5"},
    {0xd7d253u,0x47u,RC_VIEW_SCENES,"2b0cb28eadedaca5ae7eab8fe8aa9ebd8a7a7005bf5907a0317d5a4347c92ab0"},
    {0xd7fba8u,0x11u,RC_VIEW_SCENES,"68cd7f5f25b16003b3de711cca8c8ee9e801beff5080120d6ddee4183b9feba9"},
    {0xc30a9u,0x29u,RC_VIEW_SCENES,"5c4f995dd9aa83426318f3553e45bd52b0c922c1e2865ffe12d612a56ee34db6"},
    {0xc3722u,0x69u,RC_VIEW_SCENES,"3f8d25337b26618dd6b5fb40a461f341f77c1f6e49438be4ef9eb8c2250a82a5"},
    {0xc38d0u,0x3cu,RC_VIEW_SCENES,"a7c69b9e5c9ea85e8fd73108621d3824c68ab79db392de3f31dbe67a86f7bb53"},
    {0x148a930u,0x2fu,RC_VIEW_SCENES,"d0d92d27c268d9d56afa5cd720bedc1e5dd9baba7d980e7051f5d3c8019fe158"},
    {0x13fbd06u,0x33u,RC_VIEW_SCENES,"bb2d24ea9d1105f5ca208bc9c79002c65c4113d34063c1cc053384dcbc87fa96"},
    {0xc39d0u,0xebu,RC_VIEW_SCENES,"edd474b968eb877a07034a04bdfa9c319b201eca89dcd168cf283cd496a85b0f"},
    {0xc4820u,0x4bu,RC_VIEW_SCENES,"a846c584832540f3e79693c70d1f2503dd03ef83415e74620dd465a764028d35"},
    {0xd80958u,0x1fu,RC_VIEW_SCENES,"b24a454d3d12b174c7e33d60b07974f78fae5fd6707e8d00183a907777cbd66a"},
    {0x14ddc90u,0x78u,RC_SOUND,"584854a7bdbf956043c7756157888674152bd0ffc0a307c00f29537332e8780e"},
    /* field_fill: the render pass's node walk and insert, what the fill calls instead of it. */
    {0xeeb980u,0x6f0u,RC_FIELD_FILL,"3f550be6f495c5d159f1ffcf11cdac17968c26fa646663b26b4749cb6b2f2ea4"},
    {0xeec6c0u,0x370u,RC_FIELD_FILL,"1dea69ae0af5f952ac61627fadde24fd35b5b593afa613b770c947844bdfc615"},
    {0xee5b30u,0x379u,RC_FIELD_FILL,"940a0522f41e4d5795213b593b8a6e0db6a5a1ff37ac0a3210a32b25dd2580fd"},
    {0xee6a80u,0x40fu,RC_FIELD_FILL,"e1bfd71f2e5f2d756ee21408f20bfaa093e4e5a03b566107afa3be4412e786e6"},
    {0xf33dd0u,0x1b9u,RC_FIELD_FILL,"1ebc0197cb78d2806cf182ec8cb67ce174e39f0fa084b51388e95690462e171d"},
    {0x6976e0u,0x104u,RC_FIELD_FILL,"f326624236ab286a58b56b5ee02b59b6aadcd548dcbbbca12e6e2d64c6bbddc8"},
    {0xf35460u,0x96u,RC_FIELD_FILL,"227b819fdb9c5fdda5ebd3d334f9a30a546c1424f7b1409a5b633321e5443247"},
    {0x174f310u,0x5u,RC_FIELD_FILL,"2bfe6841644386f7ccbe96cec53800ac8bd03bbe22208861b894f64db857be9c"},
    {0x14b7100u,0x3cu,RC_FIELD_FILL,"9d79eff4f0e84350a5db2150c3fa0eab68667aa53fc70ee563ad9b109ac4c525"},
    {0x78a690u,0x369u,RC_FIELD_FILL,"37786baac77fe4e75ebfc0e1668a59264e11f8c6207a895be701927a6a25f457"},
    /* traffic_views: the render pass's traffic call, both camera loads and the compare with the view's camera. */
    {0x82f1e0u,0x1a2u,RC_TRAFFIC_VIEWS,"1d3450cf1a6750b86c4f949c7d85aa425121076422c6065521ebc06ccf56a90f"},
    /* traffic_rows: 0x8aba40 around the exact-reciprocal window at 0x8ac501, Zone::Move's two calls, their targets, the queue. */
    {0x8aba40u,0x700u,RC_TRAFFIC_ROWS,"121569ed9b1be54a3c25a88056ea5ef97e4913319e2ad826d0d06821cc93fc2a"},
    {0x8ac140u,0x3c1u,RC_TRAFFIC_ROWS,"248ebfaa1a8a04e42d095e9197ff79136a9775555664cc4b955fc545acecf001"},
    {0x8ac509u,0x700u,RC_TRAFFIC_ROWS,"9de0deb337652abf5902bd731fbe97f99fbb41a13f079dc6e3880a953821e6a9"},
    {0x8acc09u,0x133u,RC_TRAFFIC_ROWS,"5d11eae47fbb3ad9db4fcb4b652901479acbbd51e50dd94853c5eac9ffacd88d"},
    {0x834c74u,0x60u,RC_TRAFFIC_ROWS,"fc9951a39a21bb76a2227956b8c5fc94f0640e42d9db54919d711cf7db89655b"},
    {0x82d680u,0x2b0u,RC_TRAFFIC_ROWS,"c4e6e023dcf8479d75d5b572530fda82eb421f13c05a30908892ae15040dd2b2"},
    {0x831390u,0xa8u,RC_TRAFFIC_ROWS,"4e1fb13fcf7f398527a26caa065ba3393fa13c40a4501a84ac1a1f7ff32a7ccb"},
    {0x91eec0u,0xcfu,RC_TRAFFIC_ROWS,"c09ef02e17ec292adb060e81536377c6d6a087e805e4ffcf34bb750e024d0214"},
    /* traffic_keep: 0x8be450's tail with the distance call 0x8be887 and its compare, and the callee 0x3e3a60 (as the traffic group's) */
    {0x8be780u,0x140u,RC_TRAFFIC_ROWS,"389b2e30f1efde9e317ef419c52d4c0afa6621694f654caabb61bce2a1a1a4f7"},
    {0x3e3a60u,0x2fau,RC_TRAFFIC_ROWS,"a9c34424ac5ea770397bbc020ef6827f94601886819abe9d7b91aa5070f419fe"},
    /* traffic_pass: the traffic call the pass makes, the placement and the filters it runs or skips. */
    {0x82f1e0u,0x1a2u,RC_TRAFFIC_PASS,"1d3450cf1a6750b86c4f949c7d85aa425121076422c6065521ebc06ccf56a90f"},
    {0x6e59b0u,0x15au,RC_TRAFFIC_PASS,"c939d2af7fa79df13b7ef99aae95117081999b25b915363e830acd6aed8b7875"},
    {0x8c0180u,0x2cfu,RC_TRAFFIC_PASS,"a53207497e887ccba90982cec7470a1a2fc91a27721ed4442af314728a7e6568"},
    /* region 'sim': the cached walks the stubs replace (0x3d91e0 behind 0xcd350 and 0x490040, the reference they take). */
    {RCF_CACHED_SECTOR,0x7bu,RC_REGION,"73a56173220d007eb71ecce6deed39d0fb1c03a6f7feb40877770e00b5c4efbb"},
    {RCF_CACHED_CLUSTER,0x7bu,RC_REGION,"b94f9b7df22925749c96e1a27896dddba5e1188588ee7e586b388ae8b3bd283a"},
    {RCF_CACHED_PARENTS,0xdbu,RC_REGION,"a77acbafe216c2d105ceb10605dbdcdb13f50fe7862e09ec3944a601fe38a45a"},
    {RCF_EFFECT_FIELD_MOVE,0x280u,RC_REGION,"2f82a6e01930a2db0f0cc70ca8d33286b7b5b7551ef23b8213cda3ef5f8cb244"}, /* EffectField::vfunc10 */
    {RCF_CACHED_DISTANCE,0x2ecu,RC_REGION,"1be86af8a8b4175a1c83ba66cd11fd40777f9e8f5cc065a58ef223915307e79b"}, /* GetCachedDistanceSqTo */
    /* field_fill 'views': Field::vfunc10 around its two calls, GetOffset and GetTransformRelativeTo's head. */
    {RCF_FIELD_MOVE,0x455u,RC_FIELD_FILL,"34e4832e204a847f65610a507bc6ce8250353de23e40770b0c35f076ed58d8f1"},
    {RCF_CAMERA_OFFSET,0x3dcu,RC_FIELD_FILL,"f494c5a2d068a5be0bdf2897a6def0ad99b378c609919e47a7fdc8452374950d"},
    {RCF_GTR,0x40u,RC_FIELD_FILL,"bb8585368571f53e76ee392e85d1477845539c1e2db1ad1abf3a37c8c4dec521"},
    /* field_stores: Run's pass (as the mass traffic module pins it), the generation's loop, the exclusion's caller, the record's
     * return, and what the stores call: the store's construction, unload, an entry's field removal, the exclusion, the return. */
    {RCF_FS_RUN_BLOCK,0x152u,RC_FIELD_STORES,"0eb22cbcf5ac376de8482a40ffbb211977ccecb4f020acfbcec7022b488a07e4"},
    {RCF_REGION_PASS,0x458u,RC_FIELD_STORES,"a21ec75c7a77b3202a3e8e43885de755ae239eb90cee363e97c9f495ddc47d4a"},
    {RCF_FS_GENERATE_LOOP,0xc0u,RC_FIELD_STORES,"25c411681de01566d4714a5fbf615fbc68b0ba9a66bdea059be21cb6bcb14d2c"},
    {RCF_FIELD_REMOVE_OBJECT,0x2c9u,RC_FIELD_STORES,"bf1248e22d68984063d20b8b584bc8a9e2263b75eb4be031a9223d3a3492068a"},
    {RCF_STORE_NEW,0x3b0u,RC_FIELD_STORES,"ee1b65671536a3689ffbe4fde738945b897a30835d9dacda300c4e63a79406c8"},
    {RCF_STORE_UNLOAD,0x115u,RC_FIELD_STORES,"edffab006e9b5ad50b9e894a33fb412ead1c2ca7dfb4c97e4cf2ec5d7ff8e922"},
    {RCF_RETURN_RECORD,0x4dau,RC_FIELD_STORES,"192af0b12b8333960c858dc6205e8059b35c1b4e8f5ee280dd1ef036c57f108b"},
    {RCF_ENTRY_FIELD_OUT,0x1c7u,RC_FIELD_STORES,"058be17aa60300ab969031dd8043a1a931508a8e155261963423bcc0b26f43d9"},
    {RCF_EXCLUDE,0x231u,RC_FIELD_STORES,"99f33aa8d7058cd9171c05a9ac402cee9e51ea3f7843cd899822d6d108cc9d0d"},
    {RCF_FS_EXCLUDE_CALLER,0x80u,RC_FIELD_STORES,"b9db3a37509f4ff6da6f7fd4dcd928ce573475295688967aaeb46a61a55d2875"},
    {RCF_REMOVED_FIELDS,0x130u,RC_FIELD_STORES,"7b1f1262326301956b4b6017b017f0ef9d011b3fa557dc9741c5ddf9f2c3193c"},
    {RCF_ACTIVE_PUSH,0x60u,RC_FIELD_STORES,"bd5047783629ffb5e38377d3bbe995e5dfc2c8f8b78728e8230af4d573b70e48"}, /* the active list's layout */
    {RCF_VECTOR_INSERT,0x60u,RC_FIELD_STORES,"5509708106f14afe1fe0a7a75532510dcdf8edbf83a01fa2cfa4a9496bf7e2e1"},
    /* region_sim: 0xee7290 from the zone's load through the sector test (the jump at 0xee799f and every label it rejoins). */
    {RCF_ZONE_SECTOR_BLOCK,0x220u,RC_REGION_SIM,"13d64b1492e2ceb4b27fb63ef186bd1218fadd3d9691086d4ca43c6e26629f0d"},
    {RCF_ZONE_REMOVED_BLOCK,0x2d0u,RC_REGION_SIM,"e73d09ba292895c0a9a381d57d54cb3b5b4e6d09acb67b48a6c2dd05a2811da7"},
    {RCF_ZONE_REMOVED_SKIP,0x30u,RC_REGION_SIM,"c916e4818df47cf14259c8bd4811bf7d02c9746d92ff67b7395c101328ec96d4"},
    /* effect_views: EffectField::vfunc10's near branch, where rbx (the sector the call leaves) makes the zone and the effect. */
    {RCF_EFFECT_NEAR_BLOCK,0x320u,RC_EFFECT_VIEWS,"ffcaa6710cdf850bf57780a4e68417824ed9fe7984b3f8fa8d77ad8906fd1d35"},
    /* field_scan (lockstep_field_scan.h): the generation's frame, the candidate loop from its setup through the density
     * test, its tail, and everything X4 runs for a candidate outside the boundaries: the draws, the density, the
     * containment, the boundaries' tests, the field's two answers. */
    {RCF_GENERATE,0x2du,RC_FIELD_SCAN,"6acae7f2b3ed9af5f1069726a23669313f5690a3b815b80d487f98757fb7842e"},
    {RCF_SCAN_FIELD_LOAD,0xdu,RC_FIELD_SCAN,"c09bfc36f325efd5d83a14a932dfcfd16bdfc828c690a104f700037df93b6f0a"},
    {RCF_SCAN_SETUP,0xa1u,RC_FIELD_SCAN,"be9f29d5c7dd8daff328814fe68cfe604480bacfc7faedfa5791ad6cfefc88a6"},
    {RCF_SCAN_LOOP,0x1beu,RC_FIELD_SCAN,"f3182e46cff6b86bc9dea6bd3d7301aa5aa31b74d2b231d2edb1ad2ecb054d36"},
    {RCF_SCAN_TAIL,0x36u,RC_FIELD_SCAN,"edbbae0f4df6dc6dfd134670a2db0f71f0cc393c53a5c1cc6e9771a302912b6a"},
    {RCF_REGION_DENSITY,0x89u,RC_FIELD_SCAN,"f7cc570e4561e8964c52da6cdc9e2247659f7b5b9b2ee2e93d586f5f741f9687"},
    {RCF_FALLOFF_CONTAINS,0x10fu,RC_FIELD_SCAN,"6555e47a7b9f1acb9d9ed9ff1c7c27481bf24a77221fc001e92ef15bd904abd9"},
    {RCF_TUBE_CONTAINS,0x47u,RC_FIELD_SCAN,"e4e3928a307bf3d63a63f7538eba9a0b6b8072f10f20d06b37419477dd8f239b"},
    {RCF_GROUP_TEST,0x103u,RC_FIELD_SCAN,"8a0c83aed49a956414de485bd689bbd05b228f66260ef674f1a020392d3bcec2"},
    {RCF_SHAPE_CONTAINS,0xcu,RC_FIELD_SCAN,"7e789ee92c8165b1b1231e54c7671bae02d2b91f567d55c64ae50e7464a4609f"},
    {RCF_CAPSULE_TEST,0xb6u,RC_FIELD_SCAN,"75b04c1191ba1a49649211130caa4a86fa249e1dc7a128b81adabd2c64a9a27f"},
    {RCF_SPHERE_TEST,0x30u,RC_FIELD_SCAN,"51a3c39792b3cd5b9e9d70944e4fa962125ee17de6aa404deef7133de6cf4eb7"},
    {RCF_BOX_TEST,0x7eu,RC_FIELD_SCAN,"559174e4886c341b761a5cd58c7ee90992470c8711c690f49c7e37b963150637"},
    {RCF_RNG_FLOAT,0x78u,RC_FIELD_SCAN,"584854a7bdbf956043c7756157888674152bd0ffc0a307c00f29537332e8780e"},
    {RCF_FIELD_OFFSET_OWN,0x8u,RC_FIELD_SCAN,"d3c2b3dff257501267af09ba89ef41d777b66c75c68cc0bbcdb4475c74da81c3"},
    {RCF_FIELD_OFFSET_NONE,0x8u,RC_FIELD_SCAN,"fe6a0a558f18010c0459800522a4e2e276c98248ff845251ee0d1a61e1cb98bb"},
    {RCF_FIELD_OFFSET_FOG,0x8u,RC_FIELD_SCAN,"2b1b60d61b4f548a6c131463f789e4c795ef25e2fa55b9e3948120e1631c2b17"},
    {RCF_FIELD_OFFSET_CLOUD,0x8u,RC_FIELD_SCAN,"f9a1bafd46233a548901b9c64a9231487918421c117dd439b954b73aae42200a"},
    {RCF_FIELD_TRUE,0x3u,RC_FIELD_SCAN,"e18aacce29affcdddaa5f641ac1ec12552e0fe9d066e6408941b1792818b8619"},
    {RCF_FIELD_FALSE,0x3u,RC_FIELD_SCAN,"01cb47d078b4841b8408ec4fe278efa83115c6f6e101972987507d2b2b57dcf0"},
    /* quiet_cells (lockstep_quiet_cells.h): 0xee7290's walk of the cluster's regions for an entry, from the reset of its
     * work list to the test of that list, and the bounds getter it calls per region. */
    {RCF_QUIET_WALK,0x547u,RC_QUIET_CELLS,"ab9d4193bf744e4b984aec20fcff6b434e8e78761147c350f5d8c7a121322fb1"},
    {RCF_QUIET_BOUNDS,0x1bu,RC_QUIET_CELLS,"dbe61a15eeac04d8a15ad65e9ab72e27ddf4340a5df1384cd9f526fada43627d"}};
static const char *const rc_group_names[RC_GROUPS]={"region","fields","traffic","effects","effect_rows","highway","scenes","context","policy",
                                                     "shape_refresh","mining","xs_detail","camera_probe","highway_rows","highway_speed","sound_rng","view_scenes","field_fill","traffic_views","traffic_rows","traffic_pass","field_stores","region_sim","effect_views","field_scan","quiet_cells"};
static int rc_mode,rc_installed,rc_restored,rc_patched;
static unsigned rc_armed_groups,rc_installed_groups;
static unsigned char *rc_page,*rc_stubs;
static unsigned char rc_site_done[RC_SITES],rc_call_done[RC_CALLS],rc_jump_done[RC_JUMPS];
static unsigned rc_stop=RC_STOP_REASON; /* the stop reason of the last failure: 165, or a group's own */
static unsigned rc_next; /* the stand-in camera written by the next update */
static unsigned rc_next2; /* the same for viewpoint 2 */
static void *volatile rc_vp2_zone,*volatile rc_vp2_sector; /* viewpoint 2's class-0x6d and class-0x58 ancestors */
static uint64_t rc_vp2_id,rc_vp2_key,rc_vp2_updates,rc_uncovered_ticks;
static unsigned rc_uncovered_now; /* latched view points in neither stand-in's sector */
static void *volatile rc_view_zone,*volatile rc_view_sector; /* the viewpoint's class-0x6d and class-0xf ancestors (itself included) */
static void *volatile rc_view_sector58,*volatile rc_vp2_cluster; /* viewpoint 1's class-0x58 (Sector), viewpoint 2's class-0xf (Cluster) */
static int rc_policy; /* native_gate_viewpoint_policy armed: the traffic/highway sites take the thunk form */
static volatile LONG64 rc_picks,rc_picks_two,rc_hw_others_set,rc_hw_others_asked;
static volatile LONG64 rc_site_picks[RC_SITES];
#define RC_PICK_ROWS 65536u
typedef struct {uint64_t tick,key,runtime;uint32_t site,a,b,pend;unsigned char two,mover,has_pos,has_ab;float pos[3];} rc_pick_row_t;
static rc_pick_row_t rc_pick_ring[RC_PICK_ROWS];
static volatile LONG64 rc_pick_rows;
static unsigned rc_pick_rows_ticks;
static uint64_t rc_pick_rows_from;   /* 0: rows for ticks 1..ticks; else for from..from+ticks (a window late in a run, a joiner's handover) */
static uint64_t rc_updates,rc_native_frames,rc_viewpoint_id,rc_viewpoint_key,rc_tick=UINT64_MAX,rc_install_tick,rc_install_waits;
static volatile LONG64 rc_stub_calls[RC_CALLS];
static volatile LONG64 rc_context_skipped; /* SetParent's context call with a stand-in and no live camera */
typedef void (*rc_context_fn)(void *,void *,void *);
static rc_context_fn rc_context_native; /* tests only: replaces image+0x97dff0 */
static volatile LONG64 rc_failures;
static const char *rc_stage="idle";
typedef char (*rc_is_class_fn)(void *,int);
static int rc_fail(const char *why) {rc_stage=why;InterlockedIncrement64(&rc_failures);return 0;}
static int32_t rc_disp_to(unsigned site,const void *target) {return (int32_t)((intptr_t)target-(intptr_t)(X4P(site)+7));}
static int32_t rc_rel_to(unsigned call,const void *target) {return (int32_t)((intptr_t)target-(intptr_t)(X4P(call)+5));}
static int rc_reach(intptr_t d) {return d>=INT32_MIN && d<=INT32_MAX;}
static unsigned rc_site_target(unsigned i) {return rc_sites[i].slot==RC_SLOT_UNIVERSE?RC_UNIVERSE:rc_sites[i].slot==RC_SLOT_SETTINGS?RC_SETTINGS:RC_CUTSCENE;}
static unsigned char *rc_slot(unsigned i) {return rc_page+8u*rc_sites[i].slot;}
/* The page's slots (the stand-in managers, the shadow universe, the settings stand-in) and the settings stand-in's
 * effect distance (header, Effect distance); rc_page_slots_ok: all of them as written. */
static void rc_page_slots(void) {
    void *slots[4]={rc_page+RC_MANAGER,rc_page+RC_SHADOW,rc_page+RC_MANAGER2,rc_page+RC_SETTINGS_SHADOW};
    const float distance=RC_EFFECT_DISTANCE;memcpy(rc_page,slots,sizeof(slots));memcpy(rc_page+RC_SETTINGS_SHADOW+0x24,&distance,4);
}
static int rc_page_slots_ok(void) {
    void *slots[4];float distance=0;memcpy(slots,rc_page,sizeof(slots));memcpy(&distance,rc_page+RC_SETTINGS_SHADOW+0x24,4);
    return slots[0]==rc_page+RC_MANAGER && slots[1]==rc_page+RC_SHADOW && slots[2]==rc_page+RC_MANAGER2 &&
           slots[3]==rc_page+RC_SETTINGS_SHADOW && distance==RC_EFFECT_DISTANCE;
}
/* The player's own effect distance (X4's settings +0x24), for the status; -1 when unreadable. */
static float rc_own_effect_distance(void) {
    void *settings=NULL;float own=-1.0f;
    if(!read_local(X4P(RC_SETTINGS),&settings,8) || !settings || !read_local((unsigned char *)settings+0x24,&own,4) || !isfinite(own)) return -1.0f;
    return own;
}
/* The load window (header, Effect distance): from the effects group's arm until its install X4's own field holds
 * RC_EFFECT_DISTANCE and the player's value waits in rc_effect_own. 0 when the settings cannot be read. */
static float rc_effect_own=-1.0f;
static int rc_effect_held;
static int rc_effect_hold(void) {
    if(rc_effect_held) return 1;
    unsigned char *settings=NULL;float own=-1.0f;
    if(!read_local(X4P(RC_SETTINGS),&settings,8) || !settings || ((uintptr_t)settings&3u) || !read_local(settings+0x24,&own,4) || !isfinite(own)) return 0;
    const float fixed=RC_EFFECT_DISTANCE;LONG bits;memcpy(&bits,&fixed,4);
    rc_effect_own=own;InterlockedExchange((volatile LONG *)(settings+0x24),bits);rc_effect_held=1;return 1;
}
/* The player's value back into X4's field, unless the menu wrote another one while it was held. */
static void rc_effect_give_back(void) {
    if(!rc_effect_held) return;
    unsigned char *settings=NULL;
    if(read_local(X4P(RC_SETTINGS),&settings,8) && settings && !((uintptr_t)settings&3u)) {
        const float fixed=RC_EFFECT_DISTANCE;LONG held,own;memcpy(&held,&fixed,4);memcpy(&own,&rc_effect_own,4);
        InterlockedCompareExchange((volatile LONG *)(settings+0x24),own,held);
    }
    rc_effect_held=0;
}
static unsigned char *rc_stub(unsigned i) {return rc_stubs+0x20u*i;}
/* The thunk of policy site i (sites with an object, in table order); NULL for others. */
static unsigned char *rc_thunk(unsigned i) {
    if(!rc_stubs || i>=RC_SITES || !rc_sites[i].object) return NULL;
    unsigned k=0;for(unsigned j=0;j<i;j++) k+=rc_sites[j].object!=RC_OBJ_NONE;
    return rc_stubs+RC_THUNKS+RC_THUNK_SIZE*k;
}
/* The original seven bytes of site i and its thunk form (call rel32 to the thunk, 66 90). */
static void rc_site_original(unsigned i,unsigned char out[7]) {
    memcpy(out,rc_sites[i].prefix,3);int32_t d=rc_disp_to(rc_sites[i].rva,X4P(rc_site_target(i)));memcpy(out+3,&d,4);
}
static int rc_site_thunk_form(unsigned i,unsigned char out[7]) {
    unsigned char *code=rc_thunk(i);if(!code) return 0;
    int32_t d=(int32_t)((intptr_t)code-(intptr_t)(X4P(rc_sites[i].rva)+5));
    out[0]=0xe8;memcpy(out+1,&d,4);out[5]=0x66;out[6]=0x90;return 1;
}
/* 0 original, 1 ours (the page slot), 2 ours (the policy thunk), -1 anything else. */
static int rc_site_state(unsigned i) {
    unsigned char now[7],code[7];if(!read_local(X4P(rc_sites[i].rva),now,7)) return -1;
    if(rc_site_thunk_form(i,code) && !memcmp(now,code,7)) return 2;
    if(memcmp(now,rc_sites[i].prefix,3)) return -1;
    int32_t d;memcpy(&d,now+3,4);
    if(d==rc_disp_to(rc_sites[i].rva,X4P(rc_site_target(i)))) return 0;
    if(rc_page && d==rc_disp_to(rc_sites[i].rva,rc_slot(i))) return 1;
    return -1;
}
/* 0 original (the native callee), 1 ours (its stub), -1 anything else. */
static int rc_call_state(unsigned i) {
    unsigned char now[5];if(!read_local(X4P(rc_calls[i].rva),now,5) || now[0]!=0xe8) return -1;
    int32_t d;memcpy(&d,now+1,4);
    if(d==rc_rel_to(rc_calls[i].rva,X4P(rc_calls[i].target))) return 0;
    if(rc_stubs && d==rc_rel_to(rc_calls[i].rva,rc_stub(i))) return 1;
    return -1;
}
/* Jump i: its thunk on the stub page; the patched form jmp rel32 + 66 90. */
static unsigned char *rc_jump_stub(unsigned i) {return rc_stubs?rc_stubs+RC_JUMP_STUBS+0x80u*i:NULL;}
static int rc_jump_form(unsigned i,unsigned char out[7]) {
    unsigned char *stub=rc_jump_stub(i);if(!stub) return 0;
    int32_t d=(int32_t)((intptr_t)stub-(intptr_t)(X4P(rc_jumps[i].rva)+5));
    out[0]=0xe9;memcpy(out+1,&d,4);out[5]=0x66;out[6]=0x90;return 1;
}
/* 0 original, 1 ours (the jump), -1 anything else. */
static int rc_jump_state(unsigned i) {
    unsigned char now[7],code[7];if(!read_local(X4P(rc_jumps[i].rva),now,7)) return -1;
    if(!memcmp(now,RC_JUMP_ORIGINAL(i),7)) return 0;
    return rc_jump_form(i,code) && !memcmp(now,code,7)?1:-1;
}
/* Pins of the given groups; sites, calls and jumps inside a pin read as the originals. */
/* A copy of image bytes [rva, rva+size) with every site, call and jump of ours read as the original
 * (0 when one of them holds a foreign value). Also used by the mass traffic pins over Zone::Move. */
static int rc_read_original(unsigned rva,unsigned char *copy,unsigned size) {
        for(unsigned i=0;i<RC_SITES;i++) {
            unsigned at=rc_sites[i].rva;if(at<rva || at+7>rva+size) continue;
            if(rc_site_state(i)<0) return 0;
            rc_site_original(i,copy+(at-rva));
        }
        for(unsigned i=0;i<RC_CALLS;i++) {
            unsigned at=rc_calls[i].rva;if(at<rva || at+5>rva+size) continue;
            if(rc_call_state(i)<0) return 0;
            int32_t d=rc_rel_to(at,X4P(rc_calls[i].target));memcpy(copy+(at-rva)+1,&d,4);
        }
        for(unsigned i=0;i<RC_JUMPS;i++) {
            unsigned at=rc_jumps[i].rva;if(at<rva || at+7>rva+size) continue;
            if(rc_jump_state(i)<0) return 0;
            memcpy(copy+(at-rva),RC_JUMP_ORIGINAL(i),7);
        }
        return 1;
}
static int rc_pins_ok(unsigned groups) {
    static unsigned char copy[0x700];
    for(unsigned p=0;p<RC_PINS;p++) {
        if(!(groups&(1u<<rc_pins[p].group))) continue;
        unsigned rva=rc_pins[p].rva,size=rc_pins[p].size;
        if(size>sizeof(copy) || !read_local(X4P(rva),copy,size) || !rc_read_original(rva,copy,size)) return 0;
        hwp_original_view(rva,copy,size);   /* lockstep_highway_players.h: its sites inside the flight model's pins read as X4's */
        if(!hash_ok(copy,size,rc_pins[p].sha)) return 0;
    }
    return 1;
}
/* 4 bytes by CAS of each aligned 16-byte block they touch (several straddle two;
 * written only while no pass can run). */
static int rc_cas4(unsigned at,int32_t expected,int32_t value) {
    unsigned char e[4],v[4];memcpy(e,&expected,4);memcpy(v,&value,4);
    return view_cas_bytes(at,e,v,4);
}
/* No pass that reads a patched site can be running (region: the region pass,
 * traffic: the mass traffic pass; fields run on the simulation thread): no task
 * yet, or its last pass done (the next kick comes from the MoveWorker's frame end). */
static int rc_passes_idle(void) {
    unsigned char *task;
    const unsigned context=rc_armed_groups&(1u<<RC_CONTEXT); /* SetParent runs in both passes too */
    if((context || (rc_armed_groups&(1u<<RC_REGION))) && (task=mt_task(&mt_region)) && !mt_pass_idle(&mt_region,task)) return 0;
    if((context || (rc_armed_groups&(1u<<RC_TRAFFIC))) && (task=mt_task(&mt_traffic)) && !mt_ready(&mt_traffic,task)) return 0;
    return 1;
}
static void *volatile *rc_manager_camera(void) {return (void *volatile *)(rc_page+RC_MANAGER+0xb0);}
static void *volatile *rc_shadow_player(void) {return (void *volatile *)(rc_page+RC_SHADOW+0x230);}
static void *volatile *rc_shadow_camera(void) {return (void *volatile *)(rc_page+RC_SHADOW+0x3d0);}
static void *volatile *rc_manager2_camera(void) {return (void *volatile *)(rc_page+RC_MANAGER2+0xb0);}
static void *volatile *rc_k_manager_camera(unsigned k) {return (void *volatile *)(rc_page+rc_k_manager[k]+0xb0);}
/* The world going or gone: X4's teardown under way (appStateFlags & 8, set by 0x122b360 and 0x9ec1d0 while they run and
 * cleared when they return; lockstep_mass_traffic.h MT_TEARDOWN), or g_Universe no longer the universe the stand-ins were
 * latched in. From the first sight on (rc_gone, kept until the next install) no stand-in answers: every stub asks X4, and
 * the shadow universes hold X4's own player and camera again (rc_standins_off, once). 5 Dec, three 'leave' runs on rc3
 * (with and without pageprot): the leaver's Exit to main menu; after the teardown had returned, X4's camera update
 * 0x9fdef0 asked 0x9f9da0 at 0x9fe2e0 through the stub, whose stand-in camera still held the view point the teardown had
 * freed (rc_controllable_of: a handled fault in read_local, rc_ancestor), and that X4 ended with 574 instead of reaching
 * the start menu. The flag alone is not enough (it is down again by then), hence the universe and the latch: the main
 * thread's frame wait looks every 16 ms while a frame runs (rc_teardown_watch, lockstep_render_midstep.h), every stub read
 * and every frame look as well. Before an install (a joiner's own load) nothing is kept. */
static volatile LONG rc_gone;                    /* the world went: the stand-ins are off until the next install */
static void *volatile rc_universe;               /* g_Universe when the stand-ins were first latched (rc_frame_body) */
static volatile LONG64 rc_gone_asks,rc_gone_offs;   /* stub reads answered by X4 since; times the stand-ins went off */
static void rc_standins_off(void);
static int rc_world_gone(void) {
    if(InterlockedCompareExchange(&rc_gone,0,0)) return 1;
    if(!rc_installed) return 0;
    void *const latched=rc_universe,*const now=image?*(void *volatile *)(X4P(RC_UNIVERSE)):NULL;
    if(!mt_world_going() && (!latched || now==latched)) return 0;
    if(!InterlockedExchange(&rc_gone,1)) {InterlockedIncrement64(&rc_gone_offs);rc_standins_off();}
    return 1;
}
/* The main thread's frame wait (lockstep_render_midstep.h rmid_wait): a teardown seen while it runs. */
static void rc_teardown_watch(void) {if(rc_installed && rc_page) rc_world_gone();}
/* A stand-in camera as the stubs read it: none once the world went. */
static void *rc_standin(void *volatile *slot) {
    if(!rc_page) return NULL;
    if(rc_world_gone()) {InterlockedIncrement64(&rc_gone_asks);return NULL;}
    return *slot;
}
/* Stand-ins 2..7 (k): the first view point of each sector neither view point 1 nor 2 is in, slot order, while
 * native_gate_viewpoint_standins allows (rc_standins_max, 2..VIEW_MAX); rc_more of them are set. */
static unsigned rc_standins_max=2u,rc_standins_armed,rc_k_next[VIEW_MAX];
static volatile LONG rc_more;
static void *volatile rc_k_sector[VIEW_MAX],*volatile rc_k_cluster[VIEW_MAX],*volatile rc_k_zone[VIEW_MAX];
static void *rc_k_cluster_of(unsigned k);
/* Replacements reached through the stubs: the stand-in's answer while it is set. */
static void *rc_fv_highway_zone(void);
static int rc_is_class(void *object,int klass);
static int rc_fill_views; /* field_fill 'views': every view point (lockstep_region_camera.h field_fill) */
static unsigned rc_fv_highway;   /* Field::vfunc10 in progress: view point 1 rides a highway, the camera zone is another's */
static DWORD rc_fv_thread;       /* the thread of the Field::vfunc10 in progress */
static __declspec(align(16)) float rc_fv_camera[4]; /* its camera offset (0x97a300 at 0xedc629) */
static void **rc_camera_zone(void *unused,void **out) {
    InterlockedIncrement64(&rc_stub_calls[0]);
    if(rc_standin(rc_manager_camera())) {
        void *zone=rc_view_zone,*other=NULL;
        rc_fv_thread=GetCurrentThreadId();memset(rc_fv_camera,0,sizeof(rc_fv_camera));rc_fv_highway=0;
        /* 'views': view point 1 in a highway (X4 keeps no field object then) and another view point outside one: that one's
         * zone, so Field::vfunc10 still tests its objects and spawns what the fill gave it (rc_fv_gtr, rc_fv_offset). */
        if(rc_fill_views && zone && rc_is_class(zone,0x33) && (other=rc_fv_highway_zone())!=NULL) {zone=other;rc_fv_highway=1;}
        *out=zone;return out;
    }
    return ((void **(*)(void *,void **))(void *)(X4P(rc_calls[0].target)))(unused,out);
}
static int rc_object_two(void *object,unsigned kind);
static int rc_object_k(void *object,unsigned kind);
static void rc_pick_note(uint32_t site,void *object,unsigned kind,int two);
/* 0x9fcad0 (the camera's class-0xf Cluster) at 0x83f2ff; the stub puts 0x83ef20's component (r12) in r8. */
static void **rc_camera_sector(void *unused,void **out,void *object) {
    InterlockedIncrement64(&rc_stub_calls[1]);const int k=rc_object_k(object,RC_OBJ_R12);
    if(rc_policy && rc_pick_rows_ticks && object) rc_pick_note(0x101u,object,RC_OBJ_R12,k);
    if(k) {*out=rc_k_cluster_of((unsigned)k);return out;}
    if(rc_standin(rc_manager_camera())) {*out=rc_view_sector;return out;}
    return ((void **(*)(void *,void **))(void *)(X4P(rc_calls[1].target)))(unused,out);
}
/* 0x9f9da0(unused, out) for the viewpoint: its class-0x75 ancestor (itself
 * included), then upwards every class-0x6f parent that is also class 0x75
 * replaces it until a class-0x6f parent is not (the native walk from the
 * camera anchor). */
static void *rc_ancestor(void *object,int klass);
static int rc_is_class(void *object,int klass) {
    void **vtable=NULL;rc_is_class_fn is_class=NULL;
    return object && read_local(object,&vtable,8) && vtable && read_local((unsigned char*)vtable+0x11e8,&is_class,8) && is_class && is_class(object,klass);
}
/* Viewpoint 2 is latched in a sector other than viewpoint 1's. */
static int rc_two_sectors(void) {return rc_policy && rc_standin(rc_manager2_camera()) && rc_vp2_sector && rc_vp2_sector!=rc_view_sector58;}
/* The controllable of a stand-in camera, as 0x9f9da0 finds it from its anchor. */
static unsigned char *rc_controllable_of(void *camera) {
    void *viewpoint=NULL;read_local((unsigned char*)camera+0x770,&viewpoint,8);
    unsigned char *p=viewpoint?rc_ancestor(viewpoint,0x75):NULL,*found=p;
    while(p) {
        unsigned char *parent=NULL;if(!read_local(p+0x70,&parent,8)) break;
        for(p=NULL;parent;) {
            if(rc_is_class(parent,0x6f)) {if(rc_is_class(parent,0x75)) {found=parent;p=parent;} break;}
            if(!read_local(parent+0x70,&parent,8)) break;
        }
    }
    return found;
}
static void rc_hw_others(void *first);
static void **rc_controllable(unsigned call,void *unused,void **out) {
    InterlockedIncrement64(&rc_stub_calls[call]);void *camera=rc_standin(rc_manager_camera());
    /* every further stand-in's highway, before X4's block sets view point 1's ('every player's highway frame' above) */
    if(camera && call==4u && rc_two_sectors()) rc_hw_others(camera);
    if(!camera) return ((void **(*)(void *,void **))(void *)(X4P(rc_calls[call].target)))(unused,out);
    *out=rc_controllable_of(camera);
    return out;
}
static void **rc_controllable_a(void *unused,void **out) {return rc_controllable(4,unused,out);}
static void **rc_controllable_b(void *unused,void **out) {return rc_controllable(5,unused,out);}
/* 0x9f9eb0 (the active camera) at 0x8ab40a; the stub puts 0x8ab1e0's traffic object (r12) in rcx. */
/* EffectObject creation's camera position (0xd723e8, the policy's; 0x9fcb90's form: the 16 bytes of the camera's
 * GetOffset translation into out, out back): header, Effects. frame is 0xd717a0's rbp (the effect's position at -0x80). */
#define RC_EFFECT_CAMERA_CALL 56u
#define RC_GET_OFFSET 0x97a300u
#define RC_EFFECT_POSROT 0x2cc01d0u   /* 0x9fcb90's three rows for the PosRot it hands GetOffset (+0x10 apart) */
#define RC_EFFECT_TIME 0x3f0u         /* [rbp+0x3f0]: 0xd717a0's seventh argument, the effect's time (xmm15, xmm2 at the call) */
static volatile LONG64 rc_effect_policy_own,rc_effect_policy_standin,rc_effect_policy_near,rc_effect_policy_first;
static void *(*rc_effect_native)(void *,void *,void *,void *);   /* tests: in place of 0x9fcb90 */
static void (*rc_get_offset_native)(void *,void *);               /* tests: in place of 0x97a300 */
static void rc_gtr(void *self,float out[16],double time,void *ancestor);
static int rc_effect_own_ship(unsigned char *owner) {
    for(unsigned k=2;k<=PILOT_SLOTS;k++) {
        const unsigned char *ship=pslots[k].seated?pslots[k].ship:NULL;
        if(!ship) continue;
        unsigned char *p=owner;
        for(unsigned depth=0;p && depth<12;depth++) {if(p==ship) return 1;p=*(unsigned char *volatile *)(p+0x70);}
    }
    return 0;
}
/* The latched view point of the owner's sector nearest to the effect (header, Every player's surroundings): its
 * translation in the owner's frame into out (16 bytes, as GetOffset answers a stand-in camera anchored there); 0 when
 * there is none (no latch, no view point in that sector, no frame): the caller answers as before. Ties go to the
 * lower view point index (slot order), so every client picks the same one. */
static void *volatile rc_vp_sector[VIEW_MAX];   /* the latched view points' sectors (rc_frame_body), NULL unknown */
/* The owner's class-0x58 ancestor (itself included), walked as rc_object_k walks its object: the hot path, the object
 * live in the native caller. */
static void *rc_effect_sector(unsigned char *p) {
    for(unsigned depth=0;p && depth<17;depth++) {
        void **vtable=*(void **volatile *)p;rc_is_class_fn is_class=vtable?(rc_is_class_fn)vtable[0x11e8/8]:NULL;
        if(!is_class) return NULL;
        if(is_class(p,0x58)) return p;
        p=*(unsigned char *volatile *)(p+0x70);
    }
    return NULL;
}
static int rc_effect_nearest(void *out,const unsigned char *frame,unsigned char *owner) {
    if(!frame || !view_latched || !view_count) return 0;
    void *const sector=rc_effect_sector(owner);
    if(!sector) return 0;
    double time=0;float effect[4];
    memcpy(&time,frame+RC_EFFECT_TIME,8);memcpy(effect,frame-0x80,16);
    if(!isfinite(time) || !isfinite(effect[0]) || !isfinite(effect[1]) || !isfinite(effect[2])) return 0;
    __attribute__((aligned(16))) float best[16];float best_d2=0.0f;int found=-1;
    for(unsigned i=0;i<view_count && i<VIEW_MAX;i++) {
        void *p=view_points[i];uint64_t pid=0;
        if(!p || rc_vp_sector[i]!=sector || !read_local((unsigned char*)p+8,&pid,8) || pid!=view_ids[i]) continue;
        __attribute__((aligned(16))) float m[16];
        rc_gtr(p,m,time,owner);
        const float dx=m[0]-effect[0],dy=m[1]-effect[1],dz=m[2]-effect[2],d2=dx*dx+dy*dy+dz*dz;
        if(!isfinite(d2)) continue;
        if(found<0 || d2<best_d2) {best_d2=d2;memcpy(best,m,sizeof(best));found=(int)i;}
    }
    if(found<0) return 0;
    memcpy(out,best,16);
    InterlockedIncrement64(found?&rc_effect_policy_near:&rc_effect_policy_first);
    if(rc_pick_rows_ticks) rc_pick_note(0x10au,owner,RC_OBJ_R12,found);
    return 1;
}
static void *rc_effect_camera(void *unused,void *out,unsigned char *frame,unsigned char *owner) {
    InterlockedIncrement64(&rc_stub_calls[RC_EFFECT_CAMERA_CALL]);
    if(rc_policy && owner && out) {
        if(frame && rc_effect_own_ship(owner)) {memcpy(out,frame-0x80,16);InterlockedIncrement64(&rc_effect_policy_own);return out;}
        if(rc_effect_nearest(out,frame,owner)) return out;
        const int k=rc_object_k(owner,RC_OBJ_R12);
        void *camera=k==1?rc_standin(rc_manager2_camera()):k>1?rc_standin(rc_k_manager_camera((unsigned)k)):NULL;
        if(camera) {
            __attribute__((aligned(16))) unsigned char posrot[0x40];
            memset(posrot,0,0x10);memcpy(posrot+0x10,X4P(RC_EFFECT_POSROT),0x30);
            (rc_get_offset_native?rc_get_offset_native:(void (*)(void *,void *))(void *)(X4P(RC_GET_OFFSET)))(camera,posrot);
            memcpy(out,posrot,16);InterlockedIncrement64(&rc_effect_policy_standin);
            if(rc_pick_rows_ticks) rc_pick_note(0x109u,owner,RC_OBJ_R12,k);
            return out;
        }
    }
    return (rc_effect_native?rc_effect_native:(void *(*)(void *,void *,void *,void *))(void *)(X4P(rc_calls[RC_EFFECT_CAMERA_CALL].target)))(unused,out,frame,owner);
}
static void *rc_active_camera(void *object) {
    InterlockedIncrement64(&rc_stub_calls[2]);void *camera=rc_standin(rc_manager_camera());
    const int k=camera?rc_object_k(object,RC_OBJ_R12_TRAFFIC):0;
    if(rc_policy && rc_pick_rows_ticks && object) rc_pick_note(0x102u,object,RC_OBJ_R12_TRAFFIC,k);
    if(k) return k==1?rc_standin(rc_manager2_camera()):rc_standin(rc_k_manager_camera((unsigned)k));
    return camera?camera:((void *(*)(void))(void *)(X4P(rc_calls[2].target)))();
}
/* The scene choice's active-camera calls: viewpoint 2 while its stand-in is set. */
static void **rc_scene_ancestor(unsigned call,void *unused,void **out,void *volatile *answer) {
    InterlockedIncrement64(&rc_stub_calls[call]);
    if(rc_standin(rc_manager2_camera())) {*out=*answer;return out;}
    return ((void **(*)(void *,void **))(void *)(X4P(rc_calls[call].target)))(unused,out);
}
static void **rc_scene_sector6(void *unused,void **out) {return rc_scene_ancestor(6,unused,out,&rc_vp2_sector);}
static void **rc_scene_zone7(void *unused,void **out) {return rc_scene_ancestor(7,unused,out,&rc_vp2_zone);}
static void *rc_scene_active8(void) {
    InterlockedIncrement64(&rc_stub_calls[8]);void *camera=rc_standin(rc_manager2_camera());
    return camera?camera:((void *(*)(void))(void *)(X4P(rc_calls[8].target)))();
}
static void **rc_scene_sector9(void *unused,void **out) {return rc_scene_ancestor(9,unused,out,&rc_vp2_sector);}
static void **rc_scene_sector10(void *unused,void **out) {return rc_scene_ancestor(10,unused,out,&rc_vp2_sector);}
/* SetParent's camera context call (0x6ce60d): the anchor test above it read the
 * shadow universe; the events go out for the live player camera, as natively. */
static void rc_context_events(void *camera,void *old_parent,void *new_parent) {
    InterlockedIncrement64(&rc_stub_calls[RC_CONTEXT_CALL]);
    if(rc_page && (camera==rc_page+RC_CAMERAS || camera==rc_page+RC_CAMERAS+RC_CAMERA_SIZE)) {
        unsigned char *universe=*(unsigned char*volatile*)(X4P(RC_UNIVERSE));camera=NULL;
        if(universe) read_local(universe+0x3d0,&camera,8);
        if(!camera) {InterlockedIncrement64(&rc_context_skipped);return;}
    }
    (rc_context_native?rc_context_native:(rc_context_fn)(void *)(X4P(rc_calls[RC_CONTEXT_CALL].target)))(camera,old_parent,new_parent);
}
/* Effect deferral rows (diagnostic). */
typedef struct {uint64_t tick,key,time,now,word;uint32_t delay;unsigned char deferred,klass,unreadable;} rc_effect_row_t;
static rc_effect_row_t rc_effect_ring[RC_EFFECT_ROW_RING];
static volatile LONG64 rc_effect_rows;
static void rc_effect_note(uint64_t element,uint64_t context,uint64_t time) {
    rc_effect_row_t r;memset(&r,0,sizeof(r));r.tick=stats.issued;r.time=time;r.klass=WORLD_KEY_NONE;
    void **tls=*(void***)((unsigned char*)NtCurrentTeb()+0x58);void *owner=NULL;uint64_t runtime=0;unsigned klass=WORLD_KEY_NONE;float delay=0;double now=0,shot;
    if(!tls || !tls[0] || !read_local((unsigned char*)tls[0]+0x300,&r.now,8) || !read_local((unsigned char*)tls[0]+0x318,&r.word,8) ||
       !read_local((void*)(uintptr_t)(element+0x68),&r.delay,4)) r.unreadable=1;
    if(context && read_local((void*)(uintptr_t)(context+0x38),&owner,8) && owner && read_local((unsigned char*)owner+8,&runtime,8) && runtime)
        {r.key=world_identity_key(runtime,&klass);r.klass=(unsigned char)klass;}
    memcpy(&delay,&r.delay,4);memcpy(&now,&r.now,8);memcpy(&shot,&time,8);
    r.deferred=!r.unreadable && (double)delay+shot>now;
    LONG64 index=InterlockedIncrement64(&rc_effect_rows)-1;rc_effect_ring[(uint64_t)index%RC_EFFECT_ROW_RING]=r;
}
typedef void *(*rc_creator_fn)(void *,void *,void *,void *,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t);
static void *rc_effect_creator(void *a1,void *a2,void *a3,void *a4,uint64_t a5,uint64_t a6,uint64_t a7,uint64_t a8,uint64_t a9,
                               uint64_t a10,uint64_t a11,uint64_t a12) {
    InterlockedIncrement64(&rc_stub_calls[3]);rc_effect_note(a5,a6,a8);
    return ((rc_creator_fn)(void *)(X4P(rc_calls[3].target)))(a1,a2,a3,a4,a5,a6,a7,a8,a9,a10,a11,a12);
}
static int rc_effect_row(uint64_t index,char *out,size_t cap) {
    LONG64 count=InterlockedCompareExchange64(&rc_effect_rows,0,0);int n;
    if((LONG64)index>=count) return 0;
    if(count>(LONG64)RC_EFFECT_ROW_RING && index<(uint64_t)(count-(LONG64)RC_EFFECT_ROW_RING))
        return (n=snprintf(out,cap,"index=%llu evicted=1",(unsigned long long)index))>0 && (size_t)n<cap?n:0;
    const rc_effect_row_t *r=&rc_effect_ring[index%RC_EFFECT_ROW_RING];
    n=snprintf(out,cap,"index=%llu tick=%llu key=%016llx klass=%u delay=%08x time=%016llx now=%016llx deferred=%u unreadable=%u word=%016llx",
        (unsigned long long)index,(unsigned long long)r->tick,(unsigned long long)r->key,(unsigned)r->klass,r->delay,
        (unsigned long long)r->time,(unsigned long long)r->now,(unsigned)r->deferred,(unsigned)r->unreadable,(unsigned long long)r->word);
    return n>0 && (size_t)n<cap?n:0;
}
/* A stand-in camera at the viewpoint's origin. Only pointers change between
 * writes, each by one aligned store. */
static void rc_write_camera(unsigned char *camera,void *viewpoint) {
    static const float rows[12]={1,0,0,0, 0,1,0,0, 0,0,1,0};
    for(unsigned b=0;b<2;b++) {
        unsigned char *bank=camera+b*RC_BANK,*entry=bank+0x40;uint64_t capacity=8,count=1;
        memcpy(entry+0x20,rows,sizeof(rows));memset(entry+0x10,0,16);
        memcpy(bank+0x2c0,&capacity,8);memcpy(bank+0x2d0,&count,8);
        InterlockedExchangePointer((void *volatile *)(bank+0x30),viewpoint);InterlockedExchangePointer((void *volatile *)entry,viewpoint);
    }
    memset(camera+0x590,0,16);memcpy(camera+0x5a0,rows,sizeof(rows)); /* local PosRot: translation, three rows */
    int32_t mode=1;memcpy(camera+0x868,&mode,4);
    InterlockedExchangePointer((void *volatile *)(camera+0x770),viewpoint);InterlockedExchangePointer((void *volatile *)(camera+0x778),viewpoint);
}
/* The first of object and its ancestors (+0x70) of the class, through the vtable's
 * class test (slot 0x11e8 / 8), read-only otherwise. */
/* The policy's choice for an object: 1 when it sits in viewpoint 2's sector and
 * viewpoint 1 is elsewhere (a mass traffic object through its zone). Hot path
 * (every traffic test and highway update while the view points are apart): the
 * object is live in the native caller, which walks the same fields itself
 * (+0x70 parents through the class test slot, the traffic object's zone), so
 * they are read directly here instead of through read_local's system call. */
static int rc_object_two(void *object,unsigned kind) {return rc_object_k(object,kind)!=0;}
/* The stand-in for the object's sector: 1 view point 2's, 2..7 a further one's, 0 view point 1 (or none). */
static int rc_object_k(void *object,unsigned kind) {
    if(!object || !rc_two_sectors()) return 0;
    unsigned char *p=object;
    if(kind==RC_OBJ_R12_TRAFFIC) {
        unsigned char *zone=*(unsigned char *volatile *)(p+0x108);
        p=zone?zone:*(unsigned char *volatile *)(p+0x100);
    }
    void *vp2=rc_vp2_sector;const LONG more=rc_more;
    for(unsigned depth=0;p && depth<17;depth++) {
        void **vtable=*(void **volatile *)p;rc_is_class_fn is_class=vtable?(rc_is_class_fn)vtable[0x11e8/8]:NULL;
        if(!is_class) return 0;
        if(is_class(p,0x58)) {
            if(p==vp2) return 1;
            for(LONG k=2;k<2+more && k<(LONG)VIEW_MAX;k++) if(p==rc_k_sector[k]) return (int)k;
            return 0;
        }
        p=*(unsigned char *volatile *)(p+0x70);
    }
    return 0;
}
static void *rc_k_cluster_of(unsigned k) {return k==1?rc_vp2_cluster:k<VIEW_MAX?rc_k_cluster[k]:NULL;}
/* A policy row (diagnostic) for an object the policy decided on. */
static void rc_pick_note_full(uint32_t site,void *object,unsigned kind,int two,const float *pos,const uint32_t *ab) {
    if(!rc_pick_rows_ticks || stats.issued<rc_pick_rows_from || stats.issued>rc_pick_rows_from+rc_pick_rows_ticks) return;
    rc_pick_row_t r;memset(&r,0,sizeof(r));r.tick=stats.issued;r.site=site;r.two=(unsigned char)two;
    if(pos) {r.has_pos=1;memcpy(r.pos,pos,12);}
    if(ab) {r.has_ab=1;r.a=ab[0];r.b=ab[1];r.pend=ab[2];}
    unsigned char *p=object;
    if(p && kind==RC_OBJ_R12_TRAFFIC) {unsigned char *zone=*(unsigned char *volatile *)(p+0x108);p=zone?zone:*(unsigned char *volatile *)(p+0x100);}
    if(p) {unsigned klass;r.runtime=*(volatile uint64_t *)(p+8);r.key=r.runtime?world_identity_key(r.runtime,&klass):0;}
    void **tls=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    r.mover=tls && tls[0] && *(volatile uint32_t *)((unsigned char*)tls[0]+0x314)!=0?1:GetCurrentThreadId()==ui_thread?2:3;
    LONG64 index=InterlockedIncrement64(&rc_pick_rows)-1;rc_pick_ring[(uint64_t)index%RC_PICK_ROWS]=r;
}
static void rc_pick_note_pos(uint32_t site,void *object,unsigned kind,int two,const float *pos) {rc_pick_note_full(site,object,kind,two,pos,NULL);}
static void rc_pick_note(uint32_t site,void *object,unsigned kind,int two) {rc_pick_note_full(site,object,kind,two,NULL,NULL);}
/* A row with two counters (activation: +0x1d0 before/after, +0x228; collection: the count). */
static void rc_pick_note_ab(uint32_t site,void *object,unsigned kind,int two,uint32_t a,uint32_t b,uint32_t pend) {
    const uint32_t ab[3]={a,b,pend};rc_pick_note_full(site,object,kind,two,NULL,ab);
}
/* The calling thread's game time (TLS+0x300; the sync mass traffic pass's own). */
static double rc_thread_time(void) {
    void **tls=*(void***)((unsigned char*)NtCurrentTeb()+0x58);double now=0;
    if(tls && tls[0]) memcpy(&now,(unsigned char*)tls[0]+0x300,8);
    return now;
}
typedef void (*rc_gtr_fn)(void *,float *,double,void *,unsigned char);
static rc_gtr_fn rc_gtr_native; /* tests only: replaces U::Component::GetTransformRelativeTo 0x3db8a0 */
/* GetTransformRelativeTo composes each object's local transform (slot 0x1440) into the matrix it is
 * given, up the +0x70 chain to the ancestor (self == ancestor: unchanged), so the matrix starts as the
 * identity PosRot its callers set (translation 0 then the rows of 0x22c01d0..0x22c01f0). cam-C1g2's
 * pos=3e10 came from an uninitialised stack matrix. */
static const float rc_identity[16]={0,0,0,0, 1,0,0,0, 0,1,0,0, 0,0,1,0};
static void rc_gtr_x4(void *self,float out[16],double time,void *ancestor) {
    memcpy(out,rc_identity,sizeof(rc_identity));
    (rc_gtr_native?rc_gtr_native:(rc_gtr_fn)(void *)(X4P(0x3db8a0u)))(self,out,time,ancestor,0);
}
/* The view points' poses for the pass threads (lockstep_mass_traffic.h mt_pose_release: why and when). The MoveWorker
 * copies, for each latched view point, its transform in each object of its +0x70 chain (in itself: the identity) at its
 * game time. rc_gtr on a thread other than the MoveWorker and the UI thread, when the asked object or the frame it is
 * asked in has a view point on its chain below their common ancestor, answers from the copy: the view point's part from
 * the copy, only the parts without a view point (an object below one, the spaces above it) from X4, composed as
 * lockstep_path_transforms.h composes (rows: an object's axes in its parent; position in the parent). A view point asked
 * in a frame of its own chain gets the copied matrix itself, what X4 answered the pass before, at the MoveWorker's
 * clock. Two copies: the latch writes the one not published (no pass runs then; a job of the next frame may read). */
#define RC_POSE_DEPTH 17u
typedef struct {unsigned char *object;uint64_t id;unsigned n;unsigned char *chain[RC_POSE_DEPTH];float m[RC_POSE_DEPTH][16];} rc_pose_entry;
typedef struct {double time;uint64_t tick;unsigned count;rc_pose_entry e[VIEW_MAX];} rc_pose_copy;
static rc_pose_copy rc_poses[2];
static volatile LONG rc_pose_side=-1; /* the published copy; -1 none: every ask goes to X4 */
static volatile DWORD rc_pose_thread; /* the MoveWorker (the latch's thread) */
/* worker 1: the MoveWorker at its frame's end; 0: another thread with the MoveWorker parked and no pass running
 * (lockstep_join_passes.h before its kicks). running: a pass runs (no copy, the one published stays). */
static int rc_pose_latch(int worker,int running) {
    if(!rc_installed || rc_world_gone()) return 0;   /* the world went: its view points too (5 Dec: read after the teardown) */
    if(running) {InterlockedIncrement64(&mt_pose_skips);return 0;}
    if(worker) rc_pose_thread=GetCurrentThreadId();
    const LONG published=rc_pose_side,side=published<0?0:published^1;
    rc_pose_copy *c=&rc_poses[side];c->time=rc_thread_time();c->tick=stats.issued;c->count=0;
    for(unsigned i=0;view_latched && i<view_count && i<VIEW_MAX;i++) {
        unsigned char *p=view_points[i];uint64_t id=0;int seen=0;
        if(!p || !read_local(p+8,&id,8) || id!=view_ids[i]) continue;
        for(unsigned j=0;j<c->count && !seen;j++) seen=c->e[j].object==p;
        if(seen) continue;
        rc_pose_entry *e=&c->e[c->count++];e->object=p;e->id=id;e->n=0;
        for(unsigned char *link=p;link && e->n<RC_POSE_DEPTH;) {
            __declspec(align(16)) float m[16];
            if(link==p) memcpy(m,rc_identity,sizeof(m));else rc_gtr_x4(p,m,c->time,link);
            e->chain[e->n]=link;memcpy(e->m[e->n],m,sizeof(m));++e->n;
            unsigned char *parent=NULL;if(!read_local(link+0x70,&parent,8)) break;
            link=parent;
        }
    }
    MemoryBarrier();InterlockedExchange(&rc_pose_side,side);InterlockedIncrement64(&mt_pose_latches);
    return 1;
}
static void rc_pose_reset(void) {InterlockedExchange(&rc_pose_side,-1);rc_pose_thread=0;memset(rc_poses,0,sizeof(rc_poses));}
static const rc_pose_entry *rc_pose_of(const rc_pose_copy *c,const unsigned char *object) {
    for(unsigned i=0;i<c->count;i++) if(c->e[i].object==object) {
        uint64_t id=0;return read_local(object+8,&id,8) && id==c->e[i].id?&c->e[i]:NULL;
    }
    return NULL;
}
/* lower: an object in V; upper: V in a frame: the object in that frame. */
static void rc_pose_forward(float out[16],const float lower[16],const float upper[16]) {
    float r[16];
    for(unsigned j=0;j<3;j++) r[j]=upper[j]+lower[0]*upper[4+j]+lower[1]*upper[8+j]+lower[2]*upper[12+j];
    r[3]=lower[3];
    for(unsigned i=0;i<3;i++) {
        for(unsigned j=0;j<3;j++) r[4+4*i+j]=lower[4+4*i]*upper[4+j]+lower[5+4*i]*upper[8+j]+lower[6+4*i]*upper[12+j];
        r[7+4*i]=lower[7+4*i];
    }
    memcpy(out,r,sizeof(r));
}
/* ta: a in c; tb: b in c: a in b (lockstep_path_transforms.h: the difference turned by b's rows, a's rows times b's transposed). */
static void rc_pose_relative(float out[16],const float ta[16],const float tb[16]) {
    float r[16];const float d[3]={ta[0]-tb[0],ta[1]-tb[1],ta[2]-tb[2]};
    for(unsigned j=0;j<3;j++) r[j]=d[0]*tb[4+4*j]+d[1]*tb[5+4*j]+d[2]*tb[6+4*j];
    r[3]=ta[3];
    for(unsigned i=0;i<3;i++) {
        for(unsigned j=0;j<3;j++) r[4+4*i+j]=ta[4+4*i]*tb[4+4*j]+ta[5+4*i]*tb[5+4*j]+ta[6+4*i]*tb[6+4*j];
        r[7+4*i]=ta[7+4*i];
    }
    memcpy(out,r,sizeof(r));
}
/* object in top (top on its chain): through the first view point above object, if one is below top. 0: the copy does
 * not hold top on that view point's chain (it changed parents since the latch). */
static int rc_pose_up(const rc_pose_copy *c,unsigned char *object,float out[16],double time,unsigned char *top) {
    if(object==top) {memcpy(out,rc_identity,sizeof(rc_identity));return 1;}
    const rc_pose_entry *e=NULL;unsigned char *v=object;
    for(unsigned depth=0;v && v!=top && depth<RC_POSE_DEPTH && !(e=rc_pose_of(c,v));depth++) {
        unsigned char *parent=NULL;if(!read_local(v+0x70,&parent,8)) return 0;
        v=parent;
    }
    if(!e) {
        if(v!=top) return 0;
        rc_gtr_x4(object,out,time,top);return 1;
    }
    unsigned j=0;while(j<e->n && e->chain[j]!=top) ++j;
    if(j==e->n) return 0;
    if(v==object) {memcpy(out,e->m[j],sizeof(e->m[j]));return 1;}
    __declspec(align(16)) float lower[16];rc_gtr_x4(object,lower,time,v);
    rc_pose_forward(out,lower,e->m[j]);return 1;
}
/* 1: answered from the copy (see above); 0: ask X4. */
static int rc_pose_answer(void *self,float out[16],double time,void *ancestor) {
    const LONG side=rc_pose_side;
    if(side<0 || !self || !ancestor || self==ancestor) return 0;
    const DWORD thread=GetCurrentThreadId();
    if(thread==rc_pose_thread || thread==ui_thread) return 0;
    const rc_pose_copy *c=&rc_poses[side];
    if(!c->count) return 0;
    unsigned char *mine[RC_POSE_DEPTH],*common=NULL;unsigned n=0,below=0;int view=0;
    for(unsigned char *link=self;link && n<RC_POSE_DEPTH;) {mine[n++]=link;unsigned char *parent=NULL;if(!read_local(link+0x70,&parent,8)) break;link=parent;}
    unsigned char *link=ancestor;
    for(unsigned depth=0;link && depth<RC_POSE_DEPTH && !common;depth++) {
        for(unsigned i=0;i<n;i++) if(mine[i]==link) {common=link;below=i;break;}
        if(common) break;
        view|=rc_pose_of(c,link)!=NULL;
        unsigned char *parent=NULL;if(!read_local(link+0x70,&parent,8)) break;
        link=parent;
    }
    if(!common) {
        for(unsigned i=0;i<n && !view;i++) view=rc_pose_of(c,mine[i])!=NULL;
        if(view) InterlockedIncrement64(&mt_pose_native);   /* no common frame on the chains read: X4's answer */
        return 0;
    }
    for(unsigned i=0;i<below && !view;i++) view=rc_pose_of(c,mine[i])!=NULL;
    if(!view) return 0;
    __declspec(align(16)) float ta[16],tb[16];
    if(!rc_pose_up(c,self,ta,time,common) || (common!=ancestor && !rc_pose_up(c,ancestor,tb,time,common))) {
        InterlockedIncrement64(&mt_pose_stale);return 0;
    }
    if(time!=c->time) InterlockedIncrement64(&mt_pose_other_time);
    if(common==ancestor) {memcpy(out,ta,sizeof(ta));InterlockedIncrement64(&mt_pose_hits);return 1;}
    rc_pose_relative(out,ta,tb);InterlockedIncrement64(&mt_pose_composed);return 1;
}
/* GetTransformRelativeTo for the hooks below; a view point's from the MoveWorker's copy off its threads (above). */
static void rc_gtr(void *self,float out[16],double time,void *ancestor) {
    if(!rc_pose_answer(self,out,time,ancestor)) rc_gtr_x4(self,out,time,ancestor);
}
/* region 'sim' (native_gate_region_camera = 'sim', 2 Dec): the region pass's view point, its sector, its cluster (the
 * region holder) and its position in that cluster from the simulation, not from the published component view caches.
 * 0xeea8a0 asks for them with three calls: 0xeea9c2 0xcd350(the stand-in camera's bank parent, &sector, 1), 0xeeaa15
 * 0x490040(sector, &cluster, 0) (both walk the CACHED parents, object+0xe0+bank*0x80, from 0x3d91e0) and 0xeeaa3d
 * 0x9fcc10(-, &position, cluster) (the stand-in camera's bank entry, then 0x3dde10's composition from the cached poses).
 * A component's cache is published when a cache specification of it is due, and what a client draws adds its own: the
 * render-parity runs A and R (1 Dec, player 1 put into Sol's asteroid belt at tick 1040 while client 2's camera was still
 * at Mars) parted for good: client 2's region thread asked again 127 times for cell zones its pass had made and not yet
 * seen active (TEMPZONE_ORDER other_same 133 against 6), its fill walked other cells and nodes (cells 26531 against 26487)
 * and made an asteroid at tick 1051 that client 1 made at 1052 (census at 3600: one pooled U::Asteroid keyed by its
 * creation tick, 0x41b against 0x41c); runs B and C (the clients' own cameras where view point 1 went) stayed equal.
 * Live 2 Dec with 'sim' the pass's answers agreed with the caches (moved 0, parents 0) and other_same was 6 on both,
 * yet A and R parted at 1052 with the same two asteroids: those inputs were not the cause (region_sim below is the
 * next one: a cached read in every entry's generation). With 'sim' the three calls go through stubs: the sector and the cluster by the +0x70 parents (the same class test and
 * reference as 0x3d91e0), the position by U::Component::GetTransformRelativeTo at the pass's game time (TLS+0x300, set by
 * RegionManager::Run from TimerBase at its wake; the synced pass runs while the MoveWorker is parked). Each pass also
 * reads the cached answers (read only) and counts where they differ: status region_sim=calls,parents:N,moved:N,max:M
 * (metres between the cached and the simulation's position). Without a stand-in (no view point) the calls are X4's.
 * Not covered: the pass's other branch (a camera with no class-0x58 ancestor: X4's cached walk for a highway, inline). */
#define RC_RSIM_SECTOR_CALL 57u    /* 0xeea9c2 in 0xeea8a0: 0xcd350(viewpoint, &sector, 1) */
#define RC_RSIM_CLUSTER_CALL 58u   /* 0xeeaa15: 0x490040(sector, &cluster, 0) */
#define RC_RSIM_POSITION_CALL 59u  /* 0xeeaa3d: 0x9fcc10(-, &position, cluster) */
#define RC_VIEW_INDEX RCF_VIEW_INDEX       /* g_ComponentViewCacheIndex (the published bank) */
#define RC_VIEW_INDEX_ALT RCF_VIEW_INDEX_ALT /* the bank of a thread with a view (TLS+0x314) */
static int rc_rsim;                 /* 'sim' */
static void *volatile rc_rsim_view; /* field stores: the view point of an extra store's pass (region thread), else NULL */
static uint64_t rc_fs_cluster_id;    /* field stores: the holder cluster's ID the pass in progress asked for */
static void *rc_rsim_object;        /* the view point of the pass in progress (region thread) */
static volatile LONG64 rc_rsim_parents,rc_rsim_moved;
static float rc_rsim_max;
typedef void **(*rc_rsim_ancestor_fn)(void *,void **,unsigned char);
typedef float *(*rc_rsim_position_fn)(void *,float *,void *);
static rc_rsim_ancestor_fn rc_rsim_ancestor_native[2]; /* tests only: 0xcd350, 0x490040 */
static rc_rsim_position_fn rc_rsim_position_native;     /* tests only: 0x9fcc10 */
/* X4's reference on a component it hands out: state +0x44 1 -> 2, count +0x40 up (0x3d91e0, 0xcd350). */
static void rc_addref(unsigned char *p) {
    InterlockedCompareExchange((volatile LONG *)(p+0x44),2,1);InterlockedIncrement((volatile LONG *)(p+0x40));
}
/* The bank of the calling thread's view cache reads (0x3d91e0's choice). */
static unsigned rc_view_bank(void) {
    void **tls=*(void***)((unsigned char*)NtCurrentTeb()+0x58);int32_t view=0;uint32_t index=0;
    if(tls && tls[0]) memcpy(&view,(unsigned char*)tls[0]+0x314,4);
    read_local(X4P((view?RC_VIEW_INDEX_ALT:RC_VIEW_INDEX)),&index,4);
    return index&1u;
}
/* 0x3d91e0 without the reference: the first cached ancestor of the class (the object itself first when self). */
static void *rc_cached_ancestor(void *object,int klass,int self) {
    const unsigned bank=rc_view_bank();unsigned char *p=object;
    if(!self && p && !read_local(p+0xe0+bank*0x80u,&p,8)) return NULL;
    for(unsigned depth=0;p && depth<32;depth++) {
        if(rc_is_class(p,klass)) return p;
        if(!read_local(p+0xe0+bank*0x80u,&p,8)) return NULL;
    }
    return NULL;
}
static void **rc_rsim_ancestor(unsigned which,void *object,void **out,unsigned char self) {
    const unsigned call=which?RC_RSIM_CLUSTER_CALL:RC_RSIM_SECTOR_CALL;const int klass=which?0xf:0x58;
    InterlockedIncrement64(&rc_stub_calls[call]);
    void *const extra=which?NULL:rc_rsim_view;
    if(!rc_rsim || !object || !rc_standin(rc_manager_camera())) {
        if(!which) rc_rsim_object=object;
        rc_rsim_ancestor_fn native=rc_rsim_ancestor_native[which]?rc_rsim_ancestor_native[which]:(rc_rsim_ancestor_fn)(void *)(X4P(rc_calls[call].target));
        return native(object,out,self);
    }
    void *const from=extra?extra:object;
    void *start=from;if(!self && start && !read_local((unsigned char*)start+0x70,&start,8)) start=NULL;
    unsigned char *const found=start?rc_ancestor(start,klass):NULL;
    if(!extra && rc_cached_ancestor(object,klass,self)!=found) InterlockedIncrement64(&rc_rsim_parents);
    if(found) rc_addref(found);
    if(!which) rc_rsim_object=from;
    else {uint64_t id=0;if(found) read_local(found+8,&id,8);rc_fs_cluster_id=id;}
    *out=found;return out;
}
static void **rc_rsim_sector(void *object,void **out,unsigned char self) {return rc_rsim_ancestor(0,object,out,self);}
/* EffectField::vfunc10 0xee07c0 (Region::Move): an effect field draws a random point of its region and spawns its effect
 * (and the temporary zone it needs, Sector::CreateTempZone) when the player object (with the fields group view point 1)
 * is within the field's distance of it: 0x3e0e70 at 0xee096d, GetCachedDistanceSqTo, the player's CACHED pose. With 'sim'
 * the squared distance of the player object's simulation transform (GetTransformRelativeTo into the point's space at the
 * thread's game time) to the point; counted where the cached answer differed by more than 1 m (effects=). */
#define RC_RSIM_EFFECT_CALL 67u    /* 0xee096d in EffectField::vfunc10: 0x3e0e70(player, &point, region, 1, -, 0.0) */
typedef float (*rc_rsim_distance_fn)(void *,float *,void *,uint32_t,uint64_t,float);
static rc_rsim_distance_fn rc_rsim_distance_native; /* tests only: 0x3e0e70 */
static volatile LONG64 rc_rsim_effects;
static float rc_rsim_distance(void *object,float *point,void *space,uint32_t flag,uint64_t e,float f) {
    InterlockedIncrement64(&rc_stub_calls[RC_RSIM_EFFECT_CALL]);
    rc_rsim_distance_fn native=rc_rsim_distance_native?rc_rsim_distance_native:(rc_rsim_distance_fn)(void *)(X4P(rc_calls[RC_RSIM_EFFECT_CALL].target));
    if(!rc_rsim || !object || !point || !space || flag!=1u || f!=0.0f || !rc_standin(rc_manager_camera())) return native(object,point,space,flag,e,f);
    __declspec(align(16)) float m[16];rc_gtr(object,m,rc_thread_time(),space);
    const float dx=m[0]-point[0],dy=m[1]-point[1],dz=m[2]-point[2],d=dx*dx+dy*dy+dz*dz;
    const float cached=native(object,point,space,flag,e,f),gap=sqrtf(fabsf(d))-sqrtf(fabsf(cached));
    if(!(fabsf(gap)<=1.0f)) InterlockedIncrement64(&rc_rsim_effects);
    return d;
}
static void **rc_rsim_cluster(void *object,void **out,unsigned char self) {return rc_rsim_ancestor(1,object,out,self);}
/* region_sim (armed with region 'sim', 2 Dec): in 0xee7290, an entry's generation on the region thread, X4 first tests the
 * sector of the entry's cell zone (+0x8e0, not flagged 0x20000) through that ZONE's published view cache: when the
 * bank's +0x11c has flag 0x10000 it walks the cached parents (+0xe0 + bank * 0x80) to the class-0x58 ancestor and resets
 * the entry (0xee5eb0, its zone dropped, the cell generated again) when that is not the pass's sector (r14); without the
 * flag it keeps the entry untested; a tested zone whose cache has flag 0x40000 (0xee7df4) gets no generation (the
 * entry left at 0xee9f3b). The two flags are the zone's connection to its sector and its removal as the client's last
 * publish saw them (lockstep_tempzone_order.h tz_active_view), so they follow what a client draws. region_sim answers
 * both from the simulation, tz_live_sector (attached to its sector, not destroyed): the jump at 0xee799f asks
 * rc_rsim_zone_sector, attached rejoins X4 where its walk ends with that sector (0xee7a6f, rbx, r12b 1; X4 takes its
 * references there), not attached is X4's untested (0xee7aaf); the jump at 0xee7df4 asks rc_rsim_zone_kept: attached
 * goes on (0xee7e05), not attached is left (0xee9f3b). Every point rejoined follows a call or several paths, so only
 * the non-volatile registers carry over (r9 for the answer; rax rcx rdx r8 kept for X4's own tests). 'view' or no
 * stand-in: the thunks run X4's tests. Counted where X4's answer would have differed (status region_sim ...,zones:N/calls). */
static volatile LONG64 rc_rsim_zone_calls,rc_rsim_zones;
static uint32_t rc_rsim_zone_view(void *zone) {
    uint32_t flags=0;read_local((unsigned char *)zone+0x11cu+rc_view_bank()*0x80u,&flags,4);return flags;
}
/* 0: X4's test; 1: untested (not attached); else the zone's live sector. */
static uintptr_t rc_rsim_zone_sector(void *zone) {
    InterlockedIncrement64(&rc_rsim_zone_calls);
    if(!rc_rsim || !zone || !rc_standin(rc_manager_camera())) return 0;
    unsigned char *const live=tz_live_sector((const unsigned char *)zone);
    const int tested=(rc_rsim_zone_view(zone)&0x10000u)!=0;
    if(tested!=(live!=NULL) || (tested && rc_cached_ancestor(zone,0x58,0)!=(void *)live)) InterlockedIncrement64(&rc_rsim_zones);
    return live?(uintptr_t)live:1u;
}
/* 0: X4's test; 1: the generation goes on (attached); 2: left (not attached). */
static unsigned rc_rsim_zone_kept(void *zone) {
    InterlockedIncrement64(&rc_rsim_zone_calls);
    if(!rc_rsim || !zone || !rc_standin(rc_manager_camera())) return 0;
    const int live=tz_live_sector((const unsigned char *)zone)!=NULL;
    if(((rc_rsim_zone_view(zone)&0x40000u)!=0)==live) InterlockedIncrement64(&rc_rsim_zones);
    return live?1u:2u;
}
/* The 0xee799f thunk (0x70 bytes, rel32 jumps back from where it lies): sub rsp,0x40 (16-aligned as the body is), rax rcx
 * rdx r8 kept (set after the call at 0xee78c9, read at 0xee799f..0xee79b9), rc_rsim_zone_sector(rsi) into r9; 0: X4's test,
 * 1: untested, else found. */
static unsigned rc_rsim_zone_stub_bytes(unsigned char *p,const unsigned char *at) {
    static const unsigned char head[]={0x48,0x83,0xec,0x40, 0x48,0x89,0x44,0x24,0x20, 0x48,0x89,0x4c,0x24,0x28, 0x48,0x89,0x54,0x24,0x30,
        0x4c,0x89,0x44,0x24,0x38, 0x48,0x89,0xf1, 0x48,0xb8};
    static const unsigned char after[]={0xff,0xd0, 0x49,0x89,0xc1,
        0x48,0x8b,0x44,0x24,0x20, 0x48,0x8b,0x4c,0x24,0x28, 0x48,0x8b,0x54,0x24,0x30, 0x4c,0x8b,0x44,0x24,0x38, 0x48,0x83,0xc4,0x40,
        0x49,0x83,0xf9,0x01, 0x72,0x12, 0x74,0x0b,
        0x4c,0x89,0xcb, 0x41,0xb4,0x01, 0xe9,0,0,0,0,                                   /* found: rbx, on at 0xee7a6f */
        0xe9,0,0,0,0,                                                                    /* untested: 0xee7aaf */
        0xf7,0x84,0x30,0x1c,0x01,0x00,0x00,0x00,0x00,0x01,0x00, 0x0f,0x84,0,0,0,0, 0xe9,0,0,0,0}; /* X4's test */
    unsigned n=0;void *fn=(void *)rc_rsim_zone_sector;
    memcpy(p+n,head,sizeof(head));n+=sizeof(head);memcpy(p+n,&fn,8);n+=8;const unsigned base=n;
    memcpy(p+n,after,sizeof(after));n+=sizeof(after);
    const unsigned rel[4]={base+44,base+49,base+66,base+71},to[4]={RCF_ZONE_SECTOR_FOUND,RCF_ZONE_SECTOR_UNTESTED,RCF_ZONE_SECTOR_UNTESTED,RCF_ZONE_SECTOR_WALK};
    for(unsigned i=0;i<4;i++) {int32_t d=(int32_t)((intptr_t)(X4P(to[i]))-(intptr_t)(at+rel[i]+4));memcpy(p+rel[i],&d,4);}
    return n;
}
/* The 0xee7df4 thunk (0x3a bytes): reached after the call at 0xee7b51 (0x490040), rax the zone and rcx the bank's offset
 * kept for X4's test; rc_rsim_zone_kept(rax) in rdx: 0 X4's test, 1 on at 0xee7e05, 2 left at 0xee9f3b. */
static unsigned rc_rsim_kept_stub_bytes(unsigned char *p,const unsigned char *at) {
    static const unsigned char head[]={0x48,0x83,0xec,0x30, 0x48,0x89,0x44,0x24,0x20, 0x48,0x89,0x4c,0x24,0x28, 0x48,0x89,0xc1, 0x48,0xb8};
    static const unsigned char after[]={0xff,0xd0, 0x48,0x89,0xc2, 0x48,0x8b,0x44,0x24,0x20, 0x48,0x8b,0x4c,0x24,0x28, 0x48,0x83,0xc4,0x30,
        0x48,0x83,0xfa,0x01, 0x72,0x0b, 0x0f,0x87,0,0,0,0, 0xe9,0,0,0,0,
        0xf7,0x84,0x01,0x1c,0x01,0x00,0x00,0x00,0x00,0x04,0x00, 0x0f,0x85,0,0,0,0, 0xe9,0,0,0,0};
    unsigned n=0;void *fn=(void *)rc_rsim_zone_kept;
    memcpy(p+n,head,sizeof(head));n+=sizeof(head);memcpy(p+n,&fn,8);n+=8;const unsigned base=n;
    memcpy(p+n,after,sizeof(after));n+=sizeof(after);
    const unsigned rel[4]={base+27,base+32,base+49,base+54},to[4]={RCF_ZONE_REMOVED_SKIP,RCF_ZONE_REMOVED_KEEP,RCF_ZONE_REMOVED_SKIP,RCF_ZONE_REMOVED_KEEP};
    for(unsigned i=0;i<4;i++) {int32_t d=(int32_t)((intptr_t)(X4P(to[i]))-(intptr_t)(at+rel[i]+4));memcpy(p+rel[i],&d,4);}
    return n;
}
static float *rc_rsim_position(void *unused,float *out,void *cluster) {
    InterlockedIncrement64(&rc_stub_calls[RC_RSIM_POSITION_CALL]);
    rc_rsim_position_fn native=rc_rsim_position_native?rc_rsim_position_native:(rc_rsim_position_fn)(void *)(X4P(rc_calls[RC_RSIM_POSITION_CALL].target));
    void *const view=rc_rsim_object;
    if(!rc_rsim || !cluster || !view || !rc_standin(rc_manager_camera())) return native(unused,out,cluster);
    __declspec(align(16)) float m[16];rc_gtr(view,m,rc_thread_time(),cluster);
    if(!rc_rsim_view) {
        __declspec(align(16)) float cached[4]={0,0,0,0};native(unused,cached,cluster);
        const float dx=cached[0]-m[0],dy=cached[1]-m[1],dz=cached[2]-m[2],d=sqrtf(dx*dx+dy*dy+dz*dz);
        if(!(d<=0.5f)) InterlockedIncrement64(&rc_rsim_moved);
        if(d>rc_rsim_max || d!=d) rc_rsim_max=d==d?d:3.0e38f;
    }
    out[0]=m[0];out[1]=m[1];out[2]=m[2];out[3]=0;return out;
}
/* The stand-in a camera belongs to (either buffer): 1..7, 0 for view point 1's or another. */
static int rc_camera_k(const void *camera) {
    if(!rc_page || !camera) return 0;
    for(unsigned k=1;k<VIEW_MAX;k++)
        if(camera==rc_page+rc_k_cameras[k] || camera==rc_page+rc_k_cameras[k]+RC_CAMERA_SIZE) return k==1 || (LONG)k<2+rc_more?(int)k:0;
    return 0;
}
/* A stand-in camera other than view point 1's. */
static int rc_is_camera2(const void *camera) {return rc_camera_k(camera)!=0;}
typedef void (*rc_zone_test_fn)(void *,float *,void *);
static rc_zone_test_fn rc_zone_test_native; /* tests only: replaces 0x3e35d0 */
/* 0x83ef20's zone test (0x83f26f): view point 2 from the simulation's transforms. */
static void rc_zone_test(void *component,float *out,void *camera) {
    InterlockedIncrement64(&rc_stub_calls[RC_ZONE_TEST_CALL]);
    const int k=rc_policy?rc_camera_k(camera):0,two=k!=0;void *vp2=NULL,*cluster=k?rc_k_cluster_of((unsigned)k):NULL;
    if(two) memcpy(&vp2,(unsigned char*)camera+0x770,8);
    if(two && vp2 && cluster && component) {
        __declspec(align(16)) float a[16],b[16];double now=rc_thread_time();
        rc_gtr(component,a,now,cluster);rc_gtr(vp2,b,now,cluster);
        memcpy(out,a,64);out[0]=a[0]-b[0];out[1]=a[1]-b[1];out[2]=a[2]-b[2];out[3]=0;
    } else (rc_zone_test_native?rc_zone_test_native:(rc_zone_test_fn)(void *)(X4P(rc_calls[RC_ZONE_TEST_CALL].target)))(component,out,camera);
    if(rc_pick_rows_ticks && camera) rc_pick_note_pos(0x103u,component,RC_OBJ_R12,two,out);
}
typedef void (*rc_activate_fn)(void *);
static uint64_t tp_thread_word(void);static void tp_build_dump(unsigned char *traffic); /* lockstep_traffic_rows.h */
static rc_activate_fn rc_activate_native; /* tests only: replaces 0x8aacb0 */
/* A traffic object switched on (diagnostic): +0x1d0 before and after, +0x228. */
static void rc_activate(unsigned call,uint32_t site,unsigned char *traffic) {
    InterlockedIncrement64(&rc_stub_calls[call]);
    unsigned before=traffic?*(volatile unsigned char *)(traffic+0x1d0):0;
    (rc_activate_native?rc_activate_native:(rc_activate_fn)(void *)(X4P(rc_calls[call].target)))(traffic);
    if(rc_pick_rows_ticks && traffic) {
        rc_pick_note_ab(site,traffic,RC_OBJ_R12_TRAFFIC,rc_object_two(traffic,RC_OBJ_R12_TRAFFIC),before,
                        *(volatile unsigned char *)(traffic+0x1d0),*(volatile unsigned char *)(traffic+0x228));
        if(!before && *(volatile unsigned char *)(traffic+0x1d0)) tp_build_dump(traffic);   /* switched on just now ('view' only) */
    }
}
static void rc_activate_pass(void *traffic) {rc_activate(RC_ACTIVATE_CALL,0x105u,traffic);}
static void rc_activate_update_a(void *traffic) {rc_activate(RC_ACTIVATE_CALL+1,0x106u,traffic);}
static void rc_activate_update_b(void *traffic) {rc_activate(RC_ACTIVATE_CALL+2,0x107u,traffic);}
typedef void *(*rc_collect_fn)(void *,void **);
static rc_collect_fn rc_collect_native; /* tests only: replaces 0x8afaf0 */
/* The build's objects with cached waypoints (diagnostic): how many it found. */
static void *rc_collect(void *traffic,void **vector) {
    InterlockedIncrement64(&rc_stub_calls[RC_COLLECT_CALL]);
    void *result=(rc_collect_native?rc_collect_native:(rc_collect_fn)(void *)(X4P(rc_calls[RC_COLLECT_CALL].target)))(traffic,vector);
    if(rc_pick_rows_ticks && traffic && vector) {
        uint64_t count=vector[1]>=vector[0]?((uintptr_t)vector[1]-(uintptr_t)vector[0])/8:0;
        const uint64_t word=tp_thread_word();   /* b= pend= the thread's RNG word before this build */
        rc_pick_note_ab(0x108u,traffic,RC_OBJ_R12_TRAFFIC,rc_object_two(traffic,RC_OBJ_R12_TRAFFIC),(uint32_t)count,(uint32_t)word,(uint32_t)(word>>32));
    }
    return result;
}
typedef void *(*rc_lane_camera_fn)(void *,float *,void *);
static rc_lane_camera_fn rc_lane_camera_native; /* tests only: replaces 0x979ef0 */
/* 0x8ab1e0's camera in the frame zone (0x8ab419): view point 2's own transform there. */
static void *rc_lane_camera(void *camera,float *out,void *frame_zone) {
    InterlockedIncrement64(&rc_stub_calls[RC_LANE_CAMERA_CALL]);
    void *vp2=NULL,*result=out;const int two=rc_policy && rc_is_camera2(camera);
    if(two) memcpy(&vp2,(unsigned char*)camera+0x770,8);
    if(two && vp2 && frame_zone) {__declspec(align(16)) float m[16];rc_gtr(vp2,m,rc_thread_time(),frame_zone);memcpy(out,m,64);}
    else result=(rc_lane_camera_native?rc_lane_camera_native:(rc_lane_camera_fn)(void *)(X4P(rc_calls[RC_LANE_CAMERA_CALL].target)))(camera,out,frame_zone);
    if(rc_pick_rows_ticks && camera) rc_pick_note_pos(0x104u,frame_zone,RC_OBJ_R12,two,out);
    return result;
}
/* Shape refresh: the view points rc_frame latched for the next frame's physics steps (-1: none yet). */
static void *volatile rc_shape_points[VIEW_MAX],*volatile rc_shape_sectors[VIEW_MAX],*volatile rc_shape_clusters[VIEW_MAX];
/* Hybrid sectors (lockstep_hybrid.h): the index of this client's owned view point among the latched points (-1 none).
 * The sector-filtered consumers below only ever match it inside its own sector; the cluster-filtered one (mining)
 * skips it outside that sector, so the rest of the cluster sees the shared points only. */
static volatile LONG rc_shape_own=-1;
static volatile LONG rc_shape_count=-1;
#define RC_SHAPE_KEYS 262144u
static volatile LONG64 rc_shape_keys[RC_SHAPE_KEYS]; /* object keys whose due time was aligned (insert-only) */
static volatile LONG64 rc_shape_aligned,rc_shape_unmapped,rc_shape_near,rc_shape_far,rc_shape_native,rc_shape_unkeyed;
#define RC_SHAPE_RNG_DOMAIN 0x5348415045445545ULL /* "SHAPEDUE" */
typedef char (*rc_shape_update_fn)(void *,void *,unsigned char);
typedef float (*rc_shape_interval_fn)(void *,void *);
typedef unsigned char *(*rc_shape_macro_fn)(void *);
typedef float (*rc_shape_rand_fn)(void *,float);
typedef float *(*rc_shape_bounds_fn)(void *,float *);
static rc_shape_update_fn rc_shape_update_native;     /* tests only: replaces 0xc2c00 */
static rc_shape_interval_fn rc_shape_interval_native; /* tests only: replaces 0xc2810 */
static rc_shape_macro_fn rc_shape_macro_native;       /* tests only: replaces 0x7ad890 */
static rc_shape_rand_fn rc_shape_rand_native;         /* tests only: replaces Random::FloatState 0x14ddc90 */
/* A body record pointer of an object's +0x260/+0x268 pair: aligned and in the user address range. Not every owner
 * Body_UpdateShape passes has the pair there (for one in the cadet start the read through +0x268 faulted at
 * 0xff0100001f on one client, 0x1ff8900001f on the other: no pointer), and reading through such a word took a first-chance exception in read_local's guard
 * at ticks 300/301 and 330/332 of every session (CRASH_FIRST_CHANCE_GATE). A word that cannot be read never matched a
 * holder, so the key is the same as before. */
static int rc_shape_record_ok(const unsigned char *record) {
    const uintptr_t p=(uintptr_t)record;
    return p>=0x10000u && p<(uintptr_t)0x7fffffff0000ULL && !(p&7u);
}
/* The table key of one body record of an object: the object key and the record (0: the holder of the object's
 * +0x260 record, 1: of +0x268, 2: another), mixed; never 0 (an empty slot). */
static uint64_t rc_shape_record_key(uint64_t key,const unsigned char *owner,const void *holder) {
    unsigned which=2;unsigned char *records[2]={NULL,NULL};
    if(owner && read_local(owner+0x260,records,16))
        for(unsigned i=0;i<2 && which==2;i++) {
            void *h=NULL;
            if(rc_shape_record_ok(records[i]) && read_local(records[i]+0x20,&h,8) && h==holder) which=i;
        }
    const uint64_t k=lockstep_mix(key*4u+which);
    return k?k:1;
}
/* 1 when the key is new (now recorded), 0 when seen, -1 when the table is full. */
static int rc_shape_key_first(uint64_t key) {
    unsigned h=(unsigned)(lockstep_mix(key)&(RC_SHAPE_KEYS-1));
    for(unsigned n=0;n<RC_SHAPE_KEYS/2;n++,h=(h+1)&(RC_SHAPE_KEYS-1)) {
        LONG64 seen=InterlockedCompareExchange64(&rc_shape_keys[h],(LONG64)key,0);
        if(!seen) return 1;
        if((uint64_t)seen==key) return 0;
    }
    return -1;
}
/* The first class-0x58 (Sector) object from p up the +0x70 parents; p is live in the native caller (hot path:
 * direct reads, as rc_object_two). */
static void *rc_shape_sector(unsigned char *p) {
    for(unsigned depth=0;p && depth<17;depth++) {
        void **vtable=*(void **volatile *)p;rc_is_class_fn is_class=vtable?(rc_is_class_fn)vtable[0x11e8/8]:NULL;
        if(!is_class) return NULL;
        if(is_class(p,0x58)) return p;
        p=*(unsigned char *volatile *)(p+0x70);
    }
    return NULL;
}
/* Body_UpdateShape's refresh call (0xbffb7): the first call per body record of an object key after the install
 * refreshes at once (the due time set to the thread's game time); then the native call. */
static char rc_shape_update(void *holder,void *owner,unsigned char force) {
    InterlockedIncrement64(&rc_stub_calls[RC_SHAPE_UPDATE_CALL]);
    if(holder && owner && InterlockedCompareExchange(&rc_shape_count,0,0)>=0) {
        const uint64_t runtime=*(volatile uint64_t *)((unsigned char*)owner+8);unsigned klass;
        const uint64_t key=runtime?world_identity_key(runtime,&klass):0;
        if(!key) InterlockedIncrement64(&rc_shape_unmapped);
        else {
            const int first=rc_shape_key_first(rc_shape_record_key(key,(const unsigned char*)owner,holder));
            if(first<0) rc_fail("shape_keys");
            else if(first) {const double now=rc_thread_time();memcpy((unsigned char*)holder+0x28,&now,8);InterlockedIncrement64(&rc_shape_aligned);}
        }
    }
    return (rc_shape_update_native?rc_shape_update_native:(rc_shape_update_fn)(void *)(X4P(rc_calls[RC_SHAPE_UPDATE_CALL].target)))(holder,owner,force);
}
/* The next refresh's interval (0xc2dac -> 0xc2810), from the simulation and the latched view points. */
static float rc_shape_interval(void *holder,void *owner) {
    InterlockedIncrement64(&rc_stub_calls[RC_SHAPE_INTERVAL_CALL]);
    const LONG count=InterlockedCompareExchange(&rc_shape_count,0,0);
    if(count<0) {
        InterlockedIncrement64(&rc_shape_native);
        return (rc_shape_interval_native?rc_shape_interval_native:(rc_shape_interval_fn)(void *)(X4P(rc_calls[RC_SHAPE_INTERVAL_CALL].target)))(holder,owner);
    }
    if(!owner || !holder) return 0.5f;
    unsigned char *o=owner;
    const unsigned char *macro=(rc_shape_macro_native?rc_shape_macro_native:(rc_shape_macro_fn)(void *)(X4P(0x7ad890u)))(*(void *volatile *)(o+0x60));
    if(macro && macro[0x278]) return 0.0f;
    void *sector=rc_shape_sector(*(unsigned char *volatile *)(o+0x70));
    const double now=rc_thread_time();float best=-1.0f;
    for(LONG i=0;sector && i<count && i<(LONG)VIEW_MAX;i++) {
        void *point=rc_shape_points[i];
        if(!point || rc_shape_sectors[i]!=sector) continue;
        __declspec(align(16)) float a[16],b[16];rc_gtr(point,a,now,sector);rc_gtr(owner,b,now,sector);
        const float dx=a[0]-b[0],dy=a[1]-b[1],dz=a[2]-b[2],d=sqrtf(dx*dx+dy*dy+dz*dz);
        if(best<0 || d<best) best=d;
    }
    if(best<0) {InterlockedIncrement64(&rc_shape_far);return 5.0f;}
    InterlockedIncrement64(&rc_shape_near);
    void *shape=*(void *volatile *)(*(unsigned char *volatile *)((unsigned char*)holder+0x10)+8);
    __declspec(align(16)) float box_buffer[16];
    const float *box=((rc_shape_bounds_fn)(*(void ***)shape)[0x18/8])(shape,box_buffer);
    const float ex=box[4]-box[0],ey=box[5]-box[1],ez=box[6]-box[2],size=sqrtf(ex*ex+ey*ey+ez*ez);
    if(!(size>=0.0001f)) return 0.5f;
    float v=(best-size)/size;
    if(v>5.0f) v=5.0f;
    if(!(v>0.5f)) v=0.5f; /* maxss: 0.5 also for NaN */
    /* Its own word: no frame-level draw, no due time depending on what drew before it. An object without a key: the tick's. */
    const uint64_t runtime=*(volatile uint64_t *)(o+8);unsigned klass;
    const uint64_t key=runtime?world_identity_key(runtime,&klass):0;
    if(!key) InterlockedIncrement64(&rc_shape_unkeyed);
    uint64_t word=lockstep_seed(RC_SHAPE_RNG_DOMAIN,stats.issued,key,0,0,0);
    return v-(rc_shape_rand_native?rc_shape_rand_native:(rc_shape_rand_fn)(void *)(X4P(0x14ddc90u)))(&word,0.1f);
}
/* sound_rng: both draws of a sound start on a word of their own. */
typedef uint64_t (*rc_sound_choice_fn)(void *,void *,void *,void *);
static rc_shape_rand_fn rc_sound_float_native;      /* tests only: replaces 0x14ddc90 */
static rc_sound_choice_fn rc_sound_choice_native;   /* tests only: replaces 0x14f2550 */
static volatile LONG64 rc_sound_seeds;
static uint64_t rc_sound_word(void) {return lockstep_mix(0x534f554e445f5247ULL^(uint64_t)InterlockedIncrement64(&rc_sound_seeds));}
static float rc_sound_float(void *state,float range) {
    (void)state;InterlockedIncrement64(&rc_stub_calls[RC_SOUND_CALL]);
    uint64_t word=rc_sound_word();
    return (rc_sound_float_native?rc_sound_float_native:(rc_shape_rand_fn)(void *)(X4P(0x14ddc90u)))(&word,range);
}
static uint64_t rc_sound_choice(void *a,void *b,void *c,void *d) {
    InterlockedIncrement64(&rc_stub_calls[RC_SOUND_CALL+1u]);
    const rc_sound_choice_fn native=rc_sound_choice_native?rc_sound_choice_native:(rc_sound_choice_fn)(void *)(X4P(0x14f2550u));
    void **tls=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    uint64_t *word=tls && tls[0]?(uint64_t*)((unsigned char*)tls[0]+0x318):NULL;
    if(!word) return native(a,b,c,d);
    const uint64_t saved=*word;uint64_t result=0;
    __try {*word=rc_sound_word();result=native(a,b,c,d);}
    __finally {*word=saved;}
    return result;
}
/* Slot 6 (rc_frame): the latched view points and their sectors for the next frame's intervals; without
 * view points the player object's class-0x49 ancestor (or the player object). */
static void rc_shape_latch(void) {
    InterlockedExchange(&rc_shape_count,0);LONG n=0,own=-1;
    for(unsigned i=0;view_latched && i<view_count && i<VIEW_MAX;i++) {
        void *p=view_points[i];uint64_t id=0;
        if(!p || !read_local((unsigned char*)p+8,&id,8) || id!=view_ids[i]) continue;
        if((int)i==hyb_view_index) own=n;
        rc_shape_points[n]=p;rc_shape_sectors[n]=rc_ancestor(p,0x58);rc_shape_clusters[n]=rc_ancestor(p,0xf);++n;
    }
    if(!n) {
        unsigned char *universe=*(unsigned char*volatile*)(X4P(RC_UNIVERSE));void *player=NULL,*parent=NULL;
        if(universe) read_local(universe+0x230,&player,8);
        if(player && read_local((unsigned char*)player+0x70,&parent,8)) {
            void *ship=parent?rc_ancestor(parent,0x49):NULL;if(!ship) ship=player;
            rc_shape_points[0]=ship;rc_shape_sectors[0]=rc_ancestor(ship,0x58);rc_shape_clusters[0]=rc_ancestor(ship,0xf);n=1;
        }
    }
    InterlockedExchange(&rc_shape_own,own);MemoryBarrier();InterlockedExchange(&rc_shape_count,n);
}
/* The thread class of a call: 0 MoveWorker (TLS+0x314 set), 1 the gate's thread, 2 any other. */
static unsigned rc_thread_class(void) {
    void **tls=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    return tls && tls[0] && *(volatile uint32_t *)((unsigned char*)tls[0]+0x314)!=0?0u:GetCurrentThreadId()==ui_thread?1u:2u;
}
/* 1 when frame is ancestor itself or below it (+0x70 parents; live objects of the native caller). */
static int rc_is_below(unsigned char *frame,const void *ancestor) {
    for(unsigned depth=0;frame && depth<17;depth++) {if(frame==ancestor) return 1;frame=*(unsigned char *volatile *)(frame+0x70);}
    return 0;
}
/* mining: 0x7884a0's camera test from the latched view points. */
#include "lockstep_mining_near.h"
static volatile LONG64 rc_mining_calls,rc_mining_near_count,rc_mining_foreign;
static int rc_mining_near(void *cluster,const float *pos,void *frame) {
    InterlockedIncrement64(&rc_mining_calls);
    const LONG count=InterlockedCompareExchange(&rc_shape_count,0,0);float best=-1.0f;int candidates=0;
    if(cluster && pos && frame) {
        if(!rc_is_below(frame,cluster)) InterlockedIncrement64(&rc_mining_foreign);
        else {
            const double now=rc_thread_time();__declspec(align(16)) float f[16];int have_frame=0;
            const LONG own=InterlockedCompareExchange(&rc_shape_own,0,0);
            for(LONG i=0;i<count && i<(LONG)VIEW_MAX;i++) {
                void *point=rc_shape_points[i];
                if(!point || rc_shape_clusters[i]!=cluster) continue;
                if(i==own && !hyb_inside(frame)) continue; /* hybrid: the owner's ship counts inside its sector only */
                if(!have_frame) {rc_gtr(frame,f,now,cluster);have_frame=1;}
                __declspec(align(16)) float v[16];rc_gtr(point,v,now,cluster);
                const float d=rc_mining_dist2(f,v,pos);++candidates;
                if(best<0 || d<best) best=d;
            }
        }
    }
    const int is_near=rc_mining_is_near(best);
    if(is_near) InterlockedIncrement64(&rc_mining_near_count);
    if(rc_pick_rows_ticks && cluster) {const float row[3]={best,(float)candidates,(float)is_near};rc_pick_note_pos(0x109u,cluster,RC_OBJ_R12,is_near,row);}
    return is_near;
}
/* highway_speed: the seed of an AI ship's tube speed jitter, from the runtime ID the native code loaded (rbp). */
static volatile LONG64 rc_hw_speed_keyed,rc_hw_speed_unmapped;
static uint64_t rc_hw_speed_seed(uint64_t runtime) {
    unsigned klass=WORLD_KEY_NONE;const uint64_t key=runtime?world_identity_key(runtime,&klass):0;
    InterlockedIncrement64(key?&rc_hw_speed_keyed:&rc_hw_speed_unmapped);
    return key;
}
/* The jump thunk of 0xeb0a2c: rbp = rc_hw_speed_seed(rbp), xmm0 (the tube factor) kept, the multiplier in rax as the
 * replaced movabs leaves it, and back to the imul at resume. Volatile registers are not read after the site. */
static unsigned rc_hw_speed_stub_bytes(unsigned char *p,const void *resume) {
    static const unsigned char head[]={0x48,0x83,0xec,0x30, 0xf3,0x0f,0x11,0x44,0x24,0x20, 0x48,0x89,0xe9, 0x48,0xb8};
    static const unsigned char tail[]={0xff,0xd0, 0x48,0x89,0xc5, 0xf3,0x0f,0x10,0x44,0x24,0x20, 0x48,0x83,0xc4,0x30,
        0x48,0xb8,0x2d,0x7f,0x95,0x4c,0x2d,0xf4,0x51,0x58, 0xff,0x25,0,0,0,0};
    unsigned n=0;void *fn=(void*)rc_hw_speed_seed;
    memcpy(p+n,head,sizeof(head));n+=sizeof(head);memcpy(p+n,&fn,8);n+=8;memcpy(p+n,tail,sizeof(tail));n+=sizeof(tail);
    memcpy(p+n,&resume,8);n+=8;return n;
}
/* The jump thunk of 0x78854a: rc_mining_near(rdi, r13, rsi), then the native no-reference state and back to resume. */
/* A thunk made of head, rc_hw_speed_seed, tail, resume. */
static unsigned rc_hw_seed_thunk(unsigned char *p,const unsigned char *head,unsigned heads,const unsigned char *tail,unsigned tails,const void *resume) {
    unsigned n=0;void *fn=(void*)rc_hw_speed_seed;
    memcpy(p+n,head,heads);n+=heads;memcpy(p+n,&fn,8);n+=8;memcpy(p+n,tail,tails);n+=tails;memcpy(p+n,&resume,8);n+=8;return n;
}
/* 0xeb0f19: [rsp+0x38] (the wobble's FloatState state) = rc_hw_speed_seed([rax+8]); xmm1, FloatState's range, kept. */
static unsigned rc_hw_wobble_stub_bytes(unsigned char *p,const void *resume) {
    static const unsigned char head[]={0x48,0x83,0xec,0x30, 0xf3,0x0f,0x7f,0x4c,0x24,0x20, 0x48,0x8b,0x48,0x08, 0x48,0xb8};
    static const unsigned char tail[]={0xff,0xd0, 0xf3,0x0f,0x6f,0x4c,0x24,0x20, 0x48,0x89,0x44,0x24,0x68, 0x48,0x83,0xc4,0x30, 0xff,0x25,0,0,0,0};
    return rc_hw_seed_thunk(p,head,sizeof(head),tail,sizeof(tail),resume);
}
/* 0xeb1092: rdx = rc_hw_speed_seed([rcx+8]) and test rdx,rdx for the js at the resume; xmm4 kept, xmm1 zero again. */
static unsigned rc_hw_bump_stub_bytes(unsigned char *p,const void *resume) {
    static const unsigned char head[]={0x48,0x83,0xec,0x30, 0xf3,0x0f,0x7f,0x64,0x24,0x20, 0x48,0x8b,0x49,0x08, 0x48,0xb8};
    static const unsigned char tail[]={0xff,0xd0, 0x48,0x89,0xc2, 0xf3,0x0f,0x6f,0x64,0x24,0x20, 0x0f,0x57,0xc9, 0x48,0x83,0xc4,0x30, 0x48,0x85,0xd2, 0xff,0x25,0,0,0,0};
    return rc_hw_seed_thunk(p,head,sizeof(head),tail,sizeof(tail),resume);
}
#include "lockstep_traffic_rows.h"
#include "lockstep_traffic_keep.h"   /* traffic_keep: real traffic ships stay near any view point of their sector */
static unsigned vsc_fpc_frame_stub_bytes(unsigned char *p,const void *resume);   /* lockstep_view_scenes.h */
static unsigned rc_jump_stub_bytes(unsigned i,unsigned char *p,const void *resume) {
    if(rc_jumps[i].group==RC_VIEW_SCENES) return vsc_fpc_frame_stub_bytes(p,resume);
    if(rc_jumps[i].rva==TQ_EARLY_SITE) return tq_early_stub_bytes(p);
    if(rc_jumps[i].rva==TP_HOOK_SITE) return tp_hook_stub_bytes(p);
    if(rc_jumps[i].rva==0xeb0a2cu) return rc_hw_speed_stub_bytes(p,resume);
    if(rc_jumps[i].rva==0xeb0f19u) return rc_hw_wobble_stub_bytes(p,resume);
    if(rc_jumps[i].rva==0xeb1092u) return rc_hw_bump_stub_bytes(p,resume);
    if(rc_jumps[i].rva==RCF_ZONE_SECTOR_SITE) return rc_rsim_zone_stub_bytes(p,rc_jump_stub(i));
    if(rc_jumps[i].rva==RCF_ZONE_REMOVED_SITE) return rc_rsim_kept_stub_bytes(p,rc_jump_stub(i));
    static const unsigned char head[]={0x48,0x83,0xec,0x20, 0x48,0x89,0xf9, 0x4c,0x89,0xea, 0x49,0x89,0xf0, 0x48,0xb8};
    static const unsigned char tail[]={0xff,0xd0, 0x48,0x83,0xc4,0x20, 0x0f,0xb6,0xd8, 0x41,0xbc,0x02,0,0,0, 0x41,0xbe,0x17,0,0,0,
        0x44,0x89,0xb5,0xe8,0x01,0,0, 0x48,0xc7,0x44,0x24,0x60,0,0,0,0, 0xff,0x25,0,0,0,0};
    unsigned n=0;void *fn=(void*)rc_mining_near;
    memcpy(p+n,head,sizeof(head));n+=sizeof(head);memcpy(p+n,&fn,8);n+=8;memcpy(p+n,tail,sizeof(tail));n+=sizeof(tail);
    memcpy(p+n,&resume,8);n+=8;return n;
}
/* xs_detail: ShipExtraSmall::vfunc876's soft target, external view and camera distance. */
typedef char (*rc_xs_external_fn)(void);
typedef float (*rc_xs_distance_fn)(void *);
typedef void **(*rc_xs_target_fn)(void *,void **);
static rc_xs_external_fn rc_xs_external_native; /* tests only: replaces 0x9fc0e0 */
static rc_xs_distance_fn rc_xs_distance_native; /* tests only: replaces 0x3e40a0 */
static rc_xs_target_fn rc_xs_target_native;     /* tests only: replaces 0x9fcd70 */
static volatile LONG64 rc_xs_near,rc_xs_far,rc_xs_targets;
/* The virtual players' per-slot view (lockstep_pilot_stock_view.h), through pointers tests can stand in for. */
static void *rc_vpl_ship_native(unsigned k) {return k>=1 && k<=pilot_slot_count && pilot_slots[k-1].resolved?pilot_slots[k-1].object:NULL;}
static unsigned (*rc_vpl_count)(void)=vpl_slot_count;
static uint64_t (*rc_vpl_target)(unsigned)=vpl_soft_target;
static int (*rc_vpl_external)(unsigned)=vpl_external_view;
static void *(*rc_vpl_ship)(unsigned)=rc_vpl_ship_native;
/* 0x7e5346: in a stock session the ship when it is some slot's soft target (else NULL), as the getter writes it. */
static void **rc_xs_target(void *ship,void **out) {
    InterlockedIncrement64(&rc_stub_calls[RC_XS_TARGET_CALL]);
    const unsigned slots=rc_vpl_count();
    if(!slots || InterlockedCompareExchange(&rc_shape_count,0,0)<0)
        return (rc_xs_target_native?rc_xs_target_native:(rc_xs_target_fn)(void *)(X4P(rc_calls[RC_XS_TARGET_CALL].target)))(ship,out);
    *out=NULL;
    const uint64_t runtime=ship?*(volatile uint64_t *)((unsigned char*)ship+8):0,portable=runtime?world_identity_portable(runtime):0;
    for(unsigned k=1;portable && k<=slots;k++) {
        const uint64_t t=rc_vpl_target(k);
        if(t>1 && t==portable) {*out=ship;InterlockedIncrement64(&rc_xs_targets);break;}
    }
    return out;
}
static char rc_xs_external(void) {
    InterlockedIncrement64(&rc_stub_calls[RC_XS_EXTERNAL_CALL]);
    if(InterlockedCompareExchange(&rc_shape_count,0,0)<0)
        return (rc_xs_external_native?rc_xs_external_native:(rc_xs_external_fn)(void *)(X4P(rc_calls[RC_XS_EXTERNAL_CALL].target)))();
    const unsigned slots=rc_vpl_count();
    if(!slots) return 1;
    for(unsigned k=1;k<=slots;k++) if(rc_vpl_external(k)) return 1;
    return 0;
}
static float rc_xs_distance(void *ship) {
    InterlockedIncrement64(&rc_stub_calls[RC_XS_DISTANCE_CALL]);
    const LONG count=InterlockedCompareExchange(&rc_shape_count,0,0);
    if(count<0) return (rc_xs_distance_native?rc_xs_distance_native:(rc_xs_distance_fn)(void *)(X4P(rc_calls[RC_XS_DISTANCE_CALL].target)))(ship);
    void *sector=ship?rc_shape_sector(*(unsigned char *volatile *)((unsigned char*)ship+0x70)):NULL;
    const double now=rc_thread_time();float best=-1.0f;
    const unsigned slots=rc_vpl_count();
    /* A stock session: the ships of the slots in external view; else the latched view points. */
    const unsigned candidates=slots?slots:(unsigned)(count>0?count:0);
    for(unsigned i=0;sector && i<candidates && i<(slots?slots:VIEW_MAX);i++) {
        void *point;
        if(slots) {
            if(!rc_vpl_external(i+1) || !(point=rc_vpl_ship(i+1))) continue;
            if(rc_shape_sector(*(unsigned char *volatile *)((unsigned char*)point+0x70))!=sector) continue;
        } else {
            point=rc_shape_points[i];
            if(!point || rc_shape_sectors[i]!=sector) continue;
        }
        __declspec(align(16)) float a[16],b[16];rc_gtr(point,a,now,sector);rc_gtr(ship,b,now,sector);
        const float dx=a[0]-b[0],dy=a[1]-b[1],dz=a[2]-b[2],d=dx*dx+dy*dy+dz*dz;
        if(best<0 || d<best) best=d;
    }
    if(best<0) best=3.0e38f;
    InterlockedIncrement64(best<4.0e6f?&rc_xs_near:&rc_xs_far);
    if(rc_pick_rows_ticks && ship) {const float row[3]={best,0,0};rc_pick_note_pos(0x10au,ship,RC_OBJ_R12,best<4.0e6f,row);}
    return best;
}
/* camera_probe: pass-through counters by thread class. */
static volatile LONG64 rc_probe_counts[RC_PROBE_SITES][3],rc_probe_crystal_far;
typedef float (*rc_probe_distance_fn)(void *,void *);
typedef void **(*rc_probe_walk_fn)(void *,void **);
typedef void *(*rc_probe_vector_fn)(void *,float *,void *);
typedef void *(*rc_probe_offset_fn)(void *,float *,double,void *);
static rc_probe_distance_fn rc_probe_distance_native; /* tests only */
static rc_probe_walk_fn rc_probe_walk_native;
static rc_probe_vector_fn rc_probe_vector_native;
static rc_probe_offset_fn rc_probe_offset_native;
static void rc_probe_note(unsigned k) {
    InterlockedIncrement64(&rc_stub_calls[RC_PROBE_CALL+k]);InterlockedIncrement64(&rc_probe_counts[k][rc_thread_class()]);
}
/* mining: the Crystal pass's camera distance (0x73f6a3) from the view points latched in the object's sector. */
static float rc_probe_crystal(void *object,void *camera) {
    rc_probe_note(0);
    const LONG count=InterlockedCompareExchange(&rc_shape_count,0,0);float d;
    if(count<0) d=(rc_probe_distance_native?rc_probe_distance_native:(rc_probe_distance_fn)(void *)(X4P(rc_calls[RC_PROBE_CALL].target)))(object,camera);
    else {
        void *sector=object?rc_shape_sector(*(unsigned char *volatile *)((unsigned char*)object+0x70)):NULL;
        const double now=rc_thread_time();float best=-1.0f;
        for(LONG i=0;sector && i<count && i<(LONG)VIEW_MAX;i++) {
            void *point=rc_shape_points[i];
            if(!point || rc_shape_sectors[i]!=sector) continue;
            __declspec(align(16)) float a[16],b[16];rc_gtr(point,a,now,sector);rc_gtr(object,b,now,sector);
            const float dx=a[0]-b[0],dy=a[1]-b[1],dz=a[2]-b[2],e=dx*dx+dy*dy+dz*dz;
            if(best<0 || e<best) best=e;
        }
        d=best<0?3.0e38f:best;
    }
    if(d>9.0e6f) InterlockedIncrement64(&rc_probe_crystal_far);
    return d;
}
static void **rc_probe_walk(unsigned k,void *unused,void **out) {
    rc_probe_note(k);
    return (rc_probe_walk_native?rc_probe_walk_native:(rc_probe_walk_fn)(void *)(X4P(rc_calls[RC_PROBE_CALL+k].target)))(unused,out);
}
#define RC_PROBE_WALK(k) static void **rc_probe_walk##k(void *unused,void **out) {return rc_probe_walk(k,unused,out);}
RC_PROBE_WALK(1) RC_PROBE_WALK(2) RC_PROBE_WALK(3) RC_PROBE_WALK(4) RC_PROBE_WALK(5) RC_PROBE_WALK(6) RC_PROBE_WALK(7) RC_PROBE_WALK(8) RC_PROBE_WALK(9)
#undef RC_PROBE_WALK
static void *rc_probe_vector(unsigned k,void *a,float *out,void *camera) {
    rc_probe_note(k);
    return (rc_probe_vector_native?rc_probe_vector_native:(rc_probe_vector_fn)(void *)(X4P(rc_calls[RC_PROBE_CALL+k].target)))(a,out,camera);
}
static void *rc_probe_booster_a(void *a,float *out,void *camera) {return rc_probe_vector(10,a,out,camera);}
static void *rc_probe_booster_b(void *a,float *out,void *camera) {return rc_probe_vector(11,a,out,camera);}
static void *rc_probe_zone921(void *camera,float *out,double time,void *frame) {
    rc_probe_note(12);
    return (rc_probe_offset_native?rc_probe_offset_native:(rc_probe_offset_fn)(void *)(X4P(rc_calls[RC_PROBE_CALL+12].target)))(camera,out,time,frame);
}
/* highway_rows: the inputs and settings of the highway spline parameter, passed through. */
typedef struct {uint64_t tick,key;uint32_t site,attention,before,v[4];unsigned char mover;} rc_hw_row_t;
static rc_hw_row_t rc_hw_ring[RC_HWROW_RING];
static volatile LONG64 rc_hw_rows;
static uint64_t rc_hw_from,rc_hw_to; /* the rows' tick window, inclusive; from 0: none */
typedef void (*rc_hw_set_fn)(void *,float);
static rc_probe_offset_fn rc_hw_offset_native; /* tests only: replaces GetOffset 0x97a300 */
static rc_hw_set_fn rc_hw_set_native;          /* tests only: replaces 0x5f7a50 */
/* The highway is live in the native caller (rdi of Highway::vfunc674, rbx of UniverseFrameUpdate). */
static uint32_t rc_hw_param(void *highway) {return highway?*(volatile uint32_t *)((unsigned char*)highway+0x560):0u;}
static void rc_hw_note(uint32_t site,void *highway,uint32_t before,const uint32_t v[4]) {
    const uint64_t tick=stats.issued;
    if(!rc_hw_from || tick<rc_hw_from || tick>rc_hw_to || !highway) return;
    rc_hw_row_t r;memset(&r,0,sizeof(r));r.tick=tick;r.site=site;r.before=before;memcpy(r.v,v,sizeof(r.v));r.mover=(unsigned char)rc_thread_class();
    const unsigned char *p=highway;r.attention=*(volatile uint32_t *)(p+0x1ec);
    const uint64_t runtime=*(volatile uint64_t *)(p+8);unsigned klass;r.key=runtime?world_identity_key(runtime,&klass):0;
    LONG64 index=InterlockedIncrement64(&rc_hw_rows)-1;rc_hw_ring[(uint64_t)index%RC_HWROW_RING]=r;
}
/* 0x5f4d7a: GetOffset(camera, out, time, highway), the camera relative to the highway. */
static void *rc_hw_offset(void *camera,float *out,double time,void *highway) {
    InterlockedIncrement64(&rc_stub_calls[RC_HWROW_CALL]);const uint32_t before=rc_hw_param(highway);
    void *result=(rc_hw_offset_native?rc_hw_offset_native:(rc_probe_offset_fn)(void *)(X4P(rc_calls[RC_HWROW_CALL].target)))(camera,out,time,highway);
    if(out) {uint32_t v[4];memcpy(v,out,sizeof(v));rc_hw_note(0,highway,before,v);}
    return result;
}
/* 0x5f4fee (k 1) and 0x9fe3fd (k 2): 0x5f7a50(highway, parameter). */
static void rc_hw_set(unsigned k,void *highway,float t) {
    InterlockedIncrement64(&rc_stub_calls[RC_HWROW_CALL+k]);const uint32_t before=rc_hw_param(highway);
    (rc_hw_set_native?rc_hw_set_native:(rc_hw_set_fn)(void *)(X4P(rc_calls[RC_HWROW_CALL+k].target)))(highway,t);
    uint32_t v[4]={0,0,0,0};memcpy(v,&t,4);if(highway) memcpy(v+1,(unsigned char*)highway+0x570,12);
    rc_hw_note(k,highway,before,v);
}
static void rc_hw_set_move(void *highway,float t) {rc_hw_set(1,highway,t);}
static void rc_hw_set_frame(void *highway,float t) {rc_hw_set(2,highway,t);}
/* Every player's highway frame ('every player's highway frame' above): X4's block of UniverseFrameUpdate 0x9fe2e0..0x9fe402
 * (pinned) for one controllable: its class-0x33 ancestor from its parent up, attention (+0x1ec) 8 or more; the controller
 * (+0x200) slot 6 (0x30) into an identity PosRot (translation 0, rows 0x22c01d0..0x22c01f0) at the thread's game time with
 * 1; the translation's z clamped to 0..1 as X4 does (min against 1, then max against 0, a NaN kept); 0x5f7a50. */
#define RC_HW_CLASS 0x33
#define RC_HW_ATTENTION 0x1ecu
#define RC_HW_CONTROLLER 0x200u
#define RC_HW_SETTER 0x5f7a50u
static const double *rc_hw_now_test;   /* tests only: the game time in place of the thread's */
static unsigned char *rc_hw_highway_of(unsigned char *controllable) {
    unsigned char *h=NULL;int attention=0;
    if(!controllable || !read_local(controllable+0x70,&h,8)) return NULL;
    while(h && !rc_is_class(h,RC_HW_CLASS)) if(!read_local(h+0x70,&h,8)) return NULL;
    return h && read_local(h+RC_HW_ATTENTION,&attention,4) && attention>=8?h:NULL;
}
static int rc_hw_follow(unsigned char *controllable,unsigned char *highway) {
    unsigned char *controller=NULL;void **vtable=NULL;void *pose_at=NULL;
    if(!read_local(controllable+RC_HW_CONTROLLER,&controller,8) || !controller || !read_local(controller,&vtable,8) || !vtable ||
       !read_local((unsigned char*)vtable+0x30,&pose_at,8) || !pose_at) return 0;
    __attribute__((aligned(16))) float pose[32]={0,0,0,0, 1,0,0,0, 0,1,0,0, 0,0,1,0};
    ((void (*)(void *,float *,double,unsigned char))pose_at)(controller,pose,rc_hw_now_test?*rc_hw_now_test:rc_thread_time(),1);
    const float z=pose[2],below=!(z>1.0f)?z:1.0f,t=!(0.0f>below)?below:0.0f;
    const uint32_t before=rc_hw_param(highway);
    (rc_hw_set_native?rc_hw_set_native:(rc_hw_set_fn)(void *)(X4P(RC_HW_SETTER)))(highway,t);
    uint32_t v[4]={0,0,0,0};memcpy(v,&t,4);memcpy(v+1,highway+0x570,12);
    rc_hw_note(2,highway,before,v);
    return 1;
}
static void rc_hw_others(void *first) {
    unsigned char *done[VIEW_MAX];unsigned n=0;
    unsigned char *own=rc_hw_highway_of(rc_controllable_of(first));   /* X4's block sets it next */
    if(own) done[n++]=own;
    const unsigned count=2u+(unsigned)rc_more;
    for(unsigned k=1;k<count && k<VIEW_MAX;k++) {
        void *camera=k==1?rc_standin(rc_manager2_camera()):rc_standin(rc_k_manager_camera(k));
        if(!camera) continue;
        InterlockedIncrement64(&rc_hw_others_asked);
        unsigned char *controllable=rc_controllable_of(camera),*highway=rc_hw_highway_of(controllable);
        int seen=!highway;
        for(unsigned i=0;!seen && i<n;i++) seen=done[i]==highway;
        if(seen) continue;
        done[n++]=highway;
        if(rc_hw_follow(controllable,highway)) InterlockedIncrement64(&rc_hw_others_set);
    }
}
static int rc_hw_row(uint64_t index,char *out,size_t cap) {
    LONG64 count=InterlockedCompareExchange64(&rc_hw_rows,0,0);int n;
    if((LONG64)index>=count) return 0;
    if(count>(LONG64)RC_HWROW_RING && index<(uint64_t)(count-(LONG64)RC_HWROW_RING))
        return (n=snprintf(out,cap,"index=%llu evicted=1",(unsigned long long)index))>0 && (size_t)n<cap?n:0;
    const rc_hw_row_t *r=&rc_hw_ring[index%RC_HWROW_RING];static const char *const sites[3]={"offset","move","frame"};
    float f[4],b;memcpy(f,r->v,sizeof(f));memcpy(&b,&r->before,4);
    n=snprintf(out,cap,"index=%llu tick=%llu site=%s key=%016llx attention=%u mover=%u before=%08x v=%08x,%08x,%08x,%08x f=%.9g,%.9g,%.9g,%.9g b=%.9g",
        (unsigned long long)index,(unsigned long long)r->tick,r->site<3?sites[r->site]:"?",(unsigned long long)r->key,r->attention,(unsigned)r->mover,
        r->before,r->v[0],r->v[1],r->v[2],r->v[3],(double)f[0],(double)f[1],(double)f[2],(double)f[3],(double)b);
    return n>0 && (size_t)n<cap?n:0;
}
/* Before the first admitted frame, with the group armed: rows for ticks from..from+ticks-1. */
static int rc_hw_rows_arm(unsigned ticks,unsigned from) {
    if(rc_hw_from) return stats.active && rc_hw_from==from && rc_hw_to==(uint64_t)from+ticks-1;
    if(!(rc_armed_groups&(1u<<RC_HIGHWAY_ROWS)) || !stats.active || !boot_mode || boot_phase || stats.issued ||
       GetCurrentThreadId()!=ui_thread || !ticks || ticks>3600 || !from || from>1000000) return 0;
    rc_hw_rows=0;rc_hw_from=from;rc_hw_to=(uint64_t)from+ticks-1;return 1;
}
static int rc_pick_row(uint64_t index,char *out,size_t cap) {
    LONG64 count=InterlockedCompareExchange64(&rc_pick_rows,0,0);int n;
    if((LONG64)index>=count) return 0;
    if(count>(LONG64)RC_PICK_ROWS && index<(uint64_t)(count-(LONG64)RC_PICK_ROWS))
        return (n=snprintf(out,cap,"index=%llu evicted=1",(unsigned long long)index))>0 && (size_t)n<cap?n:0;
    const rc_pick_row_t *r=&rc_pick_ring[index%RC_PICK_ROWS];
    n=snprintf(out,cap,"index=%llu tick=%llu site=%x two=%u key=%016llx runtime=%llx mover=%u",(unsigned long long)index,
        (unsigned long long)r->tick,r->site,(unsigned)r->two,(unsigned long long)r->key,(unsigned long long)r->runtime,(unsigned)r->mover);
    if(n>0 && r->has_pos && (size_t)n<cap)
        n+=snprintf(out+n,cap-(size_t)n," pos=%.3f,%.3f,%.3f",(double)r->pos[0],(double)r->pos[1],(double)r->pos[2]);
    if(n>0 && r->has_ab && (size_t)n<cap) n+=snprintf(out+n,cap-(size_t)n," a=%u b=%u pend=%u",r->a,r->b,r->pend);
    return n>0 && (size_t)n<cap?n:0;
}
/* Before the first admitted frame, with the policy armed: rows for ticks 1..ticks, or with from > 0 for from..from+ticks
 * (then also on a joiner, whose first frame is not tick 1). */
static int rc_pick_rows_arm(unsigned ticks,uint64_t from) {
    if(rc_pick_rows_ticks) return stats.active && rc_pick_rows_ticks==ticks && rc_pick_rows_from==from;
    if(!(rc_policy || (rc_armed_groups&((1u<<RC_MINING)|(1u<<RC_XS)))) || !stats.active || !boot_mode || boot_phase || (!from && stats.issued) ||
       GetCurrentThreadId()!=ui_thread || !ticks || ticks>600) return 0;
    rc_pick_rows=0;rc_pick_rows_ticks=ticks;rc_pick_rows_from=from;return 1;
}
/* Reached from a policy thunk: the value the site's load would read, for the object's viewpoint. */
static void *rc_pick(void *object,uint64_t site) {
    InterlockedIncrement64(&rc_picks);
    if(site>=RC_SITES || !rc_page) return NULL;
    const int k=rc_object_k(object,rc_sites[site].object);
    if(k) InterlockedIncrement64(&rc_picks_two);
    InterlockedIncrement64(&rc_site_picks[site]);
    if(rc_pick_rows_ticks) rc_pick_note((uint32_t)site,object,rc_sites[site].object,k);
    if(rc_sites[site].slot==RC_SLOT_UNIVERSE) return rc_page+rc_k_shadow[k];
    return rc_page+rc_k_manager[k];
}
/* The thunk of a policy site (entered by the site's call, rsp = 8 mod 16): saves
 * rax..r11, flags and xmm0..xmm5, calls rc_pick(object, site) and puts the result
 * into the slot of the load's register, so the pops leave only that register changed. */
static unsigned rc_thunk_bytes(unsigned site,unsigned char *p) {
    static const unsigned char head[]={0x50,0x51,0x52,0x41,0x50,0x41,0x51,0x41,0x52,0x41,0x53,0x9c,0x48,0x81,0xec,0x88,0,0,0,
        0xf3,0x0f,0x7f,0x44,0x24,0x20,0xf3,0x0f,0x7f,0x4c,0x24,0x30,0xf3,0x0f,0x7f,0x54,0x24,0x40,
        0xf3,0x0f,0x7f,0x5c,0x24,0x50,0xf3,0x0f,0x7f,0x64,0x24,0x60,0xf3,0x0f,0x7f,0x6c,0x24,0x70};
    static const unsigned char tail[]={0xf3,0x0f,0x6f,0x44,0x24,0x20,0xf3,0x0f,0x6f,0x4c,0x24,0x30,0xf3,0x0f,0x6f,0x54,0x24,0x40,
        0xf3,0x0f,0x6f,0x5c,0x24,0x50,0xf3,0x0f,0x6f,0x64,0x24,0x60,0xf3,0x0f,0x6f,0x6c,0x24,0x70,
        0x48,0x81,0xc4,0x88,0,0,0,0x9d,0x41,0x5b,0x41,0x5a,0x41,0x59,0x41,0x58,0x5a,0x59,0x58,0xc3};
    const rc_site_t *s=&rc_sites[site];unsigned n=0;
    const unsigned reg=((s->prefix[2]>>3)&7u)|(s->prefix[0]&4u?8u:0u); /* ModRM.reg with REX.R */
    const uint32_t slot=reg==0?0xc0u:reg==1?0xb8u:reg==2?0xb0u:reg==8?0xa8u:0u;
    if(!slot || !s->object) return 0;
    memcpy(p+n,head,sizeof(head));n+=sizeof(head);
    if(s->object==RC_OBJ_RDI) {p[n]=0x48;p[n+1]=0x89;p[n+2]=0xf9;} else {p[n]=0x4c;p[n+1]=0x89;p[n+2]=0xe1;} /* mov rcx, rdi / r12 */
    n+=3;p[n++]=0xba;uint32_t index=site;memcpy(p+n,&index,4);n+=4;                                     /* mov edx, site */
    p[n++]=0x48;p[n++]=0xb8;void *fn=(void*)rc_pick;memcpy(p+n,&fn,8);n+=8;                              /* mov rax, rc_pick */
    p[n++]=0xff;p[n++]=0xd0;                                                                                 /* call rax */
    p[n++]=0x48;p[n++]=0x89;p[n++]=0x84;p[n++]=0x24;memcpy(p+n,&slot,4);n+=4;                            /* mov [rsp+slot], rax */
    memcpy(p+n,tail,sizeof(tail));n+=sizeof(tail);
    return n;
}
static void *rc_ancestor(void *object,int klass) {
    unsigned char *p=object;
    for(unsigned depth=0;p && depth<17;depth++) {
        void **vtable=NULL;rc_is_class_fn is_class=NULL;
        if(!read_local(p,&vtable,8) || !vtable || !read_local((unsigned char*)vtable+0x11e8,&is_class,8) || !is_class) return NULL;
        if(is_class(p,klass)) return p;
        if(!read_local(p+0x70,&p,8)) return NULL;
    }
    return NULL;
}
/* The state a written site of ours must be in: the thunk form under the policy, else the page slot. */
static int rc_site_ours(unsigned i) {return rc_policy && rc_sites[i].object?2:1;}
/* field_fill: region content becomes objects from view point 1 at a fixed point of the frame. */
#define RC_FILL_MANAGER RCF_MANAGER /* the U::Regions::RegionManager; its store at +0x60 */
#define RC_FILL_RADII RCF_RADII     /* {begin, end} of rows of 5 floats: field value from [0], radius [3] */
#define RC_FILL_ENTRIES 8192u   /* the active list's entries one fill copies (1024 until 2 Dec: field_stores add every store's) */
#define RC_FILL_DOMAIN 0x58344c4649454c44ULL
#define RC_FILL_AREA_DOMAIN 0x58344c4641524541ULL
typedef struct {
    void (*position)(void *record,float *out,void *zone,void *cell,unsigned char late);
    void *(*emplace)(void *tree,void *out,void *hint,void **key,void *record);
    void *(*node)(void *tree);
    void (*construct)(void *at,void **key,void *record);
    void (*release)(void *node,size_t size);
    void (*refresh)(void *entry);
    void *(*area)(void *sector,float *pos,void *wares,char a,char b,char c,char d,unsigned e,float *factor);
} rc_fill_calls_t;
static const rc_fill_calls_t *rc_fill_test; /* tests only: replaces the native functions */
static int rc_fill_view; /* 'view': the fill runs; 'block': only the render pass's insert is closed */
static volatile LONG64 rc_fill_frames,rc_fill_cells,rc_fill_nodes,rc_fill_spawned;
static rc_fill_calls_t rc_fill_calls(void) {
    if(rc_fill_test) return *rc_fill_test;
    rc_fill_calls_t c;
    c.position=(void (*)(void *,float *,void *,void *,unsigned char))(void *)(X4P(0xee5b30u));
    c.emplace=(void *(*)(void *,void *,void *,void **,void *))(void *)(X4P(0xf33dd0u));
    c.node=(void *(*)(void *))(void *)(X4P(0x6976e0u));
    c.construct=(void (*)(void *,void **,void *))(void *)(X4P(0xf35460u));
    c.release=(void (*)(void *,size_t))(void *)(X4P(0x174f310u));
    c.refresh=(void (*)(void *))(void *)(X4P(0xee6a80u));
    c.area=(void *(*)(void *,float *,void *,char,char,char,char,unsigned,float *))(void *)(X4P(0x78a690u));
    return c;
}
/* A node's resource area on a word from its position: the same whatever walks the dirty fields and on whichever thread. */
static void *rc_fill_area_tls(unsigned char *tls,void *sector,float *pos,void *wares,char a,char b,char c,char d,unsigned e,float *factor) {
    const rc_fill_calls_t calls=rc_fill_calls();
    if(!tls) return calls.area(sector,pos,wares,a,b,c,d,e,factor);
    uint32_t bits[3];memcpy(bits,pos,sizeof(bits));
    const uint64_t word=lockstep_seed(RC_FILL_AREA_DOMAIN,((uint64_t)bits[0]<<32)|bits[1],bits[2],0,0,0);
    uint64_t saved;memcpy(&saved,tls+0x318,8);memcpy(tls+0x318,&word,8);
    void *const area=calls.area(sector,pos,wares,a,b,c,d,e,factor);
    memcpy(tls+0x318,&saved,8);
    return area;
}
static void *rc_fill_area(void *sector,float *pos,void *wares,char a,char b,char c,char d,unsigned e,float *factor) {
    InterlockedIncrement64(&rc_stub_calls[RC_FILL_AREA_CALL]);
    void **tls=*(void ***)((unsigned char *)NtCurrentTeb()+0x58);
    return rc_fill_area_tls(tls?(unsigned char *)tls[0]:NULL,sector,pos,wares,a,b,c,d,e,factor);
}
/* The render pass's refresh: with the fill running it has done this frame's already. */
static void rc_fill_render_refresh(void *entry) {
    InterlockedIncrement64(&rc_stub_calls[RC_FILL_REFRESH_CALL]);
    if(!rc_fill_view) rc_fill_calls().refresh(entry);
}
static void *rc_fill_slot(void *object,unsigned offset) {return (*(void ***)object)[offset/8u];}
/* The field's radius, squared, as Field::vfunc10 and the render pass take it. */
static float rc_fill_radius_sq(unsigned char *field) {
    const float value=((float (*)(void *))rc_fill_slot(field,0x20))(field);
    float *const *table=*(float *const *const *)(X4P(RC_FILL_RADII));
    const float *p=table[0];
    while(p!=table[1] && !(*p<=value)) p+=5;
    if(p==table[1]) p=table[1]-5;
    return p[3]*p[3];
}
/* Into the field's pending tree (root +0x58, leftmost +0x70, count +0x78), as the render pass does. */
static void rc_fill_insert(const rc_fill_calls_t *c,unsigned char *field,void *cell,void *record) {
    unsigned char *tree=field+0x50;void *key=cell;
    EnterCriticalSection((LPCRITICAL_SECTION)(field+0x20));
    if(*(void **)(field+0x58)) {unsigned char out[16];c->emplace(tree,out,NULL,&key,record);}
    else {
        unsigned char *node=c->node(tree);
        *(void **)(field+0x58)=node;*(void **)(field+0x70)=node;*(void **)node=tree;
        c->construct(node+0x20,&key,record);
        *(uint64_t *)(field+0x78)=1;*(uint32_t *)(node+0x18)=1;
    }
    LeaveCriticalSection((LPCRITICAL_SECTION)(field+0x20));
}
/* A record of a cell (+0x10 of its node: position, +0x40 its drift, +0x60 the time it was placed) that lies clearly out of every
 * point's reach: its place in the cell's own axes is position + drift * age (0xee5b30, which then also turns the record's axes
 * with two trigonometric calls and, for another zone, composes through the view caches; 0.25 ms of a busy step, 3,000 records).
 * 0.2% of the squared radius is kept as a margin, metres against rounding of centimetres: anything nearer is X4's to place.
 * Every 256th answer is compared with X4's; a difference ends the shortcut (field_fill's far: status) and X4 places them all. */
static volatile LONG rc_fill_far_off;static volatile LONG64 rc_fill_fars,rc_fill_far_checked,rc_fill_far_bad;
static int rc_fill_far(const unsigned char *record,double now,const float (*at)[3],unsigned n,float radius) {
    float pos[3],drift[3];double placed;
    memcpy(pos,record,12);memcpy(drift,record+0x40,12);memcpy(&placed,record+0x60,8);
    const float age=(float)(now-placed),limit=radius*1.002f+1.0f;
    for(unsigned k=0;k<3;k++) pos[k]+=age*drift[k];
    for(unsigned k=0;k<n;k++) {
        const float dx=pos[0]-at[k][0],dy=pos[1]-at[k][1],dz=pos[2]-at[k][2];
        if(!(dx*dx+dy*dy+dz*dz>limit)) return 0;
    }
    return n!=0;
}
/* One tree node of an entry (key +0x20 the field, list +0x28, count +0x30): its nodes within the field's radius of any of
 * the n points (view point 1's, then with 'views' those of the other view points, all in view point 1's zone's axes). */
static void rc_fill_field(const rc_fill_calls_t *c,unsigned char *cell,unsigned char *hit,void *zone,const float (*at)[3],unsigned n,double now) {
    unsigned char *const field=*(unsigned char **)(hit+0x20);
    /* An empty list has nothing to take, whatever the field says: its count lies beside the key, its head a cache miss away
     * (6 Dec: 0.27 ms of a busy step was that miss, for some 500 cells' lists, nearly all of them empty). */
    if(!*(uint64_t *)(hit+0x30)) return;
    if(!field || !((char (*)(void *))rc_fill_slot(field,0xd8))(field)) return;
    void *const *variants=((void *const *(*)(void *))rc_fill_slot(field,0xe8))(field);
    if(variants[0]==variants[1]) return;
    EnterCriticalSection((LPCRITICAL_SECTION)(field+0x20));
    const int busy=*(uint64_t *)(field+0x78)!=0;
    LeaveCriticalSection((LPCRITICAL_SECTION)(field+0x20));
    if(busy) return;
    const float radius=rc_fill_radius_sq(field);
    unsigned char *const list=*(unsigned char **)(hit+0x28);
    for(unsigned char *node=*(unsigned char **)list,*next;node!=list;node=next) {
        next=*(unsigned char **)node;
        if(node[0x90]) continue;
        InterlockedIncrement64(&rc_fill_nodes);
        /* only in the cell's own axes ('views'): another zone's are X4's to compose */
        int far_away=zone==(void *)cell && !rc_fill_far_off && rc_fill_far(node+0x10,now,at,n,radius);
        if(far_away && (InterlockedIncrement64(&rc_fill_fars)&255)) continue;
        __declspec(align(16)) float m[16];
        c->position(node+0x10,m,zone,cell,0);
        unsigned inside=0;
        for(unsigned k=0;k<n && !inside;k++) {
            const float dx=m[0]-at[k][0],dy=m[1]-at[k][1],dz=m[2]-at[k][2];
            inside=dx*dx+dy*dy+dz*dz<=radius;
        }
        if(far_away) {InterlockedIncrement64(&rc_fill_far_checked);if(inside) {InterlockedIncrement64(&rc_fill_far_bad);InterlockedExchange(&rc_fill_far_off,1);}}
        if(!inside) continue;
        rc_fill_insert(c,field,cell,node+0x10);
        unsigned char *const prev=*(unsigned char **)(node+8);
        *(unsigned char **)prev=next;*(unsigned char **)(next+8)=prev;--*(uint64_t *)(hit+0x30);
        c->release(node,0xa0);
        InterlockedIncrement64(&rc_fill_spawned);
    }
}
/* The next tree node in order (parent +0, left +8, right +0x10); the header is the root's parent, its left the root. */
static unsigned char *rc_fill_next(unsigned char *n) {
    unsigned char *right=*(unsigned char **)(n+0x10);
    if(right) {
        for(unsigned char *left;(left=*(unsigned char **)(right+8))!=NULL;) right=left;
        return right;
    }
    unsigned char *parent=*(unsigned char **)n;
    while(*(unsigned char **)(parent+8)!=n) {n=parent;parent=*(unsigned char **)n;}
    return parent;
}
/* 0 only when the store has more entries than the copy holds: never a partial pass. */
/* A view point's zone takes field objects as view point 1's does in X4's render pass: not a highway, attention >= 8. */
static int rc_fill_zone_takes(unsigned char *zone) {
    int32_t attention=0;return zone && !rc_is_class(zone,0x33) && read_local(zone+0x1ec,&attention,4) && attention>=8;
}
/* View point i of the latch (1..view_count-1), checked against its ID; NULL when gone. */
static void *rc_view_point(unsigned i) {
    void *p=i<view_count && i<VIEW_MAX?view_points[i]:NULL;uint64_t id=0;
    return p && read_local((unsigned char*)p+8,&id,8) && id==view_ids[i]?p:NULL;
}
/* effect_views (native_gate_effect_views, 4 Dec, docs/P1_ONLY_CONTENT.md item F2; with region 'sim'; a default since its
 * census, 4 Dec: 2 clients, 150 ms, players apart then together, in sync): EffectField::vfunc10 0xee07c0 asks only
 * X4's player (view point 1 here) whether it is within the field's
 * distance of the point it drew (the call at 0xee096d), and makes the effect in that player's SECTOR: after the call
 * rbx is still the sector of the player load at 0xee086a, and the near branch walks [rbx+0x70] to the cluster
 * (0xee09ae), FindZoneAt(rbx), CreateTempZone in it, three FloatState draws and SpawnEffect. So the Boron lightning
 * regions flashed only around player 1, and in player 1's sector [F, X4.exe 9.00].
 * Here the call goes through rc_ev_entry (its own frame, an unwind entry from .seh_proc): it hands rc_ev_distance the
 * call's six arguments and the address of rbx's copy; view point 1's answer is rc_rsim_distance's (the simulation's
 * transform), then every latched view point 2..N whose cluster is the region's: the squared distance of its simulation
 * transform (rc_gtr at the thread's game time, into the region's frame) to the point. The smallest wins (ties: the
 * lowest index, view point 1 first) and its sector goes back into rbx, so the effect is made where that player is.
 * Latched view points, their transforms at the tick's game time and the region's draws are the same on every client:
 * the answer and the draws that follow are too. With one view point (or none other in the cluster) it is
 * rc_rsim_distance's answer and rbx as X4 had it. Off: the same (the flag only gates the loop).
 * Status (region camera status row): effect_views=on/calls/moved. */
static int rc_effect_views;
static volatile LONG64 rc_ev_calls,rc_ev_moved;
static float rc_ev_distance(void *object,float *point,void *space,uint32_t flag,uint64_t e,float f,void **sector) {
    float best=rc_rsim_distance(object,point,space,flag,e,f);
    if(!rc_effect_views || !rc_rsim || !sector || !point || !space || flag!=1u || f!=0.0f || !rc_standin(rc_manager_camera()) || !view_latched) return best;
    InterlockedIncrement64(&rc_ev_calls);
    void *const cluster=rc_ancestor(space,0xf);void *chosen=NULL;
    if(!cluster) return best;
    for(unsigned i=1;i<view_count && i<VIEW_MAX;i++) {
        void *const p=rc_view_point(i);
        if(!p || rc_ancestor(p,0xf)!=cluster) continue;
        void *const s=rc_ancestor(p,0x58);
        if(!s) continue;
        __declspec(align(16)) float m[16];rc_gtr(p,m,rc_thread_time(),space);
        const float dx=m[0]-point[0],dy=m[1]-point[1],dz=m[2]-point[2],d=dx*dx+dy*dy+dz*dz;
        if(d<best) {best=d;chosen=s;}
    }
    if(chosen) {*sector=chosen;InterlockedIncrement64(&rc_ev_moved);}
    return best;
}
/* The entry the stub of call 67 jumps to ([rsp] = 0xee0972): arguments 5 and 6 copied down, rbx's copy as the 7th. */
static void *const rc_ev_keep[1] __attribute__((used))={(void*)rc_ev_distance};
__asm__(".text\n.p2align 4\n.def rc_ev_entry; .scl 3; .type 32; .endef\n.seh_proc rc_ev_entry\nrc_ev_entry:\n"
        " subq $0x48,%rsp\n .seh_stackalloc 0x48\n .seh_endprologue\n"
        " movq 0x70(%rsp),%rax\n movq %rax,0x20(%rsp)\n movq 0x78(%rsp),%rax\n movq %rax,0x28(%rsp)\n"
        " movq %rbx,0x38(%rsp)\n leaq 0x38(%rsp),%rax\n movq %rax,0x30(%rsp)\n"
        " call *rc_ev_keep(%rip)\n"
        " movq 0x38(%rsp),%rbx\n addq $0x48,%rsp\n ret\n.seh_endproc\n");
extern char rc_ev_entry[];
static unsigned rc_fill_points; /* the points of the last fill (status) */
/* 'views': the latched view points whose zone takes field objects, with their clusters (one frame's). */
static unsigned rc_fill_view_points(void *viewpoint,void *points[VIEW_MAX],void *clusters[VIEW_MAX]) {
    unsigned n=0;
    for(unsigned i=0;i<view_count && i<VIEW_MAX;i++) {
        void *const p=i?rc_view_point(i):viewpoint;
        if(!p || !rc_fill_zone_takes(rc_ancestor(p,0x6d))) continue;
        points[n]=p;clusters[n]=rc_ancestor(p,0xf);++n;
    }
    return n;
}
static int rc_fill_frame_tls(void *viewpoint,uint64_t tick,unsigned char *tls) {
    unsigned char *const zone=rc_view_zone;
    if(!tls || !zone || !rc_view_sector) return 1;
    const int own=rc_fill_zone_takes(zone);
    /* 'views': every latched view point whose zone takes field objects; each entry is walked in its cell's own frame with
     * those of the cell's cluster (the stores of field_stores hold cells of several clusters; a node's position in its own
     * cell needs no composition, 0xee5b30 composes through the published caches only toward another zone). */
    void *vps[VIEW_MAX],*vclusters[VIEW_MAX];const unsigned nvps=rc_fill_views?rc_fill_view_points(viewpoint,vps,vclusters):0;
    const int insert=rc_fill_views?nvps!=0:own;
    unsigned char *const manager=*(unsigned char **)(X4P(RC_FILL_MANAGER));
    if(!manager) return 1;
    unsigned char *const store=manager+0x60;
    static unsigned char *copy[RC_FILL_ENTRIES];size_t count;
    EnterCriticalSection((LPCRITICAL_SECTION)(store+0x68));
    unsigned char **const begin=*(unsigned char ***)(store+0x40),**const end=*(unsigned char ***)(store+0x48);
    count=(size_t)(end-begin);
    if(count<=RC_FILL_ENTRIES && count) memcpy(copy,begin,count*sizeof(*copy));
    LeaveCriticalSection((LPCRITICAL_SECTION)(store+0x68));
    if(count>RC_FILL_ENTRIES) return 0;
    const rc_fill_calls_t c=rc_fill_calls();
    double now;memcpy(&now,tls+0x300,8);
    /* The points the fill takes nodes for: view point 1 when its zone takes them; with 'views' every other latched view
     * point in view point 1's cluster (the region holder's: the store holds that cluster's cells only) whose own zone
     * takes them, in slot order; all in view point 1's zone's axes. */
    float at[VIEW_MAX][3];unsigned points=0;
    if(!rc_fill_views) {
        __declspec(align(16)) float m[16];rc_gtr(viewpoint,m,now,zone);
        if(own) {at[0][0]=m[0];at[0][1]=m[1];at[0][2]=m[2];points=1;}
    }
    rc_fill_points=rc_fill_views?nvps:points;
    uint64_t saved;memcpy(&saved,tls+0x318,8);
    const uint64_t word=lockstep_seed(RC_FILL_DOMAIN,tick,0,0,0,0);memcpy(tls+0x318,&word,8);
    for(size_t i=0;i<count;i++) {
        unsigned char *const entry=copy[i];
        EnterCriticalSection((LPCRITICAL_SECTION)(entry+0x8f0));
        unsigned char *const cell=*(unsigned char **)(entry+0x8e0);
        if(cell && !(*(uint32_t *)(cell+0x1e4)&0x20000u)) {
            c.refresh(entry);
            InterlockedIncrement64(&rc_fill_cells);
            if(insert && ((char (*)(void *,int32_t,int))rc_fill_slot(cell,0x1580))(cell,*(int32_t *)(cell+0x1ec),0)) {
                unsigned char *const header=entry+0x10;
                if(rc_fill_views) { /* the view points of the cell's cluster, in the cell's axes */
                    void *const cluster=rc_ancestor(cell,0xf);points=0;
                    for(unsigned k=0;k<nvps;k++) {
                        if(!cluster || vclusters[k]!=cluster) continue;
                        __declspec(align(16)) float m[16];rc_gtr(vps[k],m,now,cell);
                        at[points][0]=m[0];at[points][1]=m[1];at[points][2]=m[2];++points;
                    }
                    if(points) for(unsigned char *walk=*(unsigned char **)(entry+0x30);walk!=header;walk=rc_fill_next(walk)) rc_fill_field(&c,cell,walk,cell,(const float (*)[3])at,points,now);
                } else for(unsigned char *walk=*(unsigned char **)(entry+0x30);walk!=header;walk=rc_fill_next(walk)) rc_fill_field(&c,cell,walk,zone,(const float (*)[3])at,points,now);
            }
        }
        LeaveCriticalSection((LPCRITICAL_SECTION)(entry+0x8f0));
    }
    memcpy(tls+0x318,&saved,8);
    InterlockedIncrement64(&rc_fill_frames);
    return 1;
}
static int rc_fill_frame(void *viewpoint,uint64_t tick) {
    void **tls=*(void ***)((unsigned char *)NtCurrentTeb()+0x58);
    return rc_fill_frame_tls(viewpoint,tick,tls?(unsigned char *)tls[0]:NULL);
}
/* field_fill 'views' in Field::vfunc10 0xedc540 (Region::Move, the simulation thread): X4 keeps a field object only within
 * the field's radius (x 1.0201) of the camera's offset in the camera's zone and removes every other one (0xedc9a0); with
 * the fields group that camera is view point 1's stand-in, so objects the fill made for another view point went at the
 * next Region::Move. Two calls go through stubs: GetOffset 0x97a300 at 0xedc629 (the camera's offset, kept for the loop;
 * while view point 1 rides a highway and the zone is another view point's, an offset no object is near: X4 keeps nothing
 * for a player in a highway) and GetTransformRelativeTo 0x3db8a0 at 0xedc734 (the object in the camera's zone; the stub
 * gets the field in r8 from rsi): an object X4 would remove that lies within the same distance of another latched view
 * point in its cluster, whose zone is not a highway, gets the camera's offset as its position, so X4's own test keeps
 * it. Identical on every client: the latch and the transforms are the simulation's. Status field_views=keeps,highway. */
#define RC_FV_OFFSET_CALL 60u      /* 0xedc629 in Field::vfunc10: Camera::GetOffset 0x97a300(camera, &offset, time, zone) */
#define RC_FV_GTR_CALL 61u         /* 0xedc734: GetTransformRelativeTo 0x3db8a0(object, &out, time, zone, 0); mov r8, rsi */
#define RC_FV_FACTOR RCF_FV_FACTOR /* the 1.0201 Field::vfunc10 multiplies the radius' square by */
#define RC_FV_FAR 1.0e18f
static volatile LONG64 rc_fv_keeps,rc_fv_highways,rc_fv_foreign;
typedef void *(*rc_fv_offset_fn)(void *,float *,double,void *);
static rc_fv_offset_fn rc_fv_offset_native; /* tests only: 0x97a300 */
static float rc_fv_factor_test;            /* tests only: in place of the image's 1.0201 */
/* The zone of the first latched view point outside a highway (slot order), NULL if none. */
static void *rc_fv_highway_zone(void) {
    for(unsigned i=1;i<view_count && i<VIEW_MAX;i++) {
        void *const p=rc_view_point(i);void *const zone=p?rc_ancestor(p,0x6d):NULL;
        if(zone && !rc_is_class(zone,0x33)) return zone;
    }
    return NULL;
}
static void *rc_fv_offset(void *camera,float *out,double time,void *zone) {
    InterlockedIncrement64(&rc_stub_calls[RC_FV_OFFSET_CALL]);
    void *const r=(rc_fv_offset_native?rc_fv_offset_native:(rc_fv_offset_fn)(void *)(X4P(rc_calls[RC_FV_OFFSET_CALL].target)))(camera,out,time,zone);
    if(rc_fill_views && rc_fv_thread==GetCurrentThreadId()) {
        if(rc_fv_highway) {out[0]=out[1]=out[2]=RC_FV_FAR;InterlockedIncrement64(&rc_fv_highways);}
        memcpy(rc_fv_camera,out,sizeof(rc_fv_camera));
    }
    return r;
}
static void *rc_fv_gtr(void *object,float *out,void *field,void *zone,unsigned char flag) {
    InterlockedIncrement64(&rc_stub_calls[RC_FV_GTR_CALL]);
    const double now=rc_thread_time();
    (rc_gtr_native?rc_gtr_native:(rc_gtr_fn)(void *)(X4P(rc_calls[RC_FV_GTR_CALL].target)))(object,out,now,zone,flag);
    if(!rc_fill_views || !object || !field || !zone || !view_latched) return out;
    if(rc_fv_thread!=GetCurrentThreadId()) {InterlockedIncrement64(&rc_fv_foreign);return out;}
    float factor=rc_fv_factor_test;if(!(factor>0) && !read_local(X4P(RC_FV_FACTOR),&factor,4)) return out;
    const float limit=rc_fill_radius_sq((unsigned char *)field)*factor;
    float dx=out[0]-rc_fv_camera[0],dy=out[1]-rc_fv_camera[1],dz=out[2]-rc_fv_camera[2];
    if(dx*dx+dy*dy+dz*dz<=limit) return out; /* X4 keeps it */
    void *const cluster=rc_ancestor(object,0xf);
    if(!cluster) return out;
    __declspec(align(16)) float a[16];int placed=0;
    for(unsigned i=1;i<view_count && i<VIEW_MAX;i++) {
        void *const p=rc_view_point(i);void *const pz=p?rc_ancestor(p,0x6d):NULL;
        if(!pz || rc_is_class(pz,0x33) || rc_ancestor(p,0xf)!=cluster) continue;
        if(!placed) {rc_gtr(object,a,now,cluster);placed=1;}
        __declspec(align(16)) float b[16];rc_gtr(p,b,now,cluster);
        dx=a[0]-b[0];dy=a[1]-b[1];dz=a[2]-b[2];
        if(dx*dx+dy*dy+dz*dz<=limit) {memcpy(out,rc_fv_camera,sizeof(rc_fv_camera));InterlockedIncrement64(&rc_fv_keeps);return out;}
    }
    return out;
}
/* field_stores (native_gate_field_stores = true, 2 Dec; needs region 'sim' and field_fill 'views'): a region store per view
 * point 2..N. X4 keeps one RegionManager store (U::Regions::RegionManager +0x60: per level of region_lodvalues.xml a pool
 * of (2n+1)^3 entries, one per cell of a window around the camera, made by 0xeea060) and generates region content only in
 * the window around that one camera (0xeea8a0: the camera's cluster is the holder +0x58, a new holder unloads the store,
 * 0xeeb530). With the region group that is view point 1's alone: players 2..N away from player 1 (60 km in Sol's belt,
 * render parity of 1 Dec) had no asteroid objects near them and drew fewer field instances. With this group the region
 * thread's pass (RegionManager::Run's call of 0xeea8a0 at 0xef325e) runs X4's generation again for a store of each further
 * latched view point, in slot order, region 'sim' answering for that view point (rc_rsim_view): its cluster the holder, its
 * position the window's centre. A store is X4's (0xeea060 on memory of ours, 0x100 bytes for its 0x90), made at the first
 * pass that needs it, unloaded (0xeeb530) when its view point goes and at the stop. What X4 does with its one store goes for
 * every store:
 *  - generation adds an entry with content to the manager's active list (+0xa0, 0xee7290 at 0xee7d46) and its reset takes
 *    it out (0xee5eb0): the render, the fill and the AI's region search see every store's cells;
 *  - a cell two stores hold is generated by the first that holds it: 0xeea8a0's call of 0xee7290 at 0xeeb350 goes through
 *    a stub that skips an entry without content while another store's entry of the same level, cell and holder has content
 *    (a table of the cells with content of every store, made before each pass and kept as entries get content), so no two
 *    objects stand where X4 makes one;
 *  - a big object's exclusion of the smaller levels' cells (0xeed4c0 from 0xee7290 at 0xee9029: X4's one store) goes to
 *    every store of the generating store's holder;
 *  - an object leaving its field returns its record to the store of its cluster that holds the cell (0xeed700 from 0xedc9a0
 *    at 0xedca2f: X4's store first, then the others);
 *  - a removed field leaves the extra stores' entries too (Run's call of 0xef2e90 at 0xef324a: 0xee66a0 per entry first).
 * Identical on every client: the latch, the passes and the stores' order are the simulation's. Cost: a store per further
 * view point (a few MB each) and its share of the region pass. Status field_stores=stores:N,passes,skips,returns,unloads,fail.
 * Not covered: AI mining's search (0x7884a0) and FindRegionObjectWithYieldInSector read X4's store and the active list as
 * they are; a hot joiner's extra stores start empty (the session's spawned objects are in its save, the records the
 * present clients consumed are not). */
#define RC_FS_RUN_CALL 62u        /* 0xef325e in RegionManager::Run: 0xeea8a0(manager+0x60) */
#define RC_FS_REMOVED_CALL 63u    /* 0xef324a: 0xef2e90(manager) */
#define RC_FS_GENERATE_CALL 64u   /* 0xeeb350 in 0xeea8a0: 0xee7290(entry, &centre, &list, sector, &regions, size, flag) */
#define RC_FS_EXCLUDE_CALL 65u    /* 0xee9029 in 0xee7290: 0xeed4c0(store, a, b, c, size, &position, d) */
#define RC_FS_RETURN_CALL 66u     /* 0xedca2f in 0xedc9a0: 0xeed700(store, field, object, cluster) */
#define RC_FS_STORE_NEW RCF_STORE_NEW
#define RC_FS_STORE_UNLOAD RCF_STORE_UNLOAD
#define RC_FS_ENTRY_FIELD_OUT RCF_ENTRY_FIELD_OUT
#define RC_FS_STORE_BYTES 0x1000u
#define RC_FS_ENTRY 0x920u
#define RC_FS_CELLS 65536u        /* the pass's table of cells with content (open addressing) */
typedef void (*rc_fs_store_fn)(void *);
typedef uint64_t (*rc_fs_generate_fn)(void *,void *,void *,void *,void *,uint32_t,unsigned char);
typedef void (*rc_fs_exclude_fn)(void *,void *,void *,void *,int32_t,float *,void *);
typedef char (*rc_fs_return_fn)(void *,void *,void *,void *);
typedef void (*rc_fs_field_out_fn)(void *,void *);
typedef struct {uint64_t holder;uint32_t level,x,y,z;int32_t owner;} rc_fs_cell_t;
static int rc_field_stores;
static unsigned char *rc_fs_store[VIEW_MAX];   /* [i]: view point i's store (1..VIEW_MAX-1) */
static void *rc_fs_owner[VIEW_MAX];            /* the view point a store holds content for, NULL when unloaded */
static rc_fs_cell_t *rc_fs_cells;
static int rc_fs_current;                      /* the store whose pass runs: 0 X4's, i view point i's (region thread) */
/* region_reader (native_gate_region_reader = true, 4 Dec; gate.region_camera('field_stores_reader')): the whole pass as ONE
 * reader of the component view caches. X4's generation (0xee7290) is called for every cell of every level of a store on
 * every pass, and for every region of the sector it registers as a view cache reader around one transform read
 * (g_ComponentViewCacheReaders 0x3d79110: with no other reader the registration takes the readers' lock, and the release
 * of the last reader calls SetEvent). In plain X4 that runs beside the simulation on the region thread and costs nobody
 * a frame; under the gate the pass is joined at the gate tick with every other reader parked, so every one of those
 * pairs was the first and the last reader: a lock and a kernel call per cell and region, 83 ms a pass with three players
 * in three sectors with fields (far-apart battle of 4 Dec, 42 ms a step, half the step rate). With the pass registered
 * once around all its stores those registrations only count up and down. Nothing the pass computes changes: the writer
 * the count holds off is the view caches' publish (0xef41e0, FrameTick), which comes after the gate tick's join anyway.
 * A client's own choice (native_gate_region_reader_test = {slot}: that client alone without it).
 * Writers keep their turn (4 Dec, after a live game of the first version split in the runtime IDs at a view point's sector
 * change, one cell zone found on one client and made again on the other): every writer of the view caches (the publish
 * 0xef41e0, the camera anchor 0x979dc0, 0x8e7c90, 0x8d5090, ShotCamera 0x10d7f60) takes the readers' lock 0x3d79118 FIRST
 * and then waits for the readers to go. With X4's own registrations a writer got in between two cells of a running pass;
 * held over the whole pass, the registration kept it out to the pass's end, so what the rest of the pass read (a zone
 * in the published view or not) hung on who came first at the pass's start. So before every cell's generation call and
 * between the stores the pass looks at that lock's owner: when a thread holds it, the registration is given up (the count
 * to 0, the event set: the writer goes) and taken again (through the lock, so after the writer), as X4's own next
 * registration would have. A writer waits one cell at most, as before; counted (reader:passes/yields). */
static int rc_fs_reader;
static int rc_fs_reader_held;                  /* region thread: the pass's registration is held */
static void (*rc_fs_reader_test)(int);         /* tests only: in place of the readers' count */
static int (*rc_fs_writer_test)(void);         /* tests only: a writer holds the readers' lock */
static volatile LONG64 rc_fs_reader_passes,rc_fs_reader_yields;
static void rc_fs_read(int enter) {
    rc_fs_reader_held=enter;
    if(rc_fs_reader_test) {rc_fs_reader_test(enter);return;}
    if(enter) ppar_readers_enter();else ppar_readers_leave();
}
static volatile LONG64 rc_fs_gave_way;   /* the pass's registration given up and taken again: what a pass read of the published caches is read again (quiet_cells) */
static void rc_fs_reader_yield(void) {
    if(!rc_fs_reader_held) return;
    if(rc_fs_writer_test?!rc_fs_writer_test():!((CRITICAL_SECTION *)(X4P(PPAR_READERS_LOCK)))->OwningThread) return;
    rc_fs_read(0);rc_fs_read(1);InterlockedIncrement64(&rc_fs_reader_yields);
    InterlockedIncrement64(&rc_fs_gave_way);
}
static volatile LONG64 rc_fs_made,rc_fs_passes,rc_fs_skips,rc_fs_returns,rc_fs_unloads,rc_fs_failed;
static void *(*rc_fs_new_test)(void *);        /* tests only: in place of 0xeea060 */
static rc_fs_store_fn rc_fs_unload_test,rc_fs_pass_test;       /* tests only: 0xeeb530, 0xeea8a0 */
static rc_fs_generate_fn rc_fs_generate_test;  /* tests only: 0xee7290 */
static rc_fs_exclude_fn rc_fs_exclude_test;    /* tests only: 0xeed4c0 */
static rc_fs_return_fn rc_fs_return_test;      /* tests only: 0xeed700 */
static rc_fs_field_out_fn rc_fs_field_out_test;/* tests only: 0xee66a0 */
static rc_fs_store_fn rc_fs_removed_test;      /* tests only: 0xef2e90 */
static unsigned char *rc_fs_global_store(void) {
    unsigned char *const manager=*(unsigned char *volatile *)(X4P(RC_FILL_MANAGER));return manager?manager+0x60:NULL;
}
/* The store of index s (0 X4's). */
static unsigned char *rc_fs_store_of(unsigned s) {return s?(s<VIEW_MAX?rc_fs_store[s]:NULL):rc_fs_global_store();}
static uint64_t rc_fs_holder(const unsigned char *store) {uint64_t h=0;if(store) memcpy(&h,store+0x58,8);return h;}
/* A store's levels (a tree: header the store, leftmost +0x20; a level's key float at +0x20, entries [+0x28, +0x30)). */
#define RC_FS_LEVELS(store,level) for(unsigned char *level=*(unsigned char **)((store)+0x20);level && level!=(store);level=rc_fill_next(level))
static uint64_t rc_fs_hash(uint64_t holder,uint32_t level,const int32_t *xyz) {
    uint64_t h=holder*0x9e3779b97f4a7c15ULL^((uint64_t)level<<32)^(uint32_t)xyz[0];
    h=(h^((uint64_t)(uint32_t)xyz[1]<<21)^((uint64_t)(uint32_t)xyz[2]<<42))*0xff51afd7ed558ccdULL;return h^(h>>29);
}
static rc_fs_cell_t *rc_fs_slot(uint64_t holder,uint32_t level,const int32_t *xyz,int add) {
    if(!rc_fs_cells || !holder) return NULL;
    for(uint64_t i=rc_fs_hash(holder,level,xyz)&(RC_FS_CELLS-1u),n=0;n<RC_FS_CELLS;i=(i+1u)&(RC_FS_CELLS-1u),n++) {
        rc_fs_cell_t *const c=rc_fs_cells+i;
        if(!c->holder) {if(!add) return NULL;c->holder=holder;c->level=level;c->x=(uint32_t)xyz[0];c->y=(uint32_t)xyz[1];c->z=(uint32_t)xyz[2];c->owner=-1;return c;}
        if(c->holder==holder && c->level==level && c->x==(uint32_t)xyz[0] && c->y==(uint32_t)xyz[1] && c->z==(uint32_t)xyz[2]) return c;
    }
    return NULL; /* full: no skip (counted by the caller's failure) */
}
/* Before a pass: every store's cells with content, the first store in order owns a cell. */
static void rc_fs_table(void) {
    if(!rc_fs_cells) rc_fs_cells=VirtualAlloc(NULL,sizeof(rc_fs_cell_t)*RC_FS_CELLS,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!rc_fs_cells) {InterlockedIncrement64(&rc_fs_failed);return;}
    memset(rc_fs_cells,0,sizeof(rc_fs_cell_t)*RC_FS_CELLS);
    for(unsigned s=0;s<VIEW_MAX;s++) {
        unsigned char *const store=rc_fs_store_of(s);const uint64_t holder=rc_fs_holder(store);
        if(!store || !holder || (s && !rc_fs_owner[s])) continue;
        RC_FS_LEVELS(store,level) {
            uint32_t key;memcpy(&key,level+0x20,4);
            unsigned char *const begin=*(unsigned char **)(level+0x28),*const end=*(unsigned char **)(level+0x30);
            for(unsigned char *e=begin;e && e<end;e+=RC_FS_ENTRY) {
                if(!*(void *volatile *)(e+0x8e0)) continue;
                rc_fs_cell_t *const c=rc_fs_slot(holder,key,(const int32_t *)e,1);
                if(c && c->owner<0) c->owner=(int32_t)s;
            }
        }
    }
}
#include "lockstep_quiet_cells.h"
static uint64_t rc_fs_generate(void *entry,void *centre,void *list,void *sector,void *regions,uint32_t size,unsigned char flag) {
    InterlockedIncrement64(&rc_stub_calls[RC_FS_GENERATE_CALL]);
    rc_fs_reader_yield();
    rc_fs_generate_fn native=rc_fs_generate_test?rc_fs_generate_test:(rc_fs_generate_fn)(void *)(X4P(rc_calls[RC_FS_GENERATE_CALL].target));
    if(!rc_field_stores || !rc_fs_cells || !entry) return native(entry,centre,list,sector,regions,size,flag);
    unsigned char *const e=entry;const uint64_t holder=rc_fs_cluster_id;uint64_t r=0;
    /* quiet_cells: an entry X4's call would leave as it is is not asked ('check': asked, and compared). First of all: the answer
     * of a quiet entry is 0 whoever holds its cell, and it needs the entry's first line alone (its zone lies 0x8e0 away). One
     * without a field has no content to note below; one with fields goes on as ever. */
    const int quiet=qc_mode==QC_SKIP && qc_generate(native,rc_fs_reader_held,entry,centre,list,sector,regions,size,flag,&r);
    if(quiet && !*(uint64_t *)(e+QC_E_COUNT)) return 0;
    if(!*(void *volatile *)(e+0x8e0)) {
        rc_fs_cell_t *const c=rc_fs_slot(holder,size,(const int32_t *)e,0);
        if(c && c->owner>=0 && c->owner!=rc_fs_current) {InterlockedIncrement64(&rc_fs_skips);return 0;}
    }
    if(quiet) {}
    else if(qc_mode==QC_SKIP) r=native(entry,centre,list,sector,regions,size,flag);
    else if(!qc_generate(native,rc_fs_reader_held,entry,centre,list,sector,regions,size,flag,&r)) r=native(entry,centre,list,sector,regions,size,flag);
    if(*(void *volatile *)(e+0x8e0)) {rc_fs_cell_t *const c=rc_fs_slot(holder,size,(const int32_t *)e,1);if(c && c->owner<0) c->owner=rc_fs_current;}
    return r;
}
static void rc_fs_exclude(void *store,void *a,void *b,void *c,int32_t size,float *position,void *d) {
    InterlockedIncrement64(&rc_stub_calls[RC_FS_EXCLUDE_CALL]);
    rc_fs_exclude_fn native=rc_fs_exclude_test?rc_fs_exclude_test:(rc_fs_exclude_fn)(void *)(X4P(rc_calls[RC_FS_EXCLUDE_CALL].target));
    if(!rc_field_stores || !rc_fs_cluster_id) {native(store,a,b,c,size,position,d);return;}
    for(unsigned s=0;s<VIEW_MAX;s++) { /* every store of the generating store's holder (X4's own only when it is that holder's) */
        unsigned char *const other=rc_fs_store_of(s);
        if(other && (!s || rc_fs_owner[s]) && rc_fs_holder(other)==rc_fs_cluster_id) native(other,a,b,c,size,position,d);
    }
}
/* The level a field's objects are generated in: its radii row's level, as 0xeed700 looks it up (0xeed780..0xeed792).
 * The level is an int32 (mov r15d, [row+0x10]), and so is a store level's key (0xeead5c: mov r13d, [level+0x20], then
 * cvtdq2ps; 0xeed7a6: cmp [level+0x20], r15d; jl). Read as floats until 5 Dec, both were denormals and every level
 * came out as 0: rc_fs_holds never found a cell, and a returned record always went by X4's order. */
static int32_t rc_fill_chunk(unsigned char *field) {
    const float value=((float (*)(void *))rc_fill_slot(field,0x20))(field);
    float *const *table=*(float *const *const *)(X4P(RC_FILL_RADII));
    const float *p=table[0];
    while(p!=table[1] && !(*p<=value)) p+=5;
    if(p==table[1]) p=table[1]-5;
    int32_t level;memcpy(&level,p+4,4);
    return level;
}
/* A store's entry of that level whose cell holds the position (its holder's axes, 0xeed700's test) has content. */
static int rc_fs_holds(unsigned char *store,int32_t chunk,const float *pos) {
    RC_FS_LEVELS(store,level) {
        int32_t key;memcpy(&key,level+0x20,4);
        if(key!=chunk) continue;
        const float step=(float)key*2000.0f,half=(float)key*1000.0f;
        unsigned char *const begin=*(unsigned char **)(level+0x28),*const end=*(unsigned char **)(level+0x30);
        for(unsigned char *e=begin;e && e<end;e+=RC_FS_ENTRY) {
            const int32_t *xyz=(const int32_t *)e;
            float d=fabsf(pos[0]-(float)xyz[0]*step);const float dy=fabsf(pos[1]-(float)xyz[1]*step),dz=fabsf(pos[2]-(float)xyz[2]*step);
            if(dy>d) d=dy;
            if(dz>d) d=dz;
            if(d<half) return *(void *volatile *)(e+0x8e0)!=NULL;
        }
    }
    return 0;
}
static char rc_fs_return(void *store,void *field,void *object,void *cluster) {
    InterlockedIncrement64(&rc_stub_calls[RC_FS_RETURN_CALL]);
    rc_fs_return_fn native=rc_fs_return_test?rc_fs_return_test:(rc_fs_return_fn)(void *)(X4P(rc_calls[RC_FS_RETURN_CALL].target));
    if(!rc_field_stores || !cluster) return native(store,field,object,cluster);
    uint64_t id=0;read_local((unsigned char *)cluster+8,&id,8);
    /* First the store whose cell with content holds the object (its record goes back where it came from: X4's store would
     * take it into an entry it holds without content, the record lost), then X4's order. */
    if(field && object && id) {
        __declspec(align(16)) float pos[16];rc_gtr(object,pos,rc_thread_time(),cluster);
        const int32_t chunk=rc_fill_chunk((unsigned char *)field);
        for(unsigned s=0;chunk>0 && s<VIEW_MAX;s++) {
            unsigned char *const holder=rc_fs_store_of(s);
            if(!holder || (s && !rc_fs_owner[s]) || rc_fs_holder(holder)!=id || !rc_fs_holds(holder,chunk,pos)) continue;
            const char r=native(holder,field,object,cluster);
            if(r) {if(s) InterlockedIncrement64(&rc_fs_returns);return r;}
            break;
        }
    }
    if(!id || rc_fs_holder(store)==id) {const char r=native(store,field,object,cluster);if(r) return r;}
    for(unsigned s=1;s<VIEW_MAX;s++) {
        unsigned char *const other=rc_fs_store[s];
        if(other && rc_fs_owner[s] && rc_fs_holder(other)==id && native(other,field,object,cluster)) {InterlockedIncrement64(&rc_fs_returns);return 1;}
    }
    return 0;
}
static void rc_fs_removed(void *manager) {
    InterlockedIncrement64(&rc_stub_calls[RC_FS_REMOVED_CALL]);
    rc_fs_store_fn native=rc_fs_removed_test?rc_fs_removed_test:(rc_fs_store_fn)(void *)(X4P(rc_calls[RC_FS_REMOVED_CALL].target));
    if(rc_field_stores && manager) {
        unsigned char *const m=manager;rc_fs_field_out_fn out=rc_fs_field_out_test?rc_fs_field_out_test:(rc_fs_field_out_fn)(void *)(X4P(RC_FS_ENTRY_FIELD_OUT));
        EnterCriticalSection((LPCRITICAL_SECTION)(m+0x30));
        void **const begin=*(void ***)(m+0x100),**const end=*(void ***)(m+0x108);
        for(void **f=begin;f && f<end;f++) for(unsigned s=1;s<VIEW_MAX;s++) {
            unsigned char *const store=rc_fs_store[s];if(!store) continue;
            RC_FS_LEVELS(store,level) {
                unsigned char *const b=*(unsigned char **)(level+0x28),*const e=*(unsigned char **)(level+0x30);
                for(unsigned char *x=b;x && x<e;x+=RC_FS_ENTRY) out(x,*f);
            }
        }
        LeaveCriticalSection((LPCRITICAL_SECTION)(m+0x30));
    }
    native(manager);
}
static volatile LONG64 rc_fs_abandoned;   /* stops after the world went: the extra stores left to X4's teardown */
static void rc_fs_unload(unsigned i) {
    rc_fs_store_fn unload=rc_fs_unload_test?rc_fs_unload_test:(rc_fs_store_fn)(void *)(X4P(RC_FS_STORE_UNLOAD));
    if(i && i<VIEW_MAX && rc_fs_store[i] && rc_fs_owner[i]) {unload(rc_fs_store[i]);rc_fs_owner[i]=NULL;InterlockedIncrement64(&rc_fs_unloads);}
}
static unsigned char *rc_fs_new(void) {
    unsigned char *const p=VirtualAlloc(NULL,RC_FS_STORE_BYTES,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!p) {InterlockedIncrement64(&rc_fs_failed);return NULL;}
    (rc_fs_new_test?rc_fs_new_test:(void *(*)(void *))(void *)(X4P(RC_FS_STORE_NEW)))(p);
    InterlockedIncrement64(&rc_fs_made);return p;
}
/* X4's store unload (0xeeb530: from the pass at a new holder) resets X4's own entries and then empties X4's active list
 * (store +0x40 = +0x48, the manager's +0xa0: the list the fill, the render pass 0xeeb650 and the AI's search walk). The
 * other stores' entries kept their zones but left the list, and the generation adds an entry to it only when the entry
 * gets its zone (0xee7d46), so they were never walked again: live 2 Dec run B (player 2 to the belt at tick 1000,
 * player 1 into the same cluster at 1005, X4's store unloaded) nothing of player 2's store was drawn or filled (164
 * cells a frame against 379 in run A, where player 2 moved second). After X4's pass every extra store's entry with a
 * zone that the list does not hold goes to its end, in store, level and pool order (identical on every client), under
 * the list's lock, X4's vector insert where it is full (status relisted=). An entry's own reset (0xee5eb0) takes it
 * out of the list itself. */
#define RC_FS_LISTED 16384u           /* the pointer set of one relist (twice the list's size at most) */
typedef void (*rc_fs_insert_fn)(void *,void *,void *);
static rc_fs_insert_fn rc_fs_insert_test; /* tests only: 0xb2a30 */
static volatile LONG64 rc_fs_relisted;
static int rc_fs_seen(void **set,void *p,int add) {
    for(uint64_t i=(((uint64_t)(uintptr_t)p>>4)*0x9e3779b97f4a7c15ULL>>40)&(RC_FS_LISTED-1u),n=0;n<RC_FS_LISTED;i=(i+1u)&(RC_FS_LISTED-1u),n++) {
        if(set[i]==p) return 1;
        if(!set[i]) {if(add) set[i]=p;return 0;}
    }
    return 0;
}
static void rc_fs_relist(void) {
    unsigned char *const g=rc_fs_global_store();if(!g) return;
    static void *set[RC_FS_LISTED];
    rc_fs_insert_fn insert=rc_fs_insert_test?rc_fs_insert_test:(rc_fs_insert_fn)(void *)(X4P(RCF_VECTOR_INSERT));
    EnterCriticalSection((LPCRITICAL_SECTION)(g+0x68));
    void **const begin=*(void ***)(g+0x40),**const end=*(void ***)(g+0x48);
    size_t count=begin && end>begin?(size_t)(end-begin):0;
    if(count*2u>RC_FS_LISTED) {LeaveCriticalSection((LPCRITICAL_SECTION)(g+0x68));InterlockedIncrement64(&rc_fs_failed);return;}
    memset(set,0,sizeof(set));
    for(size_t i=0;i<count;i++) rc_fs_seen(set,begin[i],1);
    for(unsigned s=1;s<VIEW_MAX;s++) {
        unsigned char *const store=rc_fs_store[s];if(!store || !rc_fs_owner[s]) continue;
        RC_FS_LEVELS(store,level) {
            unsigned char *const b=*(unsigned char **)(level+0x28),*const e=*(unsigned char **)(level+0x30);
            for(unsigned char *x=b;x && x<e;x+=RC_FS_ENTRY) {
                if(!*(void *volatile *)(x+0x8e0) || rc_fs_seen(set,x,0)) continue;
                if((count+1u)*2u>RC_FS_LISTED) {InterlockedIncrement64(&rc_fs_failed);LeaveCriticalSection((LPCRITICAL_SECTION)(g+0x68));return;}
                void **const at=*(void ***)(g+0x48),**const cap=*(void ***)(g+0x50);
                if(at && at!=cap) {*at=x;*(void ***)(g+0x48)=at+1;}
                else {void *value=x;insert(g+0x40,at,&value);}
                rc_fs_seen(set,x,1);++count;InterlockedIncrement64(&rc_fs_relisted);
            }
        }
    }
    LeaveCriticalSection((LPCRITICAL_SECTION)(g+0x68));
}
/* RegionManager::Run's pass of X4's store, then one of each further latched view point's (region thread, MoveWorker parked). */
static void rc_fs_pass(void *store) {
    InterlockedIncrement64(&rc_stub_calls[RC_FS_RUN_CALL]);
    rc_fs_store_fn native=rc_fs_pass_test?rc_fs_pass_test:(rc_fs_store_fn)(void *)(X4P(rc_calls[RC_FS_RUN_CALL].target));
    rc_fs_current=0;rc_fs_cluster_id=0;
    qc_new_pass();
    if(!rc_field_stores || !rc_rsim || !rc_standin(rc_manager_camera())) {native(store);return;}
    const int reader=rc_fs_reader;
    if(reader) rc_fs_read(1);
    rc_fs_table();
    native(store);
    rc_fs_relist();
    for(unsigned i=1;i<VIEW_MAX;i++) {
        void *const p=rc_view_point(i);
        rc_fs_reader_yield();
        if(!p) {rc_fs_unload(i);continue;}
        if(!rc_fs_store[i] && !(rc_fs_store[i]=rc_fs_new())) continue;
        rc_fs_owner[i]=p;rc_fs_current=(int)i;rc_fs_cluster_id=0;rc_rsim_view=p;
        qc_new_pass();
        native(rc_fs_store[i]);
        rc_rsim_view=NULL;rc_fs_current=0;InterlockedIncrement64(&rc_fs_passes);
    }
    rc_fs_cluster_id=0;
    if(reader) {rc_fs_read(0);InterlockedIncrement64(&rc_fs_reader_passes);}
}
/* At the stop (passes idle): every extra store unloaded, its entries out of the active list. */
static void rc_fs_unload_all(void) {for(unsigned i=1;i<VIEW_MAX;i++) rc_fs_unload(i);}
/* The stop's end of the field stores. Once the world went (Exit to main menu) X4 frees its stores with the world, and its
 * unload (0xeeb530) of an extra store resets entries whose zones went with it: X4's own fatal check ends the process (5 Dec,
 * 'leave': from this stop on the main thread, 0xeeb530 > 0xee5eb0 > 0x85e170 > CrashRpt's exception 0xcce17002, X4 gone
 * with code 574 a few seconds later, every run). The extra stores stay as they are then (status abandoned=). */
static void rc_fs_stop(void) {
    if(!rc_world_gone()) rc_fs_unload_all();
    else InterlockedIncrement64(&rc_fs_abandoned);
    rc_field_stores=0;rc_fs_reader=0;
}
#include "lockstep_view_scenes.h"
static int rc_install_group(unsigned g) {
    for(unsigned i=0;i<RC_SITES;i++) if(rc_sites[i].group==g) {
        if(rc_site_ours(i)==2) {
            unsigned char original[7],code[7];rc_site_original(i,original);
            if(!rc_site_thunk_form(i,code) || !view_cas_bytes(rc_sites[i].rva,original,code,7)) return 0;
        }
        else if(!rc_cas4(rc_sites[i].rva+3,rc_disp_to(rc_sites[i].rva,X4P(rc_site_target(i))),rc_disp_to(rc_sites[i].rva,rc_slot(i)))) return 0;
        rc_site_done[i]=1;
    }
    for(unsigned i=0;i<RC_CALLS;i++) if(rc_calls[i].group==g) {
        if(!rc_cas4(rc_calls[i].rva+1,rc_rel_to(rc_calls[i].rva,X4P(rc_calls[i].target)),rc_rel_to(rc_calls[i].rva,rc_stub(i)))) return 0;
        rc_call_done[i]=1;
    }
    for(unsigned i=0;i<RC_JUMPS;i++) if(rc_jumps[i].group==g) {
        unsigned char code[7];
        if(!rc_jump_form(i,code) || !view_cas_bytes(rc_jumps[i].rva,RC_JUMP_ORIGINAL(i),code,7)) return 0;
        rc_jump_done[i]=1;
    }
    if(g==RC_VIEW_SCENES && !vsc_install()) return 0;
    if(g==RC_EFFECTS) rc_effect_give_back(); /* the site reads the stand-in from here on */
    rc_installed_groups|=1u<<g;rc_patched=1;return 1;
}
/* Restore every site and call still ours; 1 when none is left patched. */
static int rc_remove_patches(void) {
    int all=1;
    for(unsigned i=0;i<RC_SITES;i++) if(rc_site_done[i]) {
        int state=rc_site_state(i);unsigned char original[7],code[7];
        if(state==1 && rc_cas4(rc_sites[i].rva+3,rc_disp_to(rc_sites[i].rva,rc_slot(i)),rc_disp_to(rc_sites[i].rva,X4P(rc_site_target(i))))) rc_site_done[i]=0;
        else if(state==2 && (rc_site_original(i,original),rc_site_thunk_form(i,code)) && view_cas_bytes(rc_sites[i].rva,code,original,7)) rc_site_done[i]=0;
        else if(state==0) rc_site_done[i]=0;
        else all=0;
    }
    for(unsigned i=0;i<RC_CALLS;i++) if(rc_call_done[i]) {
        int state=rc_call_state(i);
        if(state==1 && rc_cas4(rc_calls[i].rva+1,rc_rel_to(rc_calls[i].rva,rc_stub(i)),rc_rel_to(rc_calls[i].rva,X4P(rc_calls[i].target)))) rc_call_done[i]=0;
        else if(state==0) rc_call_done[i]=0;
        else all=0;
    }
    for(unsigned i=0;i<RC_JUMPS;i++) if(rc_jump_done[i]) {
        int state=rc_jump_state(i);unsigned char code[7];
        if(state==1 && rc_jump_form(i,code) && view_cas_bytes(rc_jumps[i].rva,code,RC_JUMP_ORIGINAL(i),7)) rc_jump_done[i]=0;
        else if(state==0) rc_jump_done[i]=0;
        else all=0;
    }
    if(!vsc_remove()) all=0;
    if(all) rc_installed_groups=0;
    return all;
}
static unsigned char *rc_alloc_near(unsigned size,DWORD protect) {
    uintptr_t at=(uintptr_t)(X4P(rc_sites[0].rva))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            uintptr_t candidate=sign<0?at-distance:at+distance;
            unsigned char *p=VirtualAlloc((void*)candidate,size,MEM_RESERVE|MEM_COMMIT,protect);
            if(!p) continue;
            int fits=1;
            for(unsigned i=0;fits && i<RC_SITES;i++) fits=rc_reach((intptr_t)p-(intptr_t)(X4P(rc_sites[i].rva)+7)) &&
                rc_reach((intptr_t)(p+size)-(intptr_t)(X4P(rc_sites[i].rva)+7));
            for(unsigned i=0;fits && i<RC_CALLS;i++) fits=rc_reach((intptr_t)p-(intptr_t)(X4P(rc_calls[i].rva)+5)) &&
                rc_reach((intptr_t)(p+size)-(intptr_t)(X4P(rc_calls[i].rva)+5));
            for(unsigned i=0;fits && i<RC_JUMPS;i++) fits=rc_reach((intptr_t)p-(intptr_t)(X4P(rc_jumps[i].rva)+5)) &&
                rc_reach((intptr_t)(p+size)-(intptr_t)(X4P(rc_jumps[i].rva)+5));
            if(fits) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
/* The replacement behind stub i (call i of rc_calls). */
static void *rc_stub_target(unsigned i) {
    void *const targets[RC_CALLS]={(void*)rc_camera_zone,(void*)rc_camera_sector,(void*)rc_active_camera,(void*)rc_effect_creator,
                                   (void*)rc_controllable_a,(void*)rc_controllable_b,(void*)rc_scene_sector6,(void*)rc_scene_zone7,
                                   (void*)rc_scene_active8,(void*)rc_scene_sector9,(void*)rc_scene_sector10,(void*)rc_context_events,
                                   (void*)rc_zone_test,(void*)rc_lane_camera,(void*)rc_activate_pass,(void*)rc_activate_update_a,
                                   (void*)rc_activate_update_b,(void*)rc_collect,(void*)rc_shape_update,(void*)rc_shape_interval,
                                   (void*)rc_xs_external,(void*)rc_xs_distance,(void*)rc_probe_crystal,
                                   (void*)rc_probe_walk1,(void*)rc_probe_walk2,(void*)rc_probe_walk3,(void*)rc_probe_walk4,(void*)rc_probe_walk5,
                                   (void*)rc_probe_walk6,(void*)rc_probe_walk7,(void*)rc_probe_walk8,(void*)rc_probe_walk9,
                                   (void*)rc_probe_booster_a,(void*)rc_probe_booster_b,(void*)rc_probe_zone921,(void*)rc_xs_target,
                                   (void*)rc_hw_offset,(void*)rc_hw_set_move,(void*)rc_hw_set_frame,(void*)rc_sound_float,(void*)rc_sound_choice,
                                   (void*)vsc_step,(void*)rc_fill_area,(void*)rc_fill_render_refresh,
                                   (void*)tq_sim,(void*)tq_check,(void*)tq_late,(void*)tp_relative_a,(void*)tp_relative_b,(void*)tp_relative_c,
                                   (void*)tp_place_a,(void*)tp_place_b,(void*)tp_filter_call,(void*)tp_draw,(void*)vsc_anchor_call,
                                   (void*)tq_arrive,(void*)rc_effect_camera,(void*)rc_rsim_sector,(void*)rc_rsim_cluster,(void*)rc_rsim_position,
                                   (void*)rc_fv_offset,(void*)rc_fv_gtr,(void*)rc_fs_pass,(void*)rc_fs_removed,(void*)rc_fs_generate,
                                   (void*)rc_fs_exclude,(void*)rc_fs_return,(void*)rc_ev_entry,(void*)fsc_density,(void*)tk_distance};
    return i<RC_CALLS?targets[i]:NULL;
}
/* Bytes before the stub's jump: the call's move, if any. */
static unsigned rc_stub_move(unsigned i) {return i<RC_CALLS && rc_calls[i].move[0]?rc_calls[i].move[3]?6u:3u:0u;}
static int rc_write_stubs(void) {
    DWORD old;if(!VirtualProtect(rc_stubs,RC_STUB_SIZE,PAGE_READWRITE,&old)) return 0;
    for(unsigned i=0;i<RC_CALLS;i++) {
        static const unsigned char jump[6]={0xff,0x25,0,0,0,0};unsigned at=rc_stub_move(i);
        void *target=rc_stub_target(i);memcpy(rc_stub(i),rc_calls[i].move,at);memcpy(rc_stub(i)+at,jump,6);memcpy(rc_stub(i)+at+6,&target,8);
    }
    for(unsigned i=0;i<RC_SITES;i++) if(rc_sites[i].object) {
        unsigned char *code=rc_thunk(i);memset(code,0xcc,RC_THUNK_SIZE);
        if(!rc_thunk_bytes(i,code)) {VirtualProtect(rc_stubs,RC_STUB_SIZE,old,&old);return 0;}
    }
    for(unsigned i=0;i<RC_JUMPS;i++) {memset(rc_jump_stub(i),0xcc,0x80);rc_jump_stub_bytes(i,rc_jump_stub(i),X4P(rc_jumps[i].resume));}
    DWORD ignored;int ok=VirtualProtect(rc_stubs,RC_STUB_SIZE,PAGE_EXECUTE_READ,&ignored)!=0;
    FlushInstructionCache(GetCurrentProcess(),rc_stubs,RC_STUB_SIZE);return ok;
}
/* The unwind entries of the stubs that call (lockstep_unwind.h): the policy thunks (called by the site: rax..r11 and the
 * flags pushed, 0x88 below), the jump thunks (in their function's frame: sub rsp,0x20 or 0x30 first; the traffic rows'
 * early one moves nothing; the traffic pass hook and the view scenes' FPC frame stubs only jump). */
static int rc_unwind(void) {
    static const unwind_op_t policy_ops[9]={UNWIND_PUSH(1,UW_RAX),UNWIND_PUSH(2,UW_RCX),UNWIND_PUSH(3,UW_RDX),UNWIND_PUSH(5,UW_R8),UNWIND_PUSH(7,UW_R9),
                                       UNWIND_PUSH(9,UW_R10),UNWIND_PUSH(11,UW_R11),UNWIND_ALLOC(12,8),UNWIND_ALLOC(19,0x88)};
    static const unwind_op_t low20[1]={UNWIND_ALLOC(4,0x20)},low30[1]={UNWIND_ALLOC(4,0x30)},low40[1]={UNWIND_ALLOC(4,0x40)};
    for(unsigned i=0;i<RC_SITES;i++) if(rc_sites[i].object && !unwind_stub_add("region_camera thunk",rc_thunk(i),RC_THUNK_SIZE,0,policy_ops,9)) return 0;
    for(unsigned i=0;i<RC_JUMPS;i++) {
        const unsigned rva=rc_jumps[i].rva;
        if(rva==TP_HOOK_SITE || rc_jumps[i].group==RC_VIEW_SCENES) continue;   /* only jumps: no call returns into them */
        const int highway=rva==0xeb0a2cu || rva==0xeb0f19u || rva==0xeb1092u;
        if(!unwind_stub_add(rva==TQ_EARLY_SITE?"traffic_rows early":"region_camera jump",rc_jump_stub(i),0x80,rva,
                            rva==TQ_EARLY_SITE?NULL:highway || rva==RCF_ZONE_REMOVED_SITE?low30:rva==RCF_ZONE_SECTOR_SITE?low40:low20,
                            rva==TQ_EARLY_SITE?0u:1u)) return 0;
    }
    return 1;
}
static int rc_stubs_owned(void) {
    for(unsigned i=0;i<RC_CALLS;i++) {
        unsigned at=rc_stub_move(i);void *t=NULL;
        if(memcmp(rc_stub(i),rc_calls[i].move,at) || !read_local(rc_stub(i)+at+6,&t,8) || t!=rc_stub_target(i) ||
           rc_stub(i)[at]!=0xff || rc_stub(i)[at+1]!=0x25) return 0;
    }
    for(unsigned i=0;i<RC_SITES;i++) if(rc_sites[i].object) {
        unsigned char expected[RC_THUNK_SIZE];unsigned n=rc_thunk_bytes(i,expected);
        if(!n || memcmp(rc_thunk(i),expected,n)) return 0;
    }
    for(unsigned i=0;i<RC_JUMPS;i++) {
        unsigned char expected[0x80];unsigned n=rc_jump_stub_bytes(i,expected,X4P(rc_jumps[i].resume));
        if(memcmp(rc_jump_stub(i),expected,n)) return 0;
    }
    return 1;
}
/* Before the first admitted frame, on the MoveWorker: check one group and its
 * prerequisites, allocate the pages; the sites follow at the first rc_frame. */
static int rc_arm(int group) {
    if(group<0 || group>=RC_GROUPS) return 0;
    if(rc_armed_groups&(1u<<group)) return stats.active!=0; /* Identical rerun after a loading-UI reload. */
    if(!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId()!=ui_thread) return 0;
    if(!view_installed || !mt_installed || (group==RC_REGION && mt_region.mode!=MT_SYNC) || (group==RC_TRAFFIC && mt_traffic.mode!=MT_SYNC) ||
       (group==RC_POLICY && !(rc_armed_groups&((1u<<RC_TRAFFIC)|(1u<<RC_HIGHWAY)))) ||
       (group==RC_VIEW_SCENES && !(rc_armed_groups&(1u<<RC_SCENES))) ||
       (group==RC_FIELD_FILL && !(rc_armed_groups&(1u<<RC_FIELDS))) ||
       (group==RC_FIELD_STORES && (!(rc_armed_groups&(1u<<RC_REGION)) || !rc_rsim || !(rc_armed_groups&(1u<<RC_FIELD_FILL)) || !rc_fill_views)) ||
       (group==RC_REGION_SIM && (!(rc_armed_groups&(1u<<RC_REGION)) || !rc_rsim)) ||
       (group==RC_EFFECT_VIEWS && (!(rc_armed_groups&(1u<<RC_REGION)) || !rc_rsim)) ||
       (group==RC_TRAFFIC_PASS && !(rc_armed_groups&(1u<<RC_TRAFFIC_ROWS)))) {rc_stage="needs";return 0;}
    if(GetModuleHandleW(L"x4lan_fixedtick_64.dll")) {rc_stage="foreign_module";return 0;}
    for(unsigned i=0;i<RC_SITES;i++) if(rc_sites[i].group==group && rc_site_state(i)!=0) {rc_stage="site";return 0;}
    for(unsigned i=0;i<RC_CALLS;i++) if(rc_calls[i].group==group && rc_call_state(i)!=0) {rc_stage="site";return 0;}
    for(unsigned i=0;i<RC_JUMPS;i++) if(rc_jumps[i].group==group && rc_jump_state(i)!=0) {rc_stage="site";return 0;}
    if(!rc_pins_ok(1u<<group)) {rc_stage="pins";return 0;}
    if(group==RC_VIEW_SCENES && !vsc_slots_native()) {rc_stage="site";return 0;}
    if(!rc_page) rc_page=rc_alloc_near(RC_PAGE_SIZE,PAGE_READWRITE);
    if(!rc_stubs) rc_stubs=rc_alloc_near(RC_STUB_SIZE,PAGE_EXECUTE_READ);
    if(!rc_page || !rc_stubs) {rc_stage="page";return 0;}
    if(!rc_armed_groups) {
        memset(rc_page,0,RC_PAGE_SIZE);
        rc_policy=0;rc_page_slots();
        if(!rc_write_stubs()) {rc_stage="stubs";return 0;}
        if(!rc_unwind()) {rc_stage="unwind";return 0;}
        rc_next=0;rc_updates=rc_native_frames=rc_viewpoint_id=rc_viewpoint_key=rc_install_tick=rc_install_waits=0;rc_tick=UINT64_MAX;rc_failures=0;rc_restored=0;
        rc_view_zone=rc_view_sector=NULL;for(unsigned i=0;i<RC_CALLS;i++) rc_stub_calls[i]=0;rc_installed_groups=0;rc_effect_rows=0;
        rc_next2=0;rc_vp2_zone=rc_vp2_sector=NULL;rc_vp2_id=rc_vp2_key=rc_vp2_updates=0;rc_context_skipped=0;
        rc_view_sector58=rc_vp2_cluster=NULL;rc_picks=rc_picks_two=rc_hw_others_set=rc_hw_others_asked=0;rc_pick_rows=0;rc_pick_rows_ticks=0;rc_pick_rows_from=0;
        for(unsigned i=0;i<RC_SITES;i++) rc_site_picks[i]=0;
        InterlockedExchange(&rc_shape_count,-1);rc_shape_aligned=rc_shape_unmapped=rc_shape_near=rc_shape_far=rc_shape_native=0;
        rc_mining_calls=rc_mining_near_count=rc_mining_foreign=rc_xs_near=rc_xs_far=rc_xs_targets=rc_probe_crystal_far=0;rc_stop=RC_STOP_REASON;
        memset((void *)rc_probe_counts,0,sizeof(rc_probe_counts));memset(rc_jump_done,0,sizeof(rc_jump_done));
        rc_hw_rows=0;rc_hw_from=rc_hw_to=0;rc_hw_speed_keyed=rc_hw_speed_unmapped=0;
        rc_uncovered_ticks=0;rc_uncovered_now=0;rc_shape_unkeyed=0;rc_sound_seeds=0;
        rc_fill_view=0;rc_fill_frames=rc_fill_cells=rc_fill_nodes=rc_fill_spawned=0;tq_reset();tp_reset();tk_reset();
        rc_rsim=0;rc_rsim_view=NULL;rc_rsim_object=NULL;rc_rsim_parents=rc_rsim_moved=rc_rsim_effects=0;rc_rsim_max=0;rc_rsim_zone_calls=rc_rsim_zones=0;
        rc_effect_views=0;rc_ev_calls=rc_ev_moved=0;
        rc_fill_views=0;rc_fill_points=0;rc_fv_keeps=rc_fv_highways=rc_fv_foreign=0;rc_fv_highway=0;rc_fv_thread=0;
        fsc_reset();qc_reset();
        rc_field_stores=0;rc_fs_reader=0;rc_fs_reader_held=0;rc_fs_reader_passes=rc_fs_reader_yields=0;rc_fs_current=0;rc_fs_cluster_id=0;rc_fs_made=rc_fs_passes=rc_fs_skips=rc_fs_returns=rc_fs_unloads=rc_fs_failed=rc_fs_relisted=0;
        rc_standins_max=2u;rc_standins_armed=0;rc_more=0;memset(rc_k_next,0,sizeof(rc_k_next));
        for(unsigned i=0;i<VIEW_MAX;i++) rc_vp_sector[i]=NULL;
    }
    if(group==RC_SHAPE_REFRESH) memset((void *)rc_shape_keys,0,sizeof(rc_shape_keys));
    if(group==RC_POLICY) rc_policy=1;
    if(group==RC_FIELD_STORES) rc_field_stores=1;
    if(group==RC_EFFECT_VIEWS) rc_effect_views=1;
    if(group==RC_VIEW_SCENES) {vsc_armed=1;view_before_refresh=vsc_before_refresh;view_refresh_hold=vsc_refresh_hold;}
    if(!rc_installed) {InterlockedExchange(&rc_gone,0);rc_universe=NULL;}   /* a new session's world */
    if(group==RC_EFFECTS && !rc_effect_hold()) {rc_stage="settings";return 0;} /* before the session's load */
    rc_armed_groups|=1u<<group;rc_mode=RC_VIEW;rc_installed=1;rc_stage="armed";return 1;
}
/* native_gate_viewpoint_standins: how many view points the policy answers for (2..VIEW_MAX), before the first frame. */
static int rc_standins_arm(unsigned n) {
    if(rc_standins_armed) return rc_standins_max==n; /* identical re-arm after the post-load UI reload */
    if(n<2u || n>VIEW_MAX || !rc_policy || !rc_installed || stats.issued || GetCurrentThreadId()!=ui_thread) return 0;
    rc_standins_max=n;rc_standins_armed=1;return 1;
}
/* Slot 6 of every admitted frame, after the view points latch: the stand-in
 * for the next region and traffic passes and the next frame's simulation. */
static int rc_join_install(uint64_t tick);
static int rc_frame_body(uint64_t tick,int full);
static int rc_frame(uint64_t tick) {
    if(!rc_installed || !stats.active || GetCurrentThreadId()!=ui_thread || tick!=stats.issued) return rc_fail("frame_guard");
    return rc_frame_body(tick,1);
}
/* The stand-ins of this tick from the latched view points. full 0 (lockstep_join_passes.h: a joiner's admission, the main
 * thread with the MoveWorker parked): the cameras, their sectors and the uncovered count only, without the view scenes, the
 * shape latch and the field fill, which belong to a frame. */
static int rc_frame_body(uint64_t tick,int full) {
    void *viewpoint=NULL;uint64_t id=0;
    if(view_latched && view_count) {
        viewpoint=view_points[0];
        if(!read_local((unsigned char*)viewpoint+8,&id,8) || id!=view_ids[0]) {viewpoint=NULL;id=0;}
    }
    if(viewpoint && rc_world_gone()) {viewpoint=NULL;id=0;}   /* the world went: no stand-in latched */
    if(viewpoint && !rc_universe) rc_universe=*(void *volatile *)(X4P(RC_UNIVERSE));   /* the world the stand-ins are of */
    if(!viewpoint) {
        unsigned char *universe=*(unsigned char*volatile*)(X4P(RC_UNIVERSE));void *player=NULL,*camera=NULL;
        if(universe) {read_local(universe+0x230,&player,8);read_local(universe+0x3d0,&camera,8);}
        InterlockedExchangePointer(rc_manager_camera(),NULL);
        InterlockedExchangePointer(rc_shadow_player(),player);InterlockedExchangePointer(rc_shadow_camera(),camera);
        ++rc_native_frames;
    } else {
        unsigned char *camera=rc_page+RC_CAMERAS+rc_next*RC_CAMERA_SIZE;
        rc_view_zone=rc_ancestor(viewpoint,0x6d);rc_view_sector=rc_ancestor(viewpoint,0xf);rc_view_sector58=rc_ancestor(viewpoint,0x58);
        rc_write_camera(camera,viewpoint);MemoryBarrier();
        InterlockedExchangePointer(rc_shadow_player(),viewpoint);InterlockedExchangePointer(rc_shadow_camera(),camera);
        InterlockedExchangePointer(rc_manager_camera(),camera);rc_next^=1;
    }
    if(full && vsc_armed && viewpoint && !vsc_frame(tick)) return rc_fail("view_scenes");
    /* Viewpoint 2 for the scene choice: the first view point in slot order in another sector, else the second. */
    void *viewpoint2=NULL;uint64_t id2=0;
    if(viewpoint && view_count>=2) {
        unsigned chosen=1;
        for(unsigned i=1;i<view_count && i<VIEW_MAX;i++) {
            void *p=view_points[i];uint64_t pid=0;
            if(!p || !read_local((unsigned char*)p+8,&pid,8) || pid!=view_ids[i]) continue;
            void *sector=rc_ancestor(p,0x58);
            if(sector && sector!=rc_view_sector58) {chosen=i;break;}
        }
        viewpoint2=view_points[chosen];
        if(!viewpoint2 || !read_local((unsigned char*)viewpoint2+8,&id2,8) || id2!=view_ids[chosen]) {viewpoint2=NULL;id2=0;}
    }
    if(!viewpoint2) {
        InterlockedExchangePointer(rc_manager2_camera(),NULL);rc_vp2_zone=rc_vp2_sector=rc_vp2_cluster=NULL;
        InterlockedExchangePointer((void *volatile *)(rc_page+RC_SHADOW2+0x230),*rc_shadow_player());
        InterlockedExchangePointer((void *volatile *)(rc_page+RC_SHADOW2+0x3d0),*rc_shadow_camera());
    } else {
        unsigned char *camera2=rc_page+RC_CAMERAS2+rc_next2*RC_CAMERA_SIZE;
        rc_vp2_zone=rc_ancestor(viewpoint2,0x6d);rc_vp2_sector=rc_ancestor(viewpoint2,0x58);rc_vp2_cluster=rc_ancestor(viewpoint2,0xf);
        rc_write_camera(camera2,viewpoint2);MemoryBarrier();
        InterlockedExchangePointer((void *volatile *)(rc_page+RC_SHADOW2+0x230),viewpoint2);
        InterlockedExchangePointer((void *volatile *)(rc_page+RC_SHADOW2+0x3d0),camera2);
        InterlockedExchangePointer(rc_manager2_camera(),camera2);rc_next2^=1;++rc_vp2_updates;
    }
    unsigned klass2;rc_vp2_key=id2?world_identity_key(id2,&klass2):0;rc_vp2_id=id2;
    /* Stand-ins 2..7: the first view point of each further sector, while view point 2 is in a sector of its own. */
    unsigned more=0;
    if(rc_standins_max>2u && viewpoint2 && rc_vp2_sector && rc_vp2_sector!=rc_view_sector58) {
        for(unsigned i=1;i<view_count && i<VIEW_MAX && 2u+more<rc_standins_max;i++) {
            void *p=view_points[i];uint64_t pid=0;
            if(!p || !read_local((unsigned char*)p+8,&pid,8) || pid!=view_ids[i]) continue;
            void *sector=rc_ancestor(p,0x58);int seen=!sector || sector==rc_view_sector58 || sector==rc_vp2_sector;
            for(unsigned k=2;!seen && k<2u+more;k++) seen=rc_k_sector[k]==sector;
            if(seen) continue;
            const unsigned k=2u+more;unsigned char *camera=rc_page+rc_k_cameras[k]+rc_k_next[k]*RC_CAMERA_SIZE;
            rc_k_zone[k]=rc_ancestor(p,0x6d);rc_k_sector[k]=sector;rc_k_cluster[k]=rc_ancestor(p,0xf);
            rc_write_camera(camera,p);MemoryBarrier();
            InterlockedExchangePointer((void *volatile *)(rc_page+rc_k_shadow[k]+0x230),p);
            InterlockedExchangePointer((void *volatile *)(rc_page+rc_k_shadow[k]+0x3d0),camera);
            InterlockedExchangePointer(rc_k_manager_camera(k),camera);rc_k_next[k]^=1;++more;
        }
    }
    InterlockedExchange(&rc_more,(LONG)more);
    for(unsigned k=2u+more;k<VIEW_MAX;k++) { /* unused: no camera, the shadow as view point 1's */
        InterlockedExchangePointer(rc_k_manager_camera(k),NULL);rc_k_sector[k]=rc_k_cluster[k]=rc_k_zone[k]=NULL;
        InterlockedExchangePointer((void *volatile *)(rc_page+rc_k_shadow[k]+0x230),*rc_shadow_player());
        InterlockedExchangePointer((void *volatile *)(rc_page+rc_k_shadow[k]+0x3d0),*rc_shadow_camera());
    }
    /* Every latched view point's sector, for the effect camera's nearest view point (rc_effect_nearest). */
    for(unsigned i=0;i<VIEW_MAX;i++) {
        void *p=viewpoint && i<view_count?view_points[i]:NULL;uint64_t pid=0;
        rc_vp_sector[i]=p && read_local((unsigned char*)p+8,&pid,8) && pid==view_ids[i]?rc_ancestor(p,0x58):NULL;
    }
    /* View points neither stand-in answers for: no scene, no traffic, no highway parameter near them. */
    rc_uncovered_now=0;
    for(unsigned i=1;viewpoint && i<view_count && i<VIEW_MAX;i++) {
        void *p=view_points[i];uint64_t pid=0;
        if(!p || !read_local((unsigned char*)p+8,&pid,8) || pid!=view_ids[i]) continue;
        void *sector=rc_ancestor(p,0x58);
        int covered=!sector || sector==rc_view_sector58 || sector==rc_vp2_sector;
        for(unsigned k=2;!covered && k<2u+(unsigned)rc_more;k++) covered=rc_k_sector[k]==sector;
        if(!covered) ++rc_uncovered_now;
    }
    if(rc_uncovered_now) ++rc_uncovered_ticks;
    if(full) rc_shape_latch();
    if(full && rc_fill_view && viewpoint && (rc_installed_groups&(1u<<RC_FIELD_FILL)) && !rc_fill_frame(viewpoint,tick)) return rc_fail("field_fill_entries");
    unsigned klass;rc_viewpoint_key=id?world_identity_key(id,&klass):0;
    rc_viewpoint_id=id;rc_tick=tick;++rc_updates;
    return 1;
}
/* Groups whose sites read no stand-in and run in no pass (sound_rng's two calls): written at the first join point
 * that finds the MoveWorker parked, also before any stand-in, i.e. the gate tick before the first admitted frame. */
#define RC_EARLY_GROUPS (1u<<RC_SOUND)
static uint64_t rc_early_tick=UINT64_MAX,rc_early_waits;
/* Gate tick, main thread, right after mt_join: the sites of every armed group,
 * once an admitted frame has set the stand-in, while the MoveWorker is parked
 * and no armed group's pass runs; otherwise again at the next gate tick. The
 * early groups go in at the first such tick with the MoveWorker parked. */
static int rc_join_point(uint64_t tick) {
    unsigned pending=rc_armed_groups&~rc_installed_groups;
    if(!rc_installed || !pending) return 1;
    if(pending&RC_EARLY_GROUPS) {
        if(!mt_worker_parked()) ++rc_early_waits;
        else {
            for(unsigned g=0;g<RC_GROUPS;g++)
                if((pending&RC_EARLY_GROUPS&(1u<<g)) && !rc_install_group(g)) {rc_remove_patches();return rc_fail("cas");}
            rc_early_tick=tick;pending&=~RC_EARLY_GROUPS;
            if(!pending) {rc_install_tick=tick;rc_stage="installed";}
        }
    }
    if(!pending || !rc_updates) return 1;
    if(!mt_worker_parked() || !rc_passes_idle()) {
        if(++rc_install_waits>=RC_INSTALL_WAITS) return rc_fail("busy");
        return 1;
    }
    for(unsigned g=0;g<RC_GROUPS;g++) if((pending&(1u<<g)) && !rc_install_group(g)) {rc_remove_patches();return rc_fail("cas");}
    rc_install_tick=tick;rc_stage="installed";return 1;
}
/* A hot joiner (lockstep_join.h) admits its first frame T+1 straight after its load, whose last frame's passes are not
 * joined before it; the join point after step T+1 finds them busy and installs after T+2, so the joiner's steps T+1 and
 * T+2 run with the local camera where the session's ran with the stand-in (j1-141: REGION_PASS, MASS_TRAFFIC and
 * TRAVEL_SNAPSHOT apart at 634, the joiner's 634 snapshot the session's 635; the session installs after its step 1, which
 * both its clients run alike from the same snapshot load). w1z4 tried it in rc_frame of T+1 and waited in vain: rc_frame runs
 * on ui_thread, which is the MoveWorker, so the MoveWorker is never parked there. Now lockstep_join_passes.h calls it at the
 * admission on the main thread (the MoveWorker parked, the loading frame's passes waited out), after the stand-ins of T.
 * Never waits; which condition stood in the way is counted (not parked / busy). */
static uint64_t rc_join_installs,rc_join_not_parked,rc_join_busy;
static int rc_join_install(uint64_t tick) {
    const unsigned pending=rc_armed_groups&~rc_installed_groups;
    if(!pending) return 1;
    if(!mt_worker_parked()) {++rc_join_not_parked;return 1;}
    if(!rc_passes_idle()) {++rc_join_busy;return 1;}
    for(unsigned g=0;g<RC_GROUPS;g++) if((pending&(1u<<g)) && !rc_install_group(g)) {rc_remove_patches();return rc_fail("cas");}
    rc_install_tick=tick;rc_stage="installed";++rc_join_installs;return 1;
}
static int rc_owned(void) {
    if(!rc_patched) return 1;
    for(unsigned i=0;i<RC_SITES;i++) if(rc_site_done[i] && rc_site_state(i)!=rc_site_ours(i)) return 0;
    for(unsigned i=0;i<RC_CALLS;i++) if(rc_call_done[i] && rc_call_state(i)!=1) return 0;
    for(unsigned i=0;i<RC_JUMPS;i++) if(rc_jump_done[i] && rc_jump_state(i)!=1) return 0;
    if(!rc_page_slots_ok() || !rc_stubs_owned() || !vsc_owned()) return 0;
    void *camera=*rc_manager_camera(),*camera2=*rc_manager2_camera();
    for(unsigned k=2;k<VIEW_MAX;k++) {
        void *ck=*rc_k_manager_camera(k);
        if(ck && ck!=rc_page+rc_k_cameras[k] && ck!=rc_page+rc_k_cameras[k]+RC_CAMERA_SIZE) return 0;
    }
    return (!camera || camera==rc_page+RC_CAMERAS || camera==rc_page+RC_CAMERAS+RC_CAMERA_SIZE) &&
           (!camera2 || camera2==rc_page+RC_CAMERAS2 || camera2==rc_page+RC_CAMERAS2+RC_CAMERA_SIZE);
}
/* A group's own calls and jumps still in the state written. */
static int rc_group_owned(unsigned g) {
    for(unsigned i=0;i<RC_CALLS;i++) if(rc_calls[i].group==g && rc_call_done[i] && rc_call_state(i)!=1) return 0;
    for(unsigned i=0;i<RC_JUMPS;i++) if(rc_jumps[i].group==g && rc_jump_done[i] && rc_jump_state(i)!=1) return 0;
    return 1;
}
static unsigned rc_group_stop(unsigned g) {
    return g==RC_MINING?RC_MINING_STOP:g==RC_XS?RC_XS_STOP:g==RC_PROBE?RC_PROBE_STOP:g==RC_HIGHWAY_ROWS?RC_HIGHWAY_ROWS_STOP:RC_STOP_REASON;
}
/* The stop reason for the gate after a failed check or join: a group's own (166..169) or 165. */
static unsigned rc_stop_reason(void) {return rc_stop;}
/* Main-thread tick check; a failure stops the gate with the failing group's reason (mining 166, xs_detail 167,
 * camera_probe 168, highway_rows 169), else 165. */
static int rc_check(void) {
    if(InterlockedCompareExchange64(&rc_failures,0,0)) return 0;
    static const unsigned own[4]={RC_MINING,RC_XS,RC_PROBE,RC_HIGHWAY_ROWS};
    for(unsigned k=0;k<4;k++) if(rc_armed_groups&(1u<<own[k])) {
        const char *why=!rc_group_owned(own[k])?"site_changed":!rc_pins_ok(1u<<own[k])?"block_changed":NULL;
        if(why) {rc_stop=rc_group_stop(own[k]);return rc_fail(why);}
    }
    const char *why=!rc_owned()?"site_changed":!rc_pins_ok(rc_armed_groups)?"block_changed":NULL;
    if(why) rc_stop=RC_STOP_REASON;
    return why?rc_fail(why):1;
}
/* Every stand-in off: no stand-in camera, the shadow universes with X4's own player and camera (the stop, and a world
 * teardown's first sight in rc_world_gone). */
static void rc_standins_off(void) {
    InterlockedExchange(&rc_pose_side,-1);   /* every pose ask to X4 (the copy's view points went with the world) */
    if(!rc_page) return;
    unsigned char *universe=*(unsigned char*volatile*)(X4P(RC_UNIVERSE));void *player=NULL,*camera=NULL;
    if(universe) {read_local(universe+0x230,&player,8);read_local(universe+0x3d0,&camera,8);}
    InterlockedExchangePointer(rc_manager_camera(),NULL);InterlockedExchangePointer(rc_manager2_camera(),NULL);
    InterlockedExchangePointer(rc_shadow_player(),player);InterlockedExchangePointer(rc_shadow_camera(),camera);
    InterlockedExchangePointer((void *volatile *)(rc_page+RC_SHADOW2+0x230),player);
    InterlockedExchangePointer((void *volatile *)(rc_page+RC_SHADOW2+0x3d0),camera);
    InterlockedExchange(&rc_more,0);
    for(unsigned k=2;k<VIEW_MAX;k++) {
        InterlockedExchangePointer(rc_k_manager_camera(k),NULL);
        InterlockedExchangePointer((void *volatile *)(rc_page+rc_k_shadow[k]+0x230),player);
        InterlockedExchangePointer((void *volatile *)(rc_page+rc_k_shadow[k]+0x3d0),camera);
    }
}
static void rc_restore(void) {
    if(!rc_installed) return;
    rc_pose_reset();   /* every ask to X4 again */
    rc_effect_give_back(); /* a session that ends before the install */
    InterlockedExchange(&vsc_active,0); /* no more steps of C and D, whatever the patches do next */
    InterlockedExchange(&rc_shape_count,-1);
    rc_standins_off();
    if(rc_patched) {
        if(!rc_passes_idle()) {rc_stage="restore_busy";return;}
        if(rc_field_stores) rc_fs_stop();
        if(!rc_remove_patches()) return;
        rc_patched=0;
    }
    rc_restored=1;rc_installed=0;rc_armed_groups=0;vsc_armed=0;view_before_refresh=NULL;view_refresh_hold=NULL;
}
static int rc_status(char *out,size_t capacity) {
    char groups[288]="-",installed[288]="-",site_picks[240]="-",scenes[420]="0",fill[160]="off",rows[120]="off",pass[320];tp_status(pass,sizeof(pass));int a=0,b=0,c=0;uint32_t attempts=0,culls=0;
    if(vsc_armed) vsc_status(scenes,sizeof(scenes));
    if(rc_armed_groups&(1u<<RC_TRAFFIC_ROWS)) snprintf(rows,sizeof(rows),"early:%llu,late:%llu,sim:%llu,outside:%llu",
        (unsigned long long)tq_early_count,(unsigned long long)tq_late_count,(unsigned long long)tq_sim_count,(unsigned long long)tq_outside_count);
    if(rc_armed_groups&(1u<<RC_FIELD_FILL)) snprintf(fill,sizeof(fill),"%s,frames:%llu,cells:%llu,nodes:%llu,spawned:%llu,far_bad:%llu",rc_fill_view?"view":"block",
        (unsigned long long)rc_fill_frames,(unsigned long long)rc_fill_cells,(unsigned long long)rc_fill_nodes,(unsigned long long)rc_fill_spawned,(unsigned long long)rc_fill_far_bad);
    uint64_t walk[3]={0,0,0};for(unsigned k=1;k<=9;k++) for(unsigned t=0;t<3;t++) walk[t]+=(uint64_t)rc_probe_counts[k][t];
    for(unsigned i=0;i<RC_SITES;i++) if(rc_sites[i].object)
        c+=snprintf(site_picks+c,sizeof(site_picks)-(size_t)c,"%s%llu",c?"/":"",(unsigned long long)rc_site_picks[i]);
    read_local(X4P(RC_EFFECT_ATTEMPTS),&attempts,4);read_local(X4P(RC_EFFECT_CULLS),&culls,4);
    for(unsigned g=0;g<RC_GROUPS;g++) {
        if(rc_armed_groups&(1u<<g)) a+=snprintf(groups+a,sizeof(groups)-(size_t)a,"%s%s",a?",":"",rc_group_names[g]);
        if(rc_installed_groups&(1u<<g)) b+=snprintf(installed+b,sizeof(installed)-(size_t)b,"%s%s",b?",":"",rc_group_names[g]);
    }
    int n=snprintf(out,capacity,"mode=%s installed=%d frame=%llu viewpoint=%llx key=%016llx updates=%llu native_frames=%llu restored=%d stage=%s "
        "failures=%lld groups=%s patched=%s stub_calls=%llu/%llu/%llu/%llu/%llu/%llu install_tick=%llu install_waits=%llu join_install=%llu/%llu/%llu effects=%u/%u effect_rows=%llu key2=%016llx scene_calls=%llu "
        "context_calls=%llu context_skipped=%llu policy=%s picks=%llu/%llu highway_others=%llu/%llu pick_rows=%lld site_picks=%s "
        "shape_refresh=%llu/%llu aligned=%llu unmapped=%llu near=%llu far=%llu shape_native=%llu "
        "mining=%llu/%llu/%llu crystal=%llu/%llu/%llu,far:%llu xs=%llu/%llu/%llu/%llu xs_target=%llu/%llu probe=walk:%llu/%llu/%llu,booster:%llu/%llu/%llu,"
        "zone921:%llu/%llu/%llu highway_rows=%llu/%llu/%llu,rows:%lld highway_speed=%llu/%llu sound=%llu/%llu standins=%u/%u uncovered=%llu/%u shape_unkeyed=%llu view_scenes=%s field_fill=%s traffic_rows=%s traffic_pass=%s stop=%u",
        rc_mode==RC_VIEW?"view":"off",rc_installed,(unsigned long long)(rc_tick==UINT64_MAX?0:rc_tick),(unsigned long long)rc_viewpoint_id,
        (unsigned long long)rc_viewpoint_key,(unsigned long long)rc_updates,(unsigned long long)rc_native_frames,rc_restored,rc_stage,
        (long long)rc_failures,groups,installed,(unsigned long long)rc_stub_calls[0],(unsigned long long)rc_stub_calls[1],
        (unsigned long long)rc_stub_calls[2],(unsigned long long)rc_stub_calls[3],(unsigned long long)rc_stub_calls[4],
        (unsigned long long)rc_stub_calls[5],(unsigned long long)rc_install_tick,
        (unsigned long long)rc_install_waits,(unsigned long long)rc_join_installs,(unsigned long long)rc_join_not_parked,(unsigned long long)rc_join_busy,attempts,culls,(unsigned long long)rc_effect_rows,(unsigned long long)rc_vp2_key,
        (unsigned long long)(rc_stub_calls[6]+rc_stub_calls[7]+rc_stub_calls[8]+rc_stub_calls[9]+rc_stub_calls[10]),
        (unsigned long long)rc_stub_calls[RC_CONTEXT_CALL],(unsigned long long)rc_context_skipped,rc_policy?"sector":"off",
        (unsigned long long)rc_picks,(unsigned long long)rc_picks_two,(unsigned long long)rc_hw_others_set,(unsigned long long)rc_hw_others_asked,(long long)rc_pick_rows,site_picks,
        (unsigned long long)rc_stub_calls[RC_SHAPE_UPDATE_CALL],(unsigned long long)rc_stub_calls[RC_SHAPE_INTERVAL_CALL],
        (unsigned long long)rc_shape_aligned,(unsigned long long)rc_shape_unmapped,(unsigned long long)rc_shape_near,(unsigned long long)rc_shape_far,
        (unsigned long long)rc_shape_native,(unsigned long long)rc_mining_calls,(unsigned long long)rc_mining_near_count,
        (unsigned long long)rc_mining_foreign,(unsigned long long)rc_probe_counts[0][0],(unsigned long long)rc_probe_counts[0][1],
        (unsigned long long)rc_probe_counts[0][2],(unsigned long long)rc_probe_crystal_far,
        (unsigned long long)rc_stub_calls[RC_XS_EXTERNAL_CALL],(unsigned long long)rc_stub_calls[RC_XS_DISTANCE_CALL],
        (unsigned long long)rc_xs_near,(unsigned long long)rc_xs_far,(unsigned long long)rc_stub_calls[RC_XS_TARGET_CALL],(unsigned long long)rc_xs_targets,
        (unsigned long long)walk[0],(unsigned long long)walk[1],(unsigned long long)walk[2],
        (unsigned long long)(rc_probe_counts[10][0]+rc_probe_counts[11][0]),(unsigned long long)(rc_probe_counts[10][1]+rc_probe_counts[11][1]),
        (unsigned long long)(rc_probe_counts[10][2]+rc_probe_counts[11][2]),(unsigned long long)rc_probe_counts[12][0],
        (unsigned long long)rc_probe_counts[12][1],(unsigned long long)rc_probe_counts[12][2],
        (unsigned long long)rc_stub_calls[RC_HWROW_CALL],(unsigned long long)rc_stub_calls[RC_HWROW_CALL+1],
        (unsigned long long)rc_stub_calls[RC_HWROW_CALL+2],(long long)rc_hw_rows,(unsigned long long)rc_hw_speed_keyed,(unsigned long long)rc_hw_speed_unmapped,
        (unsigned long long)rc_stub_calls[RC_SOUND_CALL],(unsigned long long)rc_stub_calls[RC_SOUND_CALL+1u],
        (unsigned)(rc_two_sectors()?2+rc_more:rc_page && *rc_manager_camera()?1:0),rc_standins_max,(unsigned long long)rc_uncovered_ticks,rc_uncovered_now,(unsigned long long)rc_shape_unkeyed,scenes,fill,rows,pass,rc_stop);
    if(n>0 && (size_t)n<capacity) {
        char early[24]="-";
        if(rc_early_tick!=UINT64_MAX) snprintf(early,sizeof(early),"%llu",(unsigned long long)rc_early_tick);
        const int held=rc_effect_held;const float own_distance=held?rc_effect_own:rc_own_effect_distance();
        const int more=snprintf(out+n,capacity-(size_t)n," effect_policy=%llu/%llu/%llu/%llu/%llu sound_early=%s/%llu effect_distance=%.2f/%.2f",
            (unsigned long long)rc_stub_calls[RC_EFFECT_CAMERA_CALL],
            (unsigned long long)rc_effect_policy_own,(unsigned long long)rc_effect_policy_standin,(unsigned long long)rc_effect_policy_near,
            (unsigned long long)rc_effect_policy_first,early,(unsigned long long)rc_early_waits,
            (double)(held || (rc_installed_groups&(1u<<RC_EFFECTS))?RC_EFFECT_DISTANCE:own_distance),(double)own_distance);
        n=more>0 && (size_t)(n+more)<capacity?n+more:-1;
    }
    if(n>0 && (size_t)n<capacity) {
        /* region 'sim' (the pass's calls, where the caches' answer differed) and field_fill 'views' (view points of the last
         * fill, objects kept for another view point, Field::vfunc10 calls while view point 1 rode a highway, off-thread calls) */
        char rsim[128]="off",views[96]="off";
        if(rc_armed_groups&(1u<<RC_REGION)) snprintf(rsim,sizeof(rsim),"%s,calls:%llu,parents:%llu,moved:%llu,max:%.1f,effects:%llu,zones:%llu/%llu,effect_views:%d/%llu/%llu",
            rc_rsim?"sim":"view",(unsigned long long)rc_stub_calls[RC_RSIM_POSITION_CALL],(unsigned long long)rc_rsim_parents,(unsigned long long)rc_rsim_moved,
            (double)rc_rsim_max,(unsigned long long)rc_rsim_effects,(unsigned long long)rc_rsim_zones,(unsigned long long)rc_rsim_zone_calls,
            rc_effect_views,(unsigned long long)rc_ev_calls,(unsigned long long)rc_ev_moved);
        if(rc_fill_views) snprintf(views,sizeof(views),"points:%u,keeps:%llu,highway:%llu,foreign:%llu",rc_fill_points,(unsigned long long)rc_fv_keeps,
            (unsigned long long)rc_fv_highways,(unsigned long long)rc_fv_foreign);
        char stores[200]="off";
        if(rc_field_stores) {
            unsigned held=0;for(unsigned i=1;i<VIEW_MAX;i++) held+=rc_fs_owner[i]!=NULL;
            int at=snprintf(stores,sizeof(stores),"stores:%u/%llu,passes:%llu,skips:%llu,returns:%llu,unloads:%llu,failed:%llu,relisted:%llu",held,
                (unsigned long long)rc_fs_made,(unsigned long long)rc_fs_passes,(unsigned long long)rc_fs_skips,(unsigned long long)rc_fs_returns,
                (unsigned long long)rc_fs_unloads,(unsigned long long)rc_fs_failed,(unsigned long long)rc_fs_relisted);
            if(rc_fs_reader && at>0 && (size_t)at<sizeof(stores)) at+=snprintf(stores+at,sizeof(stores)-(size_t)at,",reader:%llu/%llu",(unsigned long long)rc_fs_reader_passes,(unsigned long long)rc_fs_reader_yields);
            if(rc_fs_abandoned && at>0 && (size_t)at<sizeof(stores)) snprintf(stores+at,sizeof(stores)-(size_t)at,",abandoned:%llu",(unsigned long long)rc_fs_abandoned);
        }
        const int more=snprintf(out+n,capacity-(size_t)n," region_sim=%s field_views=%s field_stores=%s gone=%lld/%lld",rsim,views,stores,
                                (long long)rc_gone_offs,(long long)rc_gone_asks);   /* the world went (stand-ins off); stub reads X4 answered since */
        n=more>0 && (size_t)(n+more)<capacity?n+more:-1;
    }
    return n>0 && (size_t)n<capacity?n:0;
}
