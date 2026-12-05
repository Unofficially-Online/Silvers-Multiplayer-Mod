/* ---- The HUD's objects around a player 2..N on its own client (native_gate_pilot_present_hud_zone, a session default) ----
 * Report (rk9, 24 Nov, live, player 2 of a game continued from a save, x4ls host --milestone): player 2 could not target
 * ships, and the blue boxes were missing around nearby objects but shown on gates and on some objects such as the
 * mission's target ship. rk8 (a fresh session) targeted ships fine.
 *
 * What X4 does [F, X4.exe 9.00, read in the image]. The HUD's target elements are UI messages (UI::ICom::Message) that
 * the UI's message manager (CMessageManager, [0x6cf2788]; UI::CUIController::Init copies it to 0x38f4c38, where its
 * sources read it) makes from its sources. The manager keeps "the player" at +0x60 (set through 0xaea500, which tells
 * every source: their vtable slot 570 with the old player) and its sources in a map: header node at +0x20, the first
 * node at +0x40 (a node: +0 parent, +8 left, +0x10 right, the sources as a vector at +0x28..+0x30).
 * The sources of the objects in space are UI::ICom::AdjacentZoneScanner's three subclasses (BasicMessageSource,
 * FastObjectSource, PlayerCapShipSource; vtables 0x2bec628, 0x2be59a0, 0x2be7d78, each with the scanner's slot 570
 * 0xad8dc0 and 569 0xad8f00). Slot 569 (once, +0x18 the flag) runs slot 570; slot 570 moves the scanner's listeners of
 * changedzone (0x57) and changedhighwaysection (0x4b) from the old player to the manager's player and runs the rescan
 * 0xad8f30 with the thread's time (TLS +0x300). The rescan walks from the manager's player up the parents (+0x70) to
 * the first zone (IsOfClass 0x6d, vtable +0x11e8): ONE zone, kept at the scanner's +0x28; it drops the old zone and its
 * adjacent zones (zone +0xc0, kind 6) from the scanner, listens for tempzoneadded / tempzoneremoved on the new zone's
 * sector, and adds the new zone and its adjacent zones: every object in them gets its message (0xada4b0 -> 0xada9f0 ->
 * 0xada7a0), the HUD shows a target element for it while its conditions hold. The changedzone and changedhighwaysection
 * handlers (slots 114 and 118, 0xad92e0) rescan the same way. Gates and mission objectives come from other sources
 * (the points of interest, UI::ICom::MissionObjectiveScanner), which do not ask the player's zone.
 *
 * What went wrong. The manager's player is X4's own player on every client (lockstep_pilot_foot.h pfoot_k1_manager puts
 * it back every pass), and the rescan runs from X4's events on that player, outside any presentation scope: on client
 * k the scanners held slot 1's zone (and its neighbours), never slot k's. Ships around player 2 had no message, so no
 * box and nothing to target; gates and the mission's own ship kept theirs. rk8's fresh session started both players
 * 300 m apart in one zone, so player 2 saw its own surroundings; the continue put slot 1 in zone004 and slot 2 in
 * zone005 of the same sector (the save: X4's player in its ship there, slot 2's ship as saved), and player 2 flew on
 * into another system.
 *
 * Here: on client k (k = 2..N, this client's own slot), every UI frame inside its presentation scope (lockstep_pilot_
 * present.h pres_ui_move, after the scope opens, before X4's UI move): the zone of X4's player there (its parent is
 * slot k's room in the scope, so X4's own walk finds slot k's zone) is compared with each scanner's +0x28; a scanner
 * that holds another zone is rescanned by X4's own slot 570 with the manager's player as the old one (no listener
 * moves: the rescan alone). A rescan X4 makes outside the scope (slot 1's zone change) is put right at the next UI
 * frame. Only a scanner X4 has started (+0x18) and only when the manager's player is X4's own; the scanners are
 * collected first, then rescanned. The scope routes every runtime ID the rescan takes to the UI's local list
 * (lockstep_runtime_ids.h, pres_open), the thread's simulation RNG word is held around each call (pres_rng_hold),
 * and nothing of the simulation changes: the messages, their listeners and the HUD are this client's own.
 * A fault in X4's rescan ends this module on this client (faults=, the HUD as before), not the session.
 *
 * X4's own rescans from events (report 3 Dec, 0.25.2, live 3-player game 8cbc0e33, the user slot 3, player 1 parked in
 * another sector: no station or ship boxes for player 3). [F, X4.exe 9.00, read in the image] The scanner's handlers of
 * changedzone (slot 114, called by U::ChangedZoneEvent's dispatch 0x9b5020 through +0x390: listener, sender, time, new
 * zone, old zone) and changedhighwaysection (slot 118, U::ChangedHighwaySectionEvent's dispatch 0x5be230 through +0x3b0:
 * listener, sender, time) are both 0xad92e0, the rescan. The highway's update 0x5f7a50 posts changedhighwaysection to
 * X4's player ([0x3d198f8]+0x230) for ANY highway whose attention is 8 or more when the view's offset along it crosses a
 * section, with no highway in the event; stock, only the player's own highway has that attention. Here every player's
 * highway has it (native_gate_highway_players, the view points), so every client's scanners got the event whenever some
 * player flew a highway, and on client k each one rescanned to slot 1's zone outside the scope; this module put slot k's
 * zone back at the next UI frame. Every rescan removes every message and adds them again (their target elements with
 * them). The log of client 3: rescans from slot 1's zone (from=3e71c) a few times a minute from tick 38120, at 40 of 60
 * UI frames from tick 43580 to the end (45320); the HUD's target elements (HUD_BOXES links=up/down) stopped at 714/714
 * from tick 42920: from then on player 3 had no box at all. Player 1 itself rescans its own zone at every such event.
 * Here (native_gate_pilot_present_hud_zone arms it on every client): slots 114 and 118 of the four vtables point at this
 * module's handlers (compare-and-swap, checked against 0xad92e0):
 *   - on client k (k >= 2) outside its scope, with X4's own player in the manager: X4's rescan is not run (deferred=);
 *     the scope pass compares the zone as above, and a deferred section event while slot k is in a highway (class 0x33)
 *     rescans every started scanner on slot k's highway, at most once per PHZ_SECTION_PASSES UI frames (forced=);
 *   - otherwise a section event while the manager's player is not in a highway is not run (skipped=: no highway of its
 *     own moved; stock never posts it then), and everything else runs X4's handler as it was;
 *   - every handler call that runs X4's rescan holds the thread's simulation RNG word (rng= counts the calls it moved),
 *     on every client alike, so no client's choice of rescans moves the simulation: the messages, their listeners and
 *     runtime IDs are the UI's own (lockstep_runtime_ids.h view list).
 * Not covered: client 1 rescans at every section event while player 1 is in a highway, as stock does for its own.
 * Pins (refuse the arming, the probe asserts): 0xad8dc0, 0xad8f30, 0xad8f00, 0xaea500, 0xad92e0, the section event's
 * dispatch 0x5be230, the four vtables' slot 570 and slots 114/118 (0xad92e0).
 * Status in the PILOT_INPUTS present row: hud_zone=on/passes/rescans/scanners/faults/other/nozone[/zone ids before>after
 * of the last rescan], hud_events=installed/zone events/section events/deferred/skipped/forced/rng. */
