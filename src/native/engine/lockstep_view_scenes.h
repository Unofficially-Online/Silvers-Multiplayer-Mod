/* Physics near every view point, DEFAULT OFF: native_gate_view_scenes = true (needs
 * native_gate_physics_scenes = 'viewpoints'; a group of lockstep_region_camera.h,
 * stop reason 165).
 *
 * A zone's physics scene comes from vtable slot 943 (U::Zone 0x83fe70, U::Highway
 * 0x5f9680): A ("Main") for the player object's sector, B ("Cutscene") for the active
 * camera's, which the scenes group makes view point 2's, otherwise none. Bodies are
 * created by Destructible slot 904 from that scene, relative to its anchor (+0x40), and
 * rays and shape casts convert through the same anchor. Natively a scene's anchor is set
 * in one place: 0x97dff0, when the player camera or a cutscene camera changes zone, calls
 * 0xbd410(scene, &zone, rebase). So two things are missing away from slot 1:
 *  - Scene B has no anchor. The stand-in camera never changes parent, so +0x40 stays NULL:
 *    st-C2Ra's slot 2 ship is at 0,0,0 in scene 1 on its first tick and then in coordinates
 *    of its own zone, and bodies of two zones overlap in one frame.
 *  - A third sector has no scene at all.
 *
 * With this group:
 *  - Scenes C and D are made at the first frame like A and B (0x83f7d0: SMem::Allocate 0x50,
 *    0xba090 with the name and three times 0x10000). The constructor registers them where
 *    Scene::Step and the asset loader find every scene. With more than four pilot slots, E..H
 *    too, as many as the slots can need (pilot_slot_count - 2: every client has the same slots).
 *  - B, C and D belong to sectors, not to slots: a table of (sector, scene), kept in rc_frame
 *    in slot order. A sector keeps its scene while a view point is in it, because a body
 *    stays in the scene it was made in; view point 1's sector is A's and never in the table.
 *    A sector no view point is in gives its scene back, and that scene is free again once the
 *    bodies of the old sector have died with their attention: as soon as its PhysicsSystem
 *    holds no body (counted, early=), at the latest VSC_GRACE ticks after the release. The
 *    body counts are the lockstep's own (the physics trace's num= and bodies= agree between
 *    clients per step), so every client frees the scene at the same tick. No scene free:
 *    counted (blocked=), that view point stays without one this frame.
 *  - Each held scene is anchored like A: the zone of the first view point in its sector, by
 *    the same call with the same rule (rebase when the old and new anchor share a cluster).
 *  - Slot 943 of U::Zone and U::Highway (data CAS, no thunk) answers from the table first,
 *    then natively; no native scene, or a native B that the table does not hold, is a table
 *    scene made at once when a view point is in that sector (below), else no scene.
 *  - UniverseFrameUpdate's step of B (0x9fe48b) goes through a stub that also steps C and D.
 *
 * Stop: rc_restore clears vsc_active first, so a stub still in place steps nothing more and
 * slot 943 answers natively, then the entries go back by CAS. C and D stay allocated and are
 * not destroyed: bodies still in them are released by their components' own teardown through
 * record+0x18, which needs the scene alive, and 0x841b70 (universe teardown) only knows A, B
 * and Navigation. They hold memory until the process ends.
 *
 * A view point that changes sector (17 Nov, found with a real mission's mines in a sector only
 * player 2 had entered):
 *  - The table is brought up to the new latch BEFORE the attention refresh that latch runs
 *    (vsc_before_refresh, called by the view points' latch; rc_frame's own call later in the
 *    frame then finds nothing to do). Before, the refresh ran first: X4 asked for the new
 *    sector's scene while the table did not hold that sector yet, so everything whose level
 *    rose around the arrival got no body, for as long as its level stayed.
 *  - A view point that held its scene alone and is now in a sector without one takes the scene
 *    along (follows=), as X4's scene A goes with its player: the entry changes its sector, the
 *    anchor moves to the new zone, the ship's own bodies stay valid in it and nothing waits for
 *    a grace. The bodies of the sector it left die with their attention, which the latch now
 *    refreshes in the same frame (lockstep_view_points.h); what is left of them for the next
 *    second is where X4's own scene A is after its player took a gate.
 *
 * View point 1 and the others (17 Nov, measured with both players' ships: a ship that arrives
 * is given its bodies again in the scene its new zone answers, slot 1's at the re-parent
 * itself, another slot's at the next latch's refresh):
 *  - View point 1 arrives in a sector that has a table scene: the sector keeps that scene, view
 *    point 1 is one of its holders, and A idles (keeps=). Before, the table gave the sector up
 *    because it was "home" now: the ships and everything already there stayed in the table's
 *    scene and whatever came afterwards went to A.
 *  - View point 1 leaves a sector another view point stays in, whose bodies are in A: A stays
 *    with that sector (pins=). X4 moves A's anchor to slot 1's new zone inside the re-parent
 *    (0x97dff0, the call at 0x97e4f9); that call goes through vsc_anchor_call, which skips it
 *    and pins A when another latched view point is still in A's anchor sector. While A is
 *    pinned X4's anchor call for A is skipped, the latch anchors A at the first view point in
 *    its sector like a table scene, and a sector for which X4 answers A (the universe player's)
 *    is given a table scene at that moment if a view point is in it (lazy=): slot 1's ship
 *    asks at its re-parent, a frame before the next latch. A is X4's own again when nobody is
 *    left in its sector or view point 1 is back in it (unpins=).
 *
 * Scene A's anchor on the latch (native_gate_view_scenes_anchor = 'latch', a default; 'native' X4's own; 28 Nov). X4 moves an
 * anchor in one place only: the player camera's zone change (0x97dff0, the call at 0x97e4f9; the image's only call of
 * 0xbd410). A client's own camera leaves view point 1's ship when its player takes the target view or another camera mode:
 * the camera goes to the targeted object's zone and A's anchor with it, on that client alone. Every body of A is then kept
 * in other coordinates there, and from that step on their float results part in the last bits: the showcase's cap2 at 641
 * (slot 1's target view of the carrier at 600; at 641 client 1 re-based A by (45572, -64000, 108138) m, every body of scene 0
 * moved, the Jolt step digests apart from that step, a fixture actor's orientation 1-2 ulp off the ticks after), the
 * observe battle on present_rng 'effect' at 2,086 (the target views at 2,045). With 'latch' X4's camera call for A is skipped
 * (anchor_camera=) and the latch anchors A at view point 1's zone, as it anchors the table's scenes at theirs: the same zone
 * at the same tick on every client, whatever each client's camera shows.
 *
 * The pin under 'latch' (3 Dec, live: player 2 fell through a station's floor and flew through its hull). With X4's camera
 * call skipped, the pin was left to vsc_anchors, which runs after vsc_latch_home: by then the sector view point 1 had left
 * was already the table's (a new sector of view point 2), "tabled" held and A was never pinned. The table gave that sector
 * a fresh scene while every body made there before (the station, the ships around) stayed in A, which went with view
 * point 1 to a sector of another cluster without a rebase: in the sector's own scene the station had no floor and no hull
 * (host log of a 0.25.1 session: player 1 to Getsu Fune at 13580, assigns 1->2, pins 0; player 2 stepped onto the dock at
 * 15173 and fell 1,900 m). Now the pin is decided where it is deterministic, before the table is built:
 *  - at the latch (vsc_latch_home, first): view point 1's sector is not A's anchor sector any more and another latched
 *    view point is still in that sector, which the table does not hold: A is pinned to it (pin:<latch>/..);
 *  - at slot 943's question for view point 1's new sector (its ship's bodies at the re-parent, a frame before the latch;
 *    the simulation's question, never a presentation scope's): the same rule, then that sector gets a table scene at once
 *    (lazy=), as X4's camera call and the lazy answer did in 'native' (pin:../<ask>/..). When nobody stays, A's anchor
 *    moves to view point 1's new zone at that question (pin:../../<moved>), so the ships re-bodied in that re-parent are
 *    made in the new frame, as X4's camera call made them in 'native' (a move into another cluster is not rebased).
 *
 * The walking player's frame (3 Dec). X4's FirstPersonController makes its character (JPH::CharacterVirtual, through
 * 0xc3080, kept at FPC+0x270) once, in the scene slot 943 answers for the player's zone (0xd7cf00; the scene at wrapper+8,
 * its PhysicsSystem scene+0x20 at character+0x18), but moves it in the frame of scene A's anchor: the walking update
 * (0xd7fd81) and the placement (0xd82c72) read g_PhysicsSceneA and take the room's transform relative to A+0x40. For X4's
 * one player A is always its zone's scene; for a player whose sector has a table scene (or view point 1 while A is pinned)
 * the character stood in one scene at the coordinates of another's anchor. Both reads go through a stub (rc_jumps, this
 * group: vsc_fpc_frame_stub_bytes) that takes the character's own scene, A when there is none. And before each walking
 * update the character is moved into the scene its owner's zone answers now (vsc_fpc_rescene: the wrapper's scene and the
 * character's system; X4 sets the character's position from the FPC's pose in every update, 0xc4820), since an FPC
 * outlives the scene it was made in (a slot keeps its FPC from walk to walk, across sectors). Status fpc:<moved>/<inner
 * body, not moved>/<no scene>.
 * A view point's arrival before the latch (3 Dec, the gates agent's round trip: player 1 flew through the Asteroid Belt's
 * jump gate CUN-724 with no jump; player 2 had arrived there 45 ticks before it, beside the gate; --solo 1 passed).
 * A view point's re-parent raises its new zone's chain at once (lockstep_view_points.h view_connect_attention, 28 Nov:
 * X4's own rule for its player, widened to every view point), and with the zone everything under it whose level rises,
 * all before the latch gives that sector its table scene. Each such object asked slot 943 then; X4 answered no scene
 * (the sector is neither its player's nor its camera's) and so did we, so it made no body and kept none for as long as
 * its level stayed: a ship gets its bodies again at its next frame (Ship slot 674 at attention 9), a gate does not
 * (body_look, action test gatesnear --look, 2 clients, 150 ms, 9.00: CUN-724 had no record +0x260, +0x268 or trigger
 * +0x410 from player 2's arrival at 2416 to past 2594 while both ships were in the sector's scene C; player 1 crossed
 * the gate's plane then; by 4830 a later level change had given the gate its bodies). The latch's refresh does not ask
 * again: the zone's level no longer changes. Alone, player 1 is X4's own player, whose sector X4 answers with A.
 * Now no native scene, or a native B the table does not hold, makes the sector's table scene at once (vsc_lazy_scene, as
 * for a pinned A: a view point in the sector, a free scene, not in a presentation scope; lazyb=B/none in the status),
 * the scene the latch then keeps for it. (A first fix on X4's B alone did nothing in this case: lazyb stayed 0.)
 * X4's answer inside a slot's scope (6 Dec; live with the hand test's DLL: player 1, standing in its fighter, fell through
 * the cockpit's floor and was put back every 52 ticks). X4's slot 943 (0x83fe70) answers A for the sector of the player at
 * g_Universe+0x230, and in slot k's scope (pslot_enter) that is P_k. So whatever asked in P_k's scope for a zone of player
 * 1's sector while P_k was in another got 'no scene', and the rule above then made that sector, where view point 1 is, a
 * table scene of its own: everything made there before stayed in A, everything after went into the table's, player 1's
 * walking character with it (vsc_fpc_rescene), and the two do not collide. (Seen: slots 2/1, lazyb 0/2, between ticks 260
 * and 320, where player 2's story copy made its wingmate; player 2 had been put into another cluster at 140.) The other way
 * round A was answered for P_k's own sector while the table did not hold it yet. Now the answer in a slot's scope is what X4
 * gives outside it: A for view point 1's sector, none where X4 answered A for P_k's (then the lazy rule above). The scope is
 * the simulation's, the same on every client. Status scoped:<view point 1's sector given A>/<P_k's sector not given A>.
 * Rows VIEW_SCENE_ASK (with the MPP_NOTICE rows): the first ask of each kind, slot, sector and script cue: the tick, the slot,
 * home (view point 1's sector) or other (P_k's), what X4 answered, the zone, its sector and P_k's sector by ID, the cue
 * whose action asked (-: none known) and the callers inside X4.exe, 9.00 RVAs, innermost first.
 * Live, one pair of runs (6 Dec, two clients, hotfix X4; action_tests scenesplit --leave warp: player 2 warped out of Mars at
 * tick 100). Both: at tick 191 player 2's story copy (GS_Terran1, Setup_Wingmate) made a ship in Mars, the script's create
 * action asking for its bodies' scene (0x51bbfc) in slot 2's scope, X4: none. With the rows alone Mars got its second scene:
 * player 1 fell through its floor 44 times in 1,144 steps on foot, player 2's shots and its ship went through player 1's.
 * With this rule (scoped:3/0) no second scene, no fall, the shots hit and the ships collided. Both in sync to 9,044.
 * What it takes in a game: a script of player k's making something near player 1 while player k is in another sector.
 * Not here: a sector that has A because view point 1 was alone in it, which another view point
 * then enters and view point 1 leaves in the same tick. Traffic and highway parameters still
 * answer for two sectors (uncovered= in the status). */