#define PHZ_MANAGER 0x38f4c38u           /* the message manager as its sources read it */
#define PHZ_MANAGER_PLAYER 0x60u
#define PHZ_MAP_HEADER 0x20u             /* the manager: its sources' map, the header node */
#define PHZ_MAP_FIRST 0x40u              /* the manager: the first node (header +0x20) */
#define PHZ_NODE_PARENT 0x0u
#define PHZ_NODE_LEFT 0x8u
#define PHZ_NODE_RIGHT 0x10u
#define PHZ_NODE_BEGIN 0x28u             /* a node: its sources, begin and end */
#define PHZ_NODE_END 0x30u
#define PHZ_SCAN_SLOT 570u               /* a source's vtable +0x11d0: re-anchor and rescan */
#define PHZ_SCAN 0xad8dc0u               /* UI::ICom::AdjacentZoneScanner's slot 570 */
#define PHZ_STARTED 0x18u                /* a scanner: slot 569 ran (its flag) */
#define PHZ_ZONE 0x28u                   /* a scanner: the zone it holds */
#define PHZ_IS_CLASS 0x11e8u             /* a component's vtable: IsOfClass(int) */
#define PHZ_ZONE_CLASS 0x6d
#define PHZ_PARENT 0x70u
#define PHZ_ID 0x8u                      /* a component: its runtime ID */
#define PHZ_DEPTH 24u
#define PHZ_NODES 512u
#define PHZ_SCANNERS 64u
#define PHZ_EVENT 0xad92e0u              /* the scanner's changedzone / changedhighwaysection handler: movaps xmm1, xmm2; jmp the rescan */
#define PHZ_ZONE_SLOT 114u               /* a listener's changedzone (0x57) handler, vtable +0x390 */
#define PHZ_SECTION_SLOT 118u            /* a listener's changedhighwaysection (0x4b) handler, vtable +0x3b0 */
#define PHZ_SECTION_DISPATCH 0x5be230u   /* U::ChangedHighwaySectionEvent's dispatch: jmp [listener's vtable +0x3b0] */
#define PHZ_HIGHWAY_CLASS 0x33           /* a highway (U::Highway and every kind of it) */
#define PHZ_SECTION_PASSES 30u           /* a forced rescan on slot k's highway: at most once per this many scope passes */
#define PHZ_DEFER_ZONE 1
#define PHZ_DEFER_SECTION 2
static const struct {unsigned rva,size;const char *sha;} phz_pin_table[]={
    {0xad8dc0u,0x133u,"47b31ca32fab76d84f60e69c0a892ecf9e39d67c34e450534884f901dd338a4e"},   /* slot 570: the listeners, the rescan */
    {0xad8f30u,0x3aeu,"5f63d879e13c6ec737818503f54bbc8bee9862463179a7b878f35dd4c937f4c0"},   /* the rescan: the player's zone, +0x28 */
    {0xad8f00u,0x26u,"a26b6d913dff927c768d742f7e87f9ae5ba3bd2de03a655778725f9c314be787"},    /* slot 569: +0x18, then slot 570 */
    {0xaea500u,0x151u,"9b71ed71191fdc44740aeda13c9378871b317e07fca72bdcccba4fd738a9557d"},   /* the player setter: the map, slot 570 */
    {PHZ_EVENT,0x8u,"a527493190893b85428910e643e40b5843bcf449592fdc8a1b60187e93ad0d2d"},     /* slots 114/118: the rescan */
    {PHZ_SECTION_DISPATCH,0x13u,"16675bd192515f24e18d1fbd435b6dd0f775b4457305df0358c9a29758e6316a"}};   /* the section event to slot 118 */