#define VSC_ENTRIES (VIEW_MAX-1u)   /* B and the new scenes: one per sector other than view point 1's */
_Static_assert(VSC_EXTRA==VSC_ENTRIES-1u,"VSC_EXTRA (lockstep_contact.h): the new scenes C, D (always) and E..H (more than four pilot slots)");
#define VSC_GRACE 600u
#define VSC_BODIES 0x10000u
#define VSC_SCENE_A 0x38f0748u
#define VSC_SCENE_B 0x38f0740u
#define VSC_ZONE 0x83fe70u
#define VSC_ZONE_SLOT 0x2b67df8u
#define VSC_HIGHWAY 0x5f9680u
#define VSC_HIGHWAY_SLOT 0x2b0af58u
#define VSC_CTOR 0xba090u
#define VSC_ANCHOR 0xbd410u
#define VSC_STEP 0xba600u
typedef void *(*vsc_ctor_fn)(void *,void *,uint64_t,uint32_t,uint32_t,uint32_t);
typedef void (*vsc_anchor_fn)(void *,void **,unsigned char);
typedef void (*vsc_step_fn)(void *,double);
typedef void *(*vsc_zone_fn)(void *);
typedef struct {char text[16];uint64_t size,capacity;} vsc_name_t; /* std::string, inline */
typedef struct {void *scene;void *volatile sector;void *point;uint64_t released;uint32_t view;} vsc_entry_t;
static vsc_ctor_fn vsc_ctor_native;     /* tests only: replaces 0xba090 */
static vsc_anchor_fn vsc_anchor_native; /* tests only: replaces 0xbd410 */
static vsc_step_fn vsc_step_native;     /* tests only: replaces 0xba600 */
static vsc_zone_fn vsc_zone_native,vsc_highway_native; /* tests only: replace slot 943's natives */
static vsc_entry_t vsc_entries[VSC_ENTRIES];
static volatile LONG vsc_active;
static int vsc_armed,vsc_created,vsc_installed;
static uint64_t vsc_steps,vsc_moves,vsc_rebases,vsc_assigns,vsc_releases,vsc_early,vsc_blocked_ticks,vsc_follows,vsc_pre;
/* Scene A while it is pinned to a sector view point 1 left (sector NULL: X4's own, with view point 1). */
static vsc_entry_t vsc_a;
static uint64_t vsc_pins,vsc_unpins,vsc_lazy,vsc_keeps,vsc_anchor_skips;
static uint64_t vsc_scoped_home,vsc_scoped_other;                   /* X4's answers in a slot's scope put right (head) */
static int vsc_anchor_latch=1;   /* native_gate_view_scenes_anchor: 1 'latch' (A on the latch), 0 'native' (X4's camera call) */
static uint64_t vsc_anchor_camera,vsc_anchor_home;
static uint64_t vsc_pins_latch,vsc_pins_ask,vsc_anchor_ask;   /* 'latch': A pinned at the latch, at slot 943's question; A moved at it (head) */
static uint64_t vsc_lazy_b,vsc_lazy_none;   /* table scenes made at X4's B / no-scene answer for a sector the table did not hold yet (head) */
static volatile LONG64 vsc_fpc_moved,vsc_fpc_inner,vsc_fpc_none;   /* vsc_fpc_rescene (head) */
/* Which entry served each view point's sector at the last latch (-1 none), and whose view point that was. */
static int vsc_view_entry[VIEW_MAX];
static uint64_t vsc_view_id[VIEW_MAX];
static void vsc_view_forget(void) {for(unsigned i=0;i<VIEW_MAX;i++) {vsc_view_entry[i]=-1;vsc_view_id[i]=0;}}
static unsigned vsc_blocked_now;
static int vsc_read_ok(void *p,uint64_t id) {uint64_t now=0;return p && read_local((unsigned char*)p+8,&now,8) && now==id;}
/* How many new scenes: C and D, or one per further slot beyond four (B and the new ones serve every sector but slot 1's). */
static unsigned vsc_extra_count(void) {const unsigned n=pilot_slot_count>4u?pilot_slot_count-2u:2u;return n<VSC_EXTRA?n:VSC_EXTRA;}
/* B from the image, C, D (E..) new. Frame thread, first frame. */
static void *vsc_new_scene(void) {
    void *self=rid_allocate(0x50);if(!self) return NULL;
    vsc_name_t name;memset(&name,0,sizeof(name));memcpy(name.text,"Cutscene",8);name.size=8;name.capacity=15;
    return (vsc_ctor_native?vsc_ctor_native:(vsc_ctor_fn)(void *)(X4P(VSC_CTOR)))(self,&name,0,VSC_BODIES,VSC_BODIES,VSC_BODIES);
}
static int vsc_create(void) {
    void *b=NULL;if(!read_local(X4P(VSC_SCENE_B),&b,8) || !b) return 0;
    void *made[VSC_EXTRA];const unsigned n=vsc_extra_count();
    for(unsigned i=0;i<n;i++) if(!(made[i]=vsc_new_scene())) return 0;
    memset(vsc_entries,0,sizeof(vsc_entries));vsc_entries[0].scene=b;vsc_view_forget();
    memset(&vsc_a,0,sizeof(vsc_a));read_local(X4P(VSC_SCENE_A),&vsc_a.scene,8);
    for(unsigned i=0;i<n;i++) {vsc_entries[1+i].scene=made[i];vsc_extra[i]=made[i];}
    vsc_created=1;return 1;
}
/* No body left in a scene: its PhysicsSystem (scene+0x20) counts none (+0x28) and has none in its
 * active list (+0x680), the physics trace's num= and bodies=. Unreadable is not empty. */
static int vsc_empty(void *scene) {
    unsigned char *system=NULL;uint32_t num=1;uint64_t active=1;
    return scene && read_local((unsigned char*)scene+0x20,&system,8) && system &&
           read_local(system+0x28,&num,4) && read_local(system+0x680,&active,8) && !num && !active;
}
/* 0 held, still waiting or no scene (an entry beyond vsc_extra_count), 1 free (never used or the grace over), 2 free early
 * (released and empty). */
static int vsc_free(const vsc_entry_t *e,uint64_t tick) {
    if(e->sector || !e->scene) return 0;
    if(!e->released || tick>=e->released+VSC_GRACE) return 1;
    return vsc_empty(e->scene)?2:0;
}
/* The table for this frame, from the latched view points; home is view point 1's sector (A's). */
static int vsc_a_pin_from(void *scene,void *next);
/* On returning from a spacesuit the latched suit can lose its parent before the ship replaces it.
 * A still holds the zone and all its bodies. Treating that sector as foreign even for one query
 * gives a second player there a new scene, which the next latch keeps for both players. The
 * walkers then leave A, but their floors stay behind. Use the held zone only in this gap. */
static void *vsc_home_sector(void *home) {
    if(home || !vsc_anchor_latch || !vsc_a.scene || vsc_a.sector) return home;
    void *zone=NULL;
    return read_local((unsigned char*)vsc_a.scene+0x40,&zone,8)?rc_ancestor(zone,0x58):NULL;
}
static void vsc_latch_home(uint64_t tick,void *current) {
    void *const home=vsc_home_sector(current);
    void *points[VIEW_MAX],*sectors[VIEW_MAX],*own[VIEW_MAX];
    memset(points,0,sizeof(points));memset(sectors,0,sizeof(sectors));memset(own,0,sizeof(own));
    for(unsigned k=0;k<VSC_ENTRIES;k++) vsc_entries[k].point=NULL;
    vsc_a.point=NULL;
    /* 'latch': view point 1 is no longer in A's anchor sector and another view point stays there: A is pinned to that
     * sector before the table is built, as X4's camera call would have been met in 'native' (head). */
    if(vsc_anchor_latch && vsc_a.scene && !vsc_a.sector && home && vsc_a_pin_from(vsc_a.scene,home)) ++vsc_pins_latch;
    /* View point 1's sector is X4's own A's, unless the table holds that sector (it had a scene before view point 1
     * came) or A is pinned to another sector (then view point 1's needs a table scene like any other). */
    int home_native=home!=NULL;
    for(unsigned k=0;home && k<VSC_ENTRIES;k++) if(vsc_entries[k].sector==home) home_native=0;
    if(vsc_a.sector && vsc_a.sector!=home) home_native=0;
    /* Who still holds a scene: the first view point in slot order. The others in a held sector need nothing more. */
    for(unsigned i=0;i<view_count && i<VIEW_MAX;i++) {
        points[i]=view_points[i];sectors[i]=i?(vsc_read_ok(points[i],view_ids[i])?rc_ancestor(points[i],0x58):NULL):home;
        if(sectors[i] && vsc_a.sector && sectors[i]==vsc_a.sector) { /* A's, pinned */
            if(!vsc_a.point) {vsc_a.point=points[i];vsc_a.view=i;}
            sectors[i]=NULL;
        }
        if(home_native && sectors[i]==home) sectors[i]=NULL;
        own[i]=sectors[i];
        if(!sectors[i]) continue;
        for(unsigned k=0;k<VSC_ENTRIES;k++) if(vsc_entries[k].sector==sectors[i]) {
            if(!vsc_entries[k].point) {vsc_entries[k].point=points[i];vsc_entries[k].view=i;if(!i && vsc_view_entry[0]!=(int)k) ++vsc_keeps;}
            sectors[i]=NULL;break;
        }
    }
    /* A goes back to X4 when nobody is left in its sector, or when view point 1 is in it again. */
    if(vsc_a.sector && (!vsc_a.point || vsc_a.sector==home)) {vsc_a.sector=NULL;vsc_a.point=NULL;++vsc_unpins;}
    /* A view point whose sector's scene nobody holds any more and whose new sector has none: the scene goes with it. */
    for(unsigned i=1;i<view_count && i<VIEW_MAX;i++) {
        const int k=vsc_view_entry[i];
        if(!sectors[i] || k<0 || (unsigned)k>=VSC_ENTRIES || vsc_view_id[i]!=view_ids[i]) continue;
        vsc_entry_t *const e=&vsc_entries[k];int held=0;
        if(!e->sector || e->point) continue;
        for(unsigned j=0;j<VSC_ENTRIES;j++) held|=vsc_entries[j].sector==sectors[i];
        if(held) continue;
        e->point=points[i];e->view=i;e->released=0;MemoryBarrier();e->sector=sectors[i];++vsc_follows;
    }
    /* Nobody in it any more: back to the pool once empty, after the grace at the latest. */
    for(unsigned k=0;k<VSC_ENTRIES;k++) if(vsc_entries[k].sector && !vsc_entries[k].point) {
        vsc_entries[k].sector=NULL;vsc_entries[k].released=tick;++vsc_releases;
    }
    /* New sectors, in slot order, to the first free scene (B first). */
    vsc_blocked_now=0;
    for(unsigned i=0;i<view_count && i<VIEW_MAX;i++) {
        if(!sectors[i]) continue;
        int held=0;
        for(unsigned k=0;k<VSC_ENTRIES;k++) held|=vsc_entries[k].sector==sectors[i];
        if(held) continue;
        unsigned k=0;int free=0;
        while(k<VSC_ENTRIES && !(free=vsc_free(&vsc_entries[k],tick))) ++k;
        if(k==VSC_ENTRIES) {++vsc_blocked_now;continue;}
        if(free==2) ++vsc_early;
        vsc_entries[k].point=points[i];vsc_entries[k].view=i;vsc_entries[k].released=0;MemoryBarrier();vsc_entries[k].sector=sectors[i];++vsc_assigns;
    }
    if(vsc_blocked_now) ++vsc_blocked_ticks;
    vsc_view_forget();
    for(unsigned i=0;i<view_count && i<VIEW_MAX;i++) for(unsigned k=0;own[i] && k<VSC_ENTRIES;k++) if(vsc_entries[k].sector==own[i]) {
        vsc_view_entry[i]=(int)k;vsc_view_id[i]=view_ids[i];break;
    }
}
static void vsc_latch(uint64_t tick) {vsc_latch_home(tick,rc_view_sector58);}
/* The native anchor call for one held scene, when its view point's zone is not the anchor any more. */
static void vsc_anchor(vsc_entry_t *e) {
    unsigned char *scene=e->scene,*zone=rc_ancestor(e->point,0x6d);if(!scene || !zone) return;
    unsigned char *now=*(unsigned char *volatile *)(scene+0x40);if(now==zone) return;
    const unsigned char rebase=now && rc_ancestor(now,0xf)==rc_ancestor(zone,0xf);
    /* As 0x97e4xx holds the zone across the call; the scene takes its own reference, so this one is never the last. */
    volatile LONG *state=(volatile LONG *)(zone+0x44),*count=(volatile LONG *)(zone+0x40);
    InterlockedCompareExchange(state,2,1);InterlockedIncrement(count);
    void *held=zone;(vsc_anchor_native?vsc_anchor_native:(vsc_anchor_fn)(void *)(X4P(VSC_ANCHOR)))(scene,&held,rebase);
    if(!InterlockedDecrement(count)) rc_fail("scene_anchor_ref");
    ++vsc_moves;vsc_rebases+=rebase;
}
/* A is about to go to the sector `next` (another sector than its anchor's): when another latched view point is still in
 * the anchor's sector, whose bodies are in A (the table does not hold that sector), A is pinned to it instead (1). */