#define PHZ_PIN_COUNT (sizeof(phz_pin_table)/sizeof(*phz_pin_table))
/* AdjacentZoneScanner, BasicMessageSource, FastObjectSource, PlayerCapShipSource: slot 570 is the scanner's. */
static const uint32_t phz_vtables[]={0x2beea08u,0x2bec628u,0x2be59a0u,0x2be7d78u};
#define PHZ_VTABLES (sizeof(phz_vtables)/sizeof(*phz_vtables))
static int phz_on,phz_asked;             /* armed on a client of slot 2..N; asked (gate.pilot_present_hud_zone) */
static unsigned char **phz_manager_at;   /* where the manager is read (image+PHZ_MANAGER, a test's) */
static const void *phz_scan;             /* the scanner's slot 570 (image+PHZ_SCAN, a test's) */
static unsigned phz_last_scanners;
static uint64_t phz_last_from,phz_last_to;
static volatile LONG64 phz_passes,phz_rescans,phz_faults,phz_other,phz_nozone,phz_unreadable;
/* The event handlers (slots 114/118): the vtables they are swapped in, X4's handler of each, the RNG word they hold. */
static void **phz_event_vtables[PHZ_VTABLES];
static void *phz_zone_original,*phz_section_original;
static uint64_t *(*phz_rng_word)(void);
static int phz_events_installed;
static volatile LONG phz_deferred;       /* PHZ_DEFER_*: events client k did not run outside its scope, for the next pass */
static LONG64 phz_forced_pass=-(LONG64)PHZ_SECTION_PASSES;   /* the pass of the last forced rescan on slot k's highway */
static volatile LONG64 phz_ev_zone,phz_ev_section,phz_ev_deferred,phz_ev_skipped,phz_ev_forced,phz_ev_rng;
static int phz_pins(void) {
    for(unsigned i=0;i<PHZ_PIN_COUNT;i++) if(!hash_ok(X4P(phz_pin_table[i].rva),phz_pin_table[i].size,phz_pin_table[i].sha)) {pin_failed_rva=phz_pin_table[i].rva;return 0;}
    for(unsigned i=0;i<PHZ_VTABLES;i++) {
        void *const *vtable=(void *const*)(X4P(phz_vtables[i]));
        if(vtable[PHZ_SCAN_SLOT]!=(void*)(X4P(PHZ_SCAN))) {pin_failed_rva=phz_vtables[i];return 0;}
        if(!phz_events_installed && (vtable[PHZ_ZONE_SLOT]!=(void*)(X4P(PHZ_EVENT)) || vtable[PHZ_SECTION_SLOT]!=(void*)(X4P(PHZ_EVENT)))) {pin_failed_rva=phz_vtables[i];return 0;}
    }
    phz_manager_at=(unsigned char**)(X4P(PHZ_MANAGER));phz_scan=X4P(PHZ_SCAN);
    if(!phz_events_installed) {
        for(unsigned i=0;i<PHZ_VTABLES;i++) phz_event_vtables[i]=(void**)(X4P(phz_vtables[i]));
        phz_zone_original=phz_section_original=X4P(PHZ_EVENT);phz_rng_word=vps_tls_rng;
    }
    return 1;
}
typedef unsigned char (*phz_is_class_fn)(void *component,int klass);
typedef void (*phz_scan_fn)(void *source,void *old_player);
typedef void (*phz_zone_fn)(void *listener,void *sender,double time,void *zone,void *old_zone);
typedef void (*phz_section_fn)(void *listener,void *sender,double time);
/* X4's walk in the rescan: the first zone among p and its parents; NULL none or unreadable. */
static unsigned char *phz_zone_of(unsigned char *p) {
    for(unsigned depth=0;p && depth<PHZ_DEPTH;depth++) {
        unsigned char *vtable=NULL;phz_is_class_fn is_a=NULL;
        if(!read_local(p,&vtable,8) || !vtable || !read_local(vtable+PHZ_IS_CLASS,&is_a,8) || !is_a) return NULL;
        if(is_a(p,PHZ_ZONE_CLASS)) return p;
        if(!read_local(p+PHZ_PARENT,&p,8)) return NULL;
    }
    return NULL;
}
/* The next node of the map, as 0xaea500 walks it; NULL unreadable. */
static unsigned char *phz_next(unsigned char *node) {
    unsigned char *at=NULL,*up=NULL,*left=NULL;
    if(!read_local(node+PHZ_NODE_RIGHT,&at,8)) return NULL;
    if(at) {
        for(unsigned depth=0;depth<PHZ_DEPTH;depth++) {
            if(!read_local(at+PHZ_NODE_LEFT,&left,8)) return NULL;
            if(!left) return at;
            at=left;
        }
        return NULL;
    }
    if(!read_local(node+PHZ_NODE_PARENT,&up,8) || !up) return NULL;
    for(unsigned depth=0;depth<PHZ_DEPTH;depth++) {
        if(!read_local(up+PHZ_NODE_LEFT,&left,8)) return NULL;
        if(left==node) return up;
        node=up;
        if(!read_local(node+PHZ_NODE_PARENT,&up,8) || !up) return NULL;
    }
    return NULL;
}
static uint64_t phz_id(const unsigned char *component) {uint64_t id=0;if(component) read_local(component+PHZ_ID,&id,8);return id;}
/* A component of class `klass` (X4's IsOfClass); 0 unreadable. */
static int phz_is(unsigned char *component,int klass) {
    unsigned char *vtable=NULL;phz_is_class_fn is_a=NULL;
    return component && read_local(component,&vtable,8) && vtable && read_local(vtable+PHZ_IS_CLASS,&is_a,8) && is_a && is_a(component,klass);
}
/* The manager's player, NULL none or unreadable. */
static unsigned char *phz_manager_player(void) {
    unsigned char *manager=NULL,*player=NULL;
    return phz_manager_at && read_local(phz_manager_at,&manager,8) && manager && read_local(manager+PHZ_MANAGER_PLAYER,&player,8)?player:NULL;
}
/* An event for the scanners (section: changedhighwaysection, else changedzone): 1 when X4's rescan is not to run. */
static int phz_event_skip(int section) {
    unsigned char *player=phz_manager_player(),*zone=NULL;int highway=0,fault=0;
    if(phz_on && player && player==pslot_p1 && !InterlockedCompareExchange(&pres_open,0,0)) {
        /* client k outside its scope: the rescan would take slot 1's zone; the scope pass takes slot k's */
        InterlockedOr(&phz_deferred,section?PHZ_DEFER_SECTION:PHZ_DEFER_ZONE);InterlockedIncrement64(&phz_ev_deferred);return 1;
    }
    if(!section || !player) return 0;
    __try {zone=phz_zone_of(player);highway=zone && phz_is(zone,PHZ_HIGHWAY_CLASS);}
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {fault=1;}
    if(fault || !zone || highway) return 0;   /* in a highway (or unknown): X4's rescan */
    InterlockedIncrement64(&phz_ev_skipped);return 1;
}
static uint64_t *phz_hold(uint64_t *word) {uint64_t *rng=phz_rng_word?phz_rng_word():NULL;*word=rng?*rng:0;return rng;}
static void phz_back(uint64_t *rng,uint64_t word) {if(rng && *rng!=word) {*rng=word;InterlockedIncrement64(&phz_ev_rng);}}
/* Slot 114: listener, sender, time, the new zone, the old one (U::ChangedZoneEvent's dispatch). */
static void phz_on_zone(void *listener,void *sender,double time,void *zone,void *old_zone) {
    InterlockedIncrement64(&phz_ev_zone);
    if(phz_event_skip(0)) return;
    uint64_t word=0,*rng=phz_hold(&word);
    ((phz_zone_fn)phz_zone_original)(listener,sender,time,zone,old_zone);
    phz_back(rng,word);
}
/* Slot 118: listener, sender, time (U::ChangedHighwaySectionEvent's dispatch). */
static void phz_on_section(void *listener,void *sender,double time) {
    InterlockedIncrement64(&phz_ev_section);
    if(phz_event_skip(1)) return;
    uint64_t word=0,*rng=phz_hold(&word);
    ((phz_section_fn)phz_section_original)(listener,sender,time);
    phz_back(rng,word);
}
/* Slots 114 and 118 of the four vtables to the handlers above, all or none (compare-and-swap against X4's). */
static int phz_events_install(void) {
    if(phz_events_installed) return 1;
    if(!phz_zone_original || !phz_section_original) return 0;
    unsigned done=0;
    for(;done<PHZ_VTABLES;done++) {
        void **vtable=phz_event_vtables[done];
        if(!vtable || !pnat_swap8(&vtable[PHZ_ZONE_SLOT],phz_zone_original,(void*)phz_on_zone,1)) break;
        if(!pnat_swap8(&vtable[PHZ_SECTION_SLOT],phz_section_original,(void*)phz_on_section,1)) {
            pnat_swap8(&vtable[PHZ_ZONE_SLOT],(void*)phz_on_zone,phz_zone_original,1);break;
        }
    }
    if(done==PHZ_VTABLES) {phz_events_installed=1;return 1;}
    while(done--) {
        pnat_swap8(&phz_event_vtables[done][PHZ_ZONE_SLOT],(void*)phz_on_zone,phz_zone_original,1);
        pnat_swap8(&phz_event_vtables[done][PHZ_SECTION_SLOT],(void*)phz_on_section,phz_section_original,1);
    }
    return 0;
}
static void phz_events_uninstall(void) {
    if(!phz_events_installed) return;
    for(unsigned i=0;i<PHZ_VTABLES;i++) {
        pnat_swap8(&phz_event_vtables[i][PHZ_ZONE_SLOT],(void*)phz_on_zone,phz_zone_original,1);
        pnat_swap8(&phz_event_vtables[i][PHZ_SECTION_SLOT],(void*)phz_on_section,phz_section_original,1);
    }
    phz_events_installed=0;
}
static int phz_events_intact(void) {
    if(!phz_events_installed) return 1;
    for(unsigned i=0;i<PHZ_VTABLES;i++)
        if(*(void*volatile*)&phz_event_vtables[i][PHZ_ZONE_SLOT]!=(void*)phz_on_zone || *(void*volatile*)&phz_event_vtables[i][PHZ_SECTION_SLOT]!=(void*)phz_on_section) return 0;
    return 1;
}
/* Every UI frame in this client's own presentation scope (pres_ui_move). */
static void phz_scope_pass(void) {
    unsigned char *manager=NULL,*player=NULL,*zone=NULL,*node=NULL,*scanners[PHZ_SCANNERS],*from[PHZ_SCANNERS];
    unsigned found=0,count=0;int highway=0,force=0;
    if(!phz_on || !phz_manager_at || !phz_scan || !InterlockedCompareExchange(&pres_open,0,0)) return;
    InterlockedIncrement64(&phz_passes);
    if(!read_local(phz_manager_at,&manager,8) || !manager || !read_local(manager+PHZ_MANAGER_PLAYER,&player,8)) {InterlockedIncrement64(&phz_unreadable);return;}
    if(!player || player!=pslot_p1) {InterlockedIncrement64(&phz_other);return;}   /* not X4's own player: left as it is */
    int fault=0;
    __try {zone=phz_zone_of(player);highway=zone && phz_is(zone,PHZ_HIGHWAY_CLASS);}
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {fault=1;}
    if(fault) {phz_on=0;InterlockedIncrement64(&phz_faults);return;}
    if(!zone) {InterlockedIncrement64(&phz_nozone);return;}
    /* A section event X4 did not run: slot k's own highway may have moved on (X4 rescans its player's highway at each). */
    if(InterlockedAnd(&phz_deferred,~(LONG)(PHZ_DEFER_ZONE|PHZ_DEFER_SECTION))&PHZ_DEFER_SECTION && highway) {
        if(phz_passes-phz_forced_pass>=(LONG64)PHZ_SECTION_PASSES) force=1;
        else InterlockedOr(&phz_deferred,PHZ_DEFER_SECTION);   /* later, once the interval has passed */
    }
    if(!read_local(manager+PHZ_MAP_FIRST,&node,8)) {InterlockedIncrement64(&phz_unreadable);return;}
    for(unsigned n=0;node && node!=manager+PHZ_MAP_HEADER;n++) {
        unsigned char *begin=NULL,*end=NULL;
        if(n>=PHZ_NODES || !read_local(node+PHZ_NODE_BEGIN,&begin,8) || !read_local(node+PHZ_NODE_END,&end,8) || end<begin ||
           (size_t)(end-begin)>8u*4096u) {InterlockedIncrement64(&phz_unreadable);return;}
        for(unsigned char *at=begin;at<end;at+=8) {
            unsigned char *source=NULL,*vtable=NULL,*held=NULL,started=0;const void *scan=NULL;
            if(!read_local(at,&source,8) || !source || !read_local(source,&vtable,8) || !vtable ||
               !read_local(vtable+8u*PHZ_SCAN_SLOT,&scan,8) || scan!=phz_scan) continue;
            found++;
            if(!read_local(source+PHZ_STARTED,&started,1) || !started || !read_local(source+PHZ_ZONE,&held,8) || (held==zone && !force)) continue;
            if(count<PHZ_SCANNERS) {scanners[count]=source;from[count]=held;count++;}
        }
        node=phz_next(node);
    }
    phz_last_scanners=found;
    if(force) {phz_forced_pass=phz_passes;InterlockedIncrement64(&phz_ev_forced);}
    for(unsigned i=0;i<count;i++) {
        uint64_t word=0,*rng=pres_rng_hold(&word);
        __try {((phz_scan_fn)phz_scan)(scanners[i],player);}
        __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {fault=1;}
        pres_rng_back(rng,word);
        if(fault) {phz_on=0;InterlockedIncrement64(&phz_faults);return;}
        InterlockedIncrement64(&phz_rescans);
        phz_last_from=phz_id(from[i]);phz_last_to=phz_id(zone);
    }
}
static void phz_reset(void) {
    phz_passes=phz_rescans=phz_faults=phz_other=phz_nozone=phz_unreadable=0;phz_last_scanners=0;phz_last_from=phz_last_to=0;
    phz_ev_zone=phz_ev_section=phz_ev_deferred=phz_ev_skipped=phz_ev_forced=phz_ev_rng=0;phz_deferred=0;phz_forced_pass=-(LONG64)PHZ_SECTION_PASSES;
}
static int phz_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity," hud_zone=%d/%lld/%lld/%u/%lld/%lld/%lld",phz_on,(long long)phz_passes,(long long)phz_rescans,phz_last_scanners,
                   (long long)phz_faults,(long long)phz_other,(long long)phz_nozone);
    if(n>0 && (size_t)n<capacity && phz_unreadable) n+=snprintf(out+n,capacity-(size_t)n,"/u%lld",(long long)phz_unreadable);
    if(n>0 && (size_t)n<capacity && phz_rescans) n+=snprintf(out+n,capacity-(size_t)n,"/%llx>%llx",(unsigned long long)phz_last_from,(unsigned long long)phz_last_to);
    if(n>0 && (size_t)n<capacity)
        n+=snprintf(out+n,capacity-(size_t)n," hud_events=%d%s/%lld/%lld/%lld/%lld/%lld/%lld",phz_events_installed,phz_events_intact()?"":"x",(long long)phz_ev_zone,
                    (long long)phz_ev_section,(long long)phz_ev_deferred,(long long)phz_ev_skipped,(long long)phz_ev_forced,(long long)phz_ev_rng);
    return n>0 && (size_t)n<capacity?n:0;
}