static int vsc_a_pin_from(void *scene,void *next) {
    unsigned char *const now=*(unsigned char *volatile *)((unsigned char*)scene+0x40);
    void *const was=now?rc_ancestor(now,0x58):NULL;
    int tabled=0;
    for(unsigned k=0;was && k<VSC_ENTRIES;k++) tabled|=vsc_entries[k].sector==was;
    for(unsigned i=1;was && next && was!=next && !tabled && i<view_count && i<VIEW_MAX;i++) {
        if(!vsc_read_ok(view_points[i],view_ids[i]) || rc_ancestor(view_points[i],0x58)!=was) continue;
        vsc_a.point=view_points[i];vsc_a.view=i;vsc_a.released=0;MemoryBarrier();vsc_a.sector=was;++vsc_pins;
        return 1;
    }
    return 0;
}
static int vsc_a_pin(void *scene,void *zone) {return vsc_a_pin_from(scene,zone?rc_ancestor(zone,0x58):NULL);}
/* The anchors of every held scene, pinned A's too; with 'latch' A at view point 1's zone while it is not pinned (and
 * pinned instead, by X4's camera call's rule, when view point 1 leaves a sector another view point stays in). */
static void vsc_anchors(void) {
    for(unsigned k=0;k<VSC_ENTRIES;k++) if(vsc_entries[k].sector && vsc_entries[k].point) vsc_anchor(&vsc_entries[k]);
    if(!vsc_a.sector && vsc_anchor_latch && vsc_a.scene && view_count && vsc_read_ok(view_points[0],view_ids[0])) {
        unsigned char *const zone=rc_ancestor(view_points[0],0x6d);
        if(zone && !vsc_a_pin(vsc_a.scene,zone)) {
            vsc_entry_t home;memset(&home,0,sizeof(home));home.scene=vsc_a.scene;home.point=view_points[0];
            const uint64_t moves=vsc_moves;vsc_anchor(&home);vsc_anchor_home+=vsc_moves-moves;
        }
    }
    if(vsc_a.sector && vsc_a.point) vsc_anchor(&vsc_a);
}
/* rc_frame, after view point 1 is latched. */
static int vsc_frame(uint64_t tick) {
    if(!vsc_created) {
        if(!vsc_create()) return 0;
        InterlockedExchange(&vsc_active,1);
    }
    vsc_latch(tick);
    vsc_anchors();
    return 1;
}
/* The view points' latch holds its refresh while the zone slot is not ours (lockstep_view_points.h view_refresh_hold): the
 * group goes in at the gate's join point after the first admitted frame, and that frame's latch came first. A hot joiner
 * keeps its own way: its admission latches without a refresh and installs the group there (lockstep_join_passes.h). */
static int vsc_refresh_hold(void) {return vsc_armed && !vsc_installed && !join_tick_base();}
/* The view points' latch, before its attention refresh (header): the table and the anchors for the view points it
 * just latched. Not before the scenes exist (the first frame's creation stays vsc_frame's) and not without view
 * point 1, whose sector is A's. */
static void vsc_before_refresh(uint64_t tick) {
    uint64_t id=0;
    if(!vsc_armed || !vsc_created || !InterlockedCompareExchange(&vsc_active,0,0) || !view_count || !view_points[0] ||
       !read_local((unsigned char*)view_points[0]+8,&id,8) || id!=view_ids[0]) return;
    vsc_latch_home(tick,rc_ancestor(view_points[0],0x58));
    vsc_anchors();
    ++vsc_pre;
}
/* X4's anchor call for a scene (0x97e4f9 in 0x97dff0: the player camera's anchor changed zone; with the context group
 * that is slot 1's ship on every client). For A: skipped while A is pinned; and when the new zone is in another
 * sector than A's anchor and another latched view point is still in that sector, whose bodies are in A (the table
 * does not hold it), A is pinned to it instead of going along. Everything else is X4's call. */
static void vsc_anchor_call(void *scene,void **zone,unsigned char rebase) {
    const vsc_anchor_fn native=vsc_anchor_native?vsc_anchor_native:(vsc_anchor_fn)(void *)(X4P(VSC_ANCHOR));
    InterlockedIncrement64(&rc_stub_calls[RC_VIEW_ANCHOR_CALL]);
    if(InterlockedCompareExchange(&vsc_active,0,0) && vsc_a.scene && scene==vsc_a.scene && zone && *zone) {
        if(vsc_a.sector) {++vsc_anchor_skips;return;}
        if(vsc_anchor_latch) {++vsc_anchor_camera;return;}   /* A goes with view point 1 on the latch (head) */
        if(vsc_a_pin(scene,*zone)) {++vsc_anchor_skips;return;}
    }
    native(scene,zone,rebase);
}
/* A is pinned elsewhere and X4 answers A for this sector (the universe player's): a table scene now, if a latched
 * view point is in the sector and a scene is free. Not in a client's own presentation scope: what a client asks for
 * its own display must not change the table. */
static void *vsc_lazy_scene(void *sector) {
    if(InterlockedCompareExchange(&pres_open,0,0)) return NULL;
    for(unsigned i=0;i<view_count && i<VIEW_MAX;i++) {
        if(!vsc_read_ok(view_points[i],view_ids[i]) || rc_ancestor(view_points[i],0x58)!=sector) continue;
        for(unsigned k=0;k<VSC_ENTRIES;k++) {
            vsc_entry_t *const e=&vsc_entries[k];
            if(!vsc_free(e,stats.issued)) continue;
            e->point=view_points[i];e->view=i;e->released=0;MemoryBarrier();e->sector=sector;++vsc_lazy;++vsc_assigns;
            vsc_anchor(e);
            return e->scene;
        }
        return NULL;
    }
    return NULL;
}
/* 'latch', A not pinned, X4 answers A for `sector`: when that is view point 1's sector now and A's anchor is still in the
 * sector it came from, where another view point stays, A is pinned there (the question of view point 1's ship at its
 * re-parent, before the latch; head). Not in a client's own presentation scope. */
static int vsc_a_pin_ask(void *sector) {
    if(!vsc_anchor_latch || vsc_a.sector || !vsc_a.scene || !sector || InterlockedCompareExchange(&pres_open,0,0) || !view_count ||
       !vsc_read_ok(view_points[0],view_ids[0]) || rc_ancestor(view_points[0],0x58)!=sector) return 0;
    if(vsc_a_pin_from(vsc_a.scene,sector)) {++vsc_pins_ask;return 1;}
    /* Nobody stays where A is anchored: A goes to view point 1's new zone now, before the body this question is for is
     * made, as X4's camera call did inside the same re-parent in 'native'. Waiting for the latch made that body (view
     * point 1's ship, and any other ship arriving with it in the same tick) in the old anchor's frame, which the latch's
     * move into another cluster does not rebase (gates agent, 3 Dec: two ships teleported into one sector at the same
     * tick, no jump gate trigger for either). */
    unsigned char *const now=*(unsigned char *volatile *)((unsigned char*)vsc_a.scene+0x40);
    if(now && rc_ancestor(now,0x58)!=sector) {
        vsc_entry_t home;memset(&home,0,sizeof(home));home.scene=vsc_a.scene;home.point=view_points[0];
        const uint64_t moves=vsc_moves;vsc_anchor(&home);vsc_anchor_ask+=vsc_moves-moves;
    }
    return 0;
}
/* X4's answer for a zone of `sector` as it would be outside the slot scope it was asked in (head); outside one: as it is. */
#define VSC_ASK_ROWS 24u
#define VSC_ASK_FRAMES 12u
typedef struct {uint64_t tick,zone,sector,own;unsigned scope,home,frames;const char *native;char cue[56];uint32_t rva[VSC_ASK_FRAMES];} vsc_ask;
static vsc_ask vsc_asks[VSC_ASK_ROWS];
static unsigned vsc_ask_count,vsc_ask_read;                         /* rows noted, rows read (the probe) */
static uint64_t vsc_id_of(const void *object) {uint64_t id=0;return object && read_local((const unsigned char*)object+8,&id,8)?id:0;}
/* A diagnostic, reads only: the first ask of each kind, slot, sector and cue, then nothing. Frame thread (a slot's scope). */
static void vsc_ask_note(void *zone,void *sector,void *scene,unsigned home) {
    const char *const cue=script_rng_current && script_rng_current->id.name[0]?script_rng_current->id.name:"-";
    const uint64_t id=vsc_id_of(sector);
    for(unsigned i=0;i<vsc_ask_count;i++)
        if(vsc_asks[i].scope==pstk_scope_slot && vsc_asks[i].home==home && vsc_asks[i].sector==id && !strncmp(vsc_asks[i].cue,cue,sizeof(vsc_asks[i].cue)-1)) return;
    if(vsc_ask_count>=VSC_ASK_ROWS) return;
    vsc_ask *const r=&vsc_asks[vsc_ask_count];memset(r,0,sizeof(*r));
    r->tick=stats.issued;r->scope=pstk_scope_slot;r->home=home;r->zone=vsc_id_of(zone);r->sector=id;
    r->native=!scene?"none":scene==vsc_a.scene?"A":scene==vsc_entries[0].scene?"B":"other";
    unsigned char *const player=pstk_scope_slot<=PILOT_SLOTS?pslots[pstk_scope_slot].player:NULL;
    r->own=player?vsc_id_of(rc_ancestor(player,0x58)):0;
    snprintf(r->cue,sizeof(r->cue),"%s",cue);
    void *at[40];const USHORT got=image?unwind_capture(0,40,at,NULL):0;
    for(unsigned i=0;i<got && r->frames<VSC_ASK_FRAMES;i++)
        if((unsigned char*)at[i]>=image && (unsigned char*)at[i]<X4P(0x1bc0000u)) r->rva[r->frames++]=(uint32_t)(X4R((uintptr_t)at[i]));
    MemoryBarrier();++vsc_ask_count;
}
/* The rows not read yet as lines, for gate.mpp_notice_rows. */
static int vsc_ask_text(char *out,size_t capacity) {
    size_t n=0;out[0]=0;
    while(vsc_ask_read<vsc_ask_count && n+360<capacity) {
        const vsc_ask *const r=&vsc_asks[vsc_ask_read++];
        n+=(size_t)snprintf(out+n,capacity-n,"VIEW_SCENE_ASK tick=%llu slot=%u kind=%s x4=%s zone=%llx sector=%llx own_sector=%llx cue=%s chain=",(unsigned long long)r->tick,r->scope,
            r->home?"home":"other",r->native,(unsigned long long)r->zone,(unsigned long long)r->sector,(unsigned long long)r->own,r->cue);
        for(unsigned i=0;i<r->frames;i++) n+=(size_t)snprintf(out+n,capacity-n,"%s%x",i?",":"",r->rva[i]);
        n+=(size_t)snprintf(out+n,capacity-n,"%s\n",r->frames?"":"-");
    }
    return (int)n;
}
static void *vsc_unscoped(void *zone,void *sector,void *scene) {
    if(pstk_scope_slot<2 || !sector || !vsc_a.scene || !view_count || !vsc_read_ok(view_points[0],view_ids[0])) return scene;
    if(vsc_home_sector(rc_ancestor(view_points[0],0x58))==sector) {
        if(scene!=vsc_a.scene) {++vsc_scoped_home;vsc_ask_note(zone,sector,scene,1);}
        return vsc_a.scene;
    }
    if(scene==vsc_a.scene) {++vsc_scoped_other;vsc_ask_note(zone,sector,scene,0);return NULL;}
    return scene;
}
/* Slot 943: the table, pinned A, then the native answer; a native B the table does not hold is no scene, and a
 * native A while A is pinned to another sector is a table scene made now, or none. */
static void *vsc_answer(void *zone,vsc_zone_fn native) {
    if(!InterlockedCompareExchange(&vsc_active,0,0)) return native(zone);
    void *sector=rc_ancestor(zone,0x58);
    for(unsigned k=0;sector && k<VSC_ENTRIES;k++) if(vsc_entries[k].sector==sector) return vsc_entries[k].scene;
    void *const pinned=vsc_a.sector;
    if(sector && pinned==sector) return vsc_a.scene;
    void *scene=vsc_unscoped(zone,sector,native(zone));
    /* No scene from X4, or its B, for a sector the table does not hold yet: a table scene now when a view point is in it
     * (head: a view point's re-parent raises its new zone's chain, and everything under it, before the latch), else none. */
    if(!scene || scene==vsc_entries[0].scene) {
        void *const made=sector?vsc_lazy_scene(sector):NULL;
        if(made) {if(scene) ++vsc_lazy_b;else ++vsc_lazy_none;}
        return made;
    }
    if(scene && !pinned && scene==vsc_a.scene && vsc_a_pin_ask(sector)) return vsc_lazy_scene(sector);
    if(scene && pinned && scene==vsc_a.scene) return sector?vsc_lazy_scene(sector):NULL;
    return scene;
}
/* The scene slot 943 answers for a zone, without changing the table (no pin, no lazy scene): the table, pinned A, X4's
 * own A or nothing (vsc_fpc_rescene). */
static void *vsc_scene_of(void *zone) {
    void *const sector=zone?rc_ancestor(zone,0x58):NULL;
    if(!sector) return NULL;
    for(unsigned k=0;k<VSC_ENTRIES;k++) if(vsc_entries[k].sector==sector) return vsc_entries[k].scene;
    if(vsc_a.sector) return vsc_a.sector==sector?vsc_a.scene:NULL;
    void *const scene=vsc_unscoped(zone,sector,(vsc_zone_native?vsc_zone_native:(vsc_zone_fn)(void *)(X4P(VSC_ZONE)))(zone));
    return scene && scene==vsc_a.scene?scene:NULL;
}
/* Before a walking update (lockstep_pilot_foot_slots.h, X4's own FPC and each walking slot's in its scope): the FPC's
 * character into the scene its player's zone answers now, when it was made in another (head). The character is
 * X4's JPH::CharacterVirtual behind the wrapper at FPC+0x270 ([wrapper]+8; 0xc3080, 0x13fbbc0): its PhysicsSystem at +0x18
 * (the scene's, scene+0x20), its inner body ID at +0x180 (-1: none; X4's settings give it no inner body shape, else
 * it stays where it is: counted). Its position comes from the FPC's pose in the update itself (0xc4820). */
#define VSC_FPC_OWNER 0x70u
#define VSC_FPC_MADE 0x81u
#define VSC_FPC_CHARACTER 0x270u
#define VSC_CV_SYSTEM 0x18u
#define VSC_CV_INNER 0x180u
#define VSC_SCENE_SYSTEM 0x20u
static void vsc_fpc_rescene(unsigned char *fpc) {
    unsigned char made=0,*owner=NULL,*wrapper=NULL,*holder=NULL,*character=NULL,*now=NULL,*system=NULL;uint32_t inner=0;
    if(!fpc || !vsc_armed || !InterlockedCompareExchange(&vsc_active,0,0) || !read_local(fpc+VSC_FPC_MADE,&made,1) || !made ||
       !read_local(fpc+VSC_FPC_CHARACTER,&wrapper,8) || !wrapper || !read_local(fpc+VSC_FPC_OWNER,&owner,8) || !owner) return;
    unsigned char *const zone=rc_ancestor(owner,0x6d),*const scene=vsc_scene_of(zone);
    if(!read_local(wrapper+8,&now,8) || now==scene) return;
    if(!scene || !read_local(scene+VSC_SCENE_SYSTEM,&system,8) || !system || !read_local(wrapper,&holder,8) || !holder ||
       !read_local(holder+8,&character,8) || !character) {InterlockedIncrement64(&vsc_fpc_none);return;}
    if(!read_local(character+VSC_CV_INNER,&inner,4) || inner!=UINT32_MAX) {InterlockedIncrement64(&vsc_fpc_inner);return;}
    memcpy(character+VSC_CV_SYSTEM,&system,8);memcpy(wrapper+8,&scene,8);
    InterlockedIncrement64(&vsc_fpc_moved);
}
/* The walking update's and the placement's read of g_PhysicsSceneA (mov rbx,[rip -> 0x38f0748], rsi = the FPC in both
 * functions): the scene of the FPC's character instead, A when it has none (head). No call, no stack: resumes at the
 * instruction after the read (test rbx,rbx). */
static unsigned vsc_fpc_frame_stub_bytes(unsigned char *p,const void *resume) {
    static const unsigned char head[]={0x48,0x8b,0x9e,0x70,0x02,0x00,0x00,   /* mov rbx,[rsi+0x270]  the character's wrapper */
                                       0x48,0x85,0xdb,0x74,0x09,             /* test rbx,rbx; jz A */
                                       0x48,0x8b,0x5b,0x08,                  /* mov rbx,[rbx+8]      its scene */
                                       0x48,0x85,0xdb,0x75,0x0d,             /* test rbx,rbx; jnz back */
                                       0x48,0xbb};                           /* A: mov rbx,&g_PhysicsSceneA */
    static const unsigned char load[]={0x48,0x8b,0x1b,0xff,0x25,0,0,0,0};   /* mov rbx,[rbx]; back: jmp [rip] */
    void *const a=X4P(VSC_SCENE_A);unsigned n=0;
    memcpy(p+n,head,sizeof(head));n+=sizeof(head);memcpy(p+n,&a,8);n+=8;memcpy(p+n,load,sizeof(load));n+=sizeof(load);
    memcpy(p+n,&resume,8);n+=8;return n;
}
static void *vsc_zone_scene(void *zone) {return vsc_answer(zone,vsc_zone_native?vsc_zone_native:(vsc_zone_fn)(void *)(X4P(VSC_ZONE)));}
static void *vsc_highway_scene(void *zone) {return vsc_answer(zone,vsc_highway_native?vsc_highway_native:(vsc_zone_fn)(void *)(X4P(VSC_HIGHWAY)));}
/* UniverseFrameUpdate's step of B, then C, D (E..). */
static void vsc_step(void *scene,double time) {
    const vsc_step_fn step=vsc_step_native?vsc_step_native:(vsc_step_fn)(void *)(X4P(VSC_STEP));
    InterlockedIncrement64(&rc_stub_calls[RC_VIEW_STEP_CALL]);
    step(scene,time);
    if(!InterlockedCompareExchange(&vsc_active,0,0)) return;
    for(unsigned i=0;i<VSC_EXTRA;i++) if(vsc_extra[i]) {step(vsc_extra[i],time);++vsc_steps;}
}
static int vsc_swap(unsigned slot,void *expected,void *value) {
    DWORD old,ignored;if(!VirtualProtect(X4P(slot),8,PAGE_READWRITE,&old)) return 0;
    void *actual=InterlockedCompareExchangePointer((void *volatile *)(X4P(slot)),value,expected);
    VirtualProtect(X4P(slot),8,old,&ignored);return actual==expected;
}
static int vsc_slots_native(void) {
    return *(void *volatile *)(X4P(VSC_ZONE_SLOT))==(void *)(X4P(VSC_ZONE)) && *(void *volatile *)(X4P(VSC_HIGHWAY_SLOT))==(void *)(X4P(VSC_HIGHWAY));
}
static int vsc_install(void) {
    if(!vsc_swap(VSC_ZONE_SLOT,X4P(VSC_ZONE),(void *)vsc_zone_scene)) return 0;
    if(!vsc_swap(VSC_HIGHWAY_SLOT,X4P(VSC_HIGHWAY),(void *)vsc_highway_scene)) {vsc_swap(VSC_ZONE_SLOT,(void *)vsc_zone_scene,X4P(VSC_ZONE));return 0;}
    vsc_installed=1;return 1;
}
static int vsc_owned(void) {
    return !vsc_installed || (*(void *volatile *)(X4P(VSC_ZONE_SLOT))==(void *)vsc_zone_scene && *(void *volatile *)(X4P(VSC_HIGHWAY_SLOT))==(void *)vsc_highway_scene);
}
static int vsc_remove(void) {
    if(!vsc_installed) return 1;
    const int zone=vsc_swap(VSC_ZONE_SLOT,(void *)vsc_zone_scene,X4P(VSC_ZONE)),highway=vsc_swap(VSC_HIGHWAY_SLOT,(void *)vsc_highway_scene,X4P(VSC_HIGHWAY));
    if(zone && highway) vsc_installed=0;
    return zone && highway;
}
static void vsc_status(char *out,size_t capacity) {
    uint64_t anchors[VSC_ENTRIES];
    for(unsigned k=0;k<VSC_ENTRIES;k++) {
        void *zone=NULL;anchors[k]=0;
        if(vsc_entries[k].scene && read_local((unsigned char*)vsc_entries[k].scene+0x40,&zone,8) && zone) read_local((unsigned char*)zone+8,&anchors[k],8);
    }
    snprintf(out,capacity,"%d,slots:%u/%u/%u,anchors:%llx/%llx/%llx,steps:%llu,moves:%llu,rebases:%llu,assigns:%llu,releases:%llu,early:%llu,blocked:%llu/%u,follows:%llu,pre:%llu/%llu,a:%u/%llu/%llu/%llu/%llu/%llu,anchor:%s/%llu/%llu,pin:%llu/%llu/%llu,fpc:%lld/%lld/%lld,lazyb:%llu/%llu,scoped:%llu/%llu",(int)vsc_active,
        vsc_entries[0].sector?vsc_entries[0].view+1u:0u,vsc_entries[1].sector?vsc_entries[1].view+1u:0u,vsc_entries[2].sector?vsc_entries[2].view+1u:0u,
        (unsigned long long)anchors[0],(unsigned long long)anchors[1],(unsigned long long)anchors[2],(unsigned long long)vsc_steps,(unsigned long long)vsc_moves,
        (unsigned long long)vsc_rebases,(unsigned long long)vsc_assigns,(unsigned long long)vsc_releases,(unsigned long long)vsc_early,(unsigned long long)vsc_blocked_ticks,vsc_blocked_now,
        (unsigned long long)vsc_follows,(unsigned long long)vsc_pre,(unsigned long long)view_refresh_holds,vsc_a.sector?vsc_a.view+1u:0u,(unsigned long long)vsc_pins,(unsigned long long)vsc_unpins,
        (unsigned long long)vsc_lazy,(unsigned long long)vsc_keeps,(unsigned long long)vsc_anchor_skips,vsc_anchor_latch?"latch":"native",
        (unsigned long long)vsc_anchor_camera,(unsigned long long)vsc_anchor_home,(unsigned long long)vsc_pins_latch,(unsigned long long)vsc_pins_ask,(unsigned long long)vsc_anchor_ask,
        (long long)vsc_fpc_moved,(long long)vsc_fpc_inner,(long long)vsc_fpc_none,(unsigned long long)vsc_lazy_b,(unsigned long long)vsc_lazy_none,
        (unsigned long long)vsc_scoped_home,(unsigned long long)vsc_scoped_other);
}
