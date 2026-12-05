/* ---- Mission offers are discovered in lockstep, by every player (armed with missions per player) ----
 * The trigger audit of 4 Dec (reports/TRIGGER-AUDIT-20261204.md, run 20261204-170506): event_player_discovered_mission_offer
 * was the only MD event the three clients did not share. Each client raised it on player 1 at its own time, when its own
 * UI listed the offers; the others never saw it. Its stock listener (md.GenericMissions OfferDiscovered) changes the
 * offer's $MinDistance, the distance at which the offer goes away again, so the offers of the clients can drift apart.
 *
 * What X4 does [F, pinned 9.00]. The offer list exports GetNumCurrentMissionOffers (0x19ab10) and GetCurrentMissionOffers
 * (0x18bd10, with showninbbs) walk the mission manager's offers (manager +0x48..+0x50, entries of 0x350 bytes; an entry
 * whose +0x2e0 is set is skipped) and ask 0x114f180(entry) whether to list it. That routine reads X4's player (the
 * universe's player, [0x3d198f8]+0x230) and:
 *   - no entry (+8 zero), or its place (+0x10) of class 0x5f whose +0x2e0 is clear: not listed;
 *   - not listed unless one of the offer's spaces (+0x20..+0x28) is an ancestor of the player (0x114f0f0);
 *   - an offer in the player's offer memory (player +0x890a0, its vtable +0x30: has) is listed; its time there is
 *     refreshed (vtable +8) when the offer is seen (0x114efd0: no place or radius, or the player within the offer's
 *     radius (+0x18) in the place's sector, class 0x58);
 *   - an offer not in memory is listed when seen, and 0x72b060(player, entry, 1) adds it to the memory and posts
 *     U::PlayerDiscoveredMissionOfferEvent (vtable 0x2baac08, the offer at +0x18) on the player: MD's
 *     event_player_discovered_mission_offer.
 * A third caller, 0xdc7903 (through 0x114f150), walks a list of its own. So a read that looks like a query changes the
 * player's memory and raises an MD event, on the client whose UI asked, at the time it asked.
 *
 * Here: the routine's entry is hooked. Outside the gate's own pass it answers the same "listed" without changing
 * anything (the checks above in X4's order, X4's own two predicates and the memory's own has): every client's menus
 * list what X4 would, from that client's view of the player. The changes happen only in the slots' pass (frame thread,
 * no scope open, every OFD_PERIOD ticks at OFD_PHASE, the same on every client): for slot 1 outside every scope (X4's
 * player is P_1), for slot k inside slot k's scope (X4's player is P_k there), X4's own routine runs for every offer the
 * list exports would ask about that client k's lists show: slot k's own and nobody's, not another slot's (the probe's
 * offer lists, native_gate_ui_replay_core.lua own_offer; mpp_slot_of of the offer's cue). So each player's offer memory
 * is that player's, and the event is posted on P_k at the same tick on every client. X4 posts it at once (0x99a3f0,
 * immediate), so its listeners on P_k run there, inside slot k's scope. The one stock listener is the offer's own
 * (md.GenericMissions OfferDiscovered, in each offer's instance, registered on its owner's player). The listeners that
 * scripts nobody owns keep on player 1 hear player 1's discoveries only: the gate's forward hands over deferred events
 * and place events, not this immediate post.
 * Behaviour change, named: an offer is discovered when its player is in its space and within its radius, checked every
 * second, not only when a menu asks (the map and the mission list asked whenever they were open).
 * Pinned (the routine, its two predicates, the memory add with the event's post); else off and the status says so.
 * Status discovery=installed/asked/own/passes/listed/refused/why. */
#define OFD_FN 0x114f180u              /* (offer entry) -> listed; changes the player's offer memory */
#define OFD_FN_SIZE 0x132u
#define OFD_FN_SHA "a6cb301e3c1dd47e84de7c38795189f1a13177f129ee1c26827623a11114fac9"
#define OFD_ANCESTOR 0x114f0f0u        /* (entry): one of the offer's spaces is an ancestor of X4's player */
#define OFD_ANCESTOR_SIZE 0x5eu
#define OFD_ANCESTOR_SHA "e666373e7cb4fae278c5f2e46f3854210593dd6735cf51411e4aee46b0e8ef0c"
#define OFD_SEEN 0x114efd0u            /* (entry): no place or radius, or X4's player within the radius in its sector */
#define OFD_SEEN_SIZE 0x11fu
#define OFD_SEEN_SHA "aa2a2bd787aa70bc7134854430e357d89ec942adcbfde1c759894961ae51826a"
#define OFD_ADD 0x72b060u              /* (player, entry, 1): into the memory, PlayerDiscoveredMissionOfferEvent posted */
#define OFD_ADD_SIZE 0xe6u
#define OFD_ADD_SHA "75c9e33ce11733528de1fc70c1e00c0da49756de4ed28535f0d98876c342953d"
#define OFD_UNIVERSE 0x3d198f8u        /* the universe; +0x230 its player (lockstep_virtual_players.h VPS_SINGLETON) */
#define OFD_PLAYER 0x230u
#define OFD_MEMORY 0x890a0u            /* the player's offer memory; its vtable +0x30: has(memory, offer ID) */
#define OFD_MEMORY_HAS 0x30u
#define OFD_IS_CLASS 0x11e8u           /* a component's vtable: IsClass(component, class) */
#define OFD_PLACE_CLASS 0x5fu
#define OFD_FLAG 0x2e0u                /* the place's flag (the routine) and the entry's (the exports skip such entries) */
#define OFD_ENTRY_VALID 0x08u
#define OFD_ENTRY_PLACE 0x10u
#define OFD_HEAD 6u                    /* mov [rsp+8],rbx; push rdi */
#define OFD_STUB 0x00u                 /* on the page: mov rax,ofd_entry; jmp rax */
#define OFD_TRAMPOLINE 0x20u           /* the entry's first two instructions, then on at +6 */
#define OFD_OFFERS_MAX 4096u
#define OFD_PERIOD 30u                 /* ticks between two passes (one second) */
#define OFD_PHASE 13u
typedef unsigned char (*ofd_fn)(void *entry);
typedef unsigned char (*ofd_has_fn)(void *memory,uint64_t id);
typedef unsigned char (*ofd_class_fn)(void *component,unsigned klass);
static const unsigned char ofd_head[OFD_HEAD]={0x48,0x89,0x5c,0x24,0x08,0x57};
static unsigned char *ofd_page;
static unsigned char ofd_patched[5];
static int ofd_installed;
static const char *ofd_why="off";
static int ofd_depth;                  /* > 0: the pass runs X4's own routine (on ofd_thread) */
static DWORD ofd_thread;
static volatile LONG64 ofd_asked,ofd_own,ofd_passes,ofd_listed_count,ofd_refused;
/* tests: in place of the trampoline and X4's two predicates */
static ofd_fn ofd_original_test,ofd_ancestor_test,ofd_seen_test;
static int ofd_frame_test=-1;          /* >= 0: pslot_frame_thread()'s answer */
static int (*ofd_scope_test)(unsigned k,int enter);   /* in place of pslot_enter / pslot_leave */

static ofd_fn ofd_original(void) {return ofd_original_test?ofd_original_test:(ofd_fn)(void *)(ofd_page+OFD_TRAMPOLINE);}
static unsigned char *ofd_player(void) {
    unsigned char *universe=NULL,*player=NULL;
    if(!read_local(X4P(OFD_UNIVERSE),&universe,8) || !universe || !read_local(universe+OFD_PLAYER,&player,8)) return NULL;
    return player;
}
/* The routine's answer without its changes: X4's checks in X4's order. */
static unsigned char ofd_listed(unsigned char *entry) {
    uint64_t valid=0;unsigned char *place=NULL;
    if(!entry || !read_local(entry+OFD_ENTRY_VALID,&valid,8) || !valid) return 0;
    if(read_local(entry+OFD_ENTRY_PLACE,&place,8) && place) {
        unsigned char *vtable=NULL;ofd_class_fn is_class=NULL;unsigned char flag=0;
        if(!read_local(place,&vtable,8) || !vtable || !read_local(vtable+OFD_IS_CLASS,&is_class,8) || !is_class) return 0;
        if(is_class(place,OFD_PLACE_CLASS) && (!read_local(place+OFD_FLAG,&flag,1) || !flag)) return 0;
    }
    if(!(ofd_ancestor_test?ofd_ancestor_test:(ofd_fn)(void *)(X4P(OFD_ANCESTOR)))(entry)) return 0;
    unsigned char *player=ofd_player();
    if(player) {
        unsigned char *memory=player+OFD_MEMORY,*vtable=NULL;ofd_has_fn has=NULL;uint64_t id=0;
        if(read_local(memory,&vtable,8) && vtable && read_local(vtable+OFD_MEMORY_HAS,&has,8) && has && read_local(entry,&id,8) &&
           has(memory,id)) return 1;
    }
    return (ofd_seen_test?ofd_seen_test:(ofd_fn)(void *)(X4P(OFD_SEEN)))(entry)?1:0;
}
static unsigned char ofd_dispatch(unsigned char *entry) {
    if(ofd_depth>0 && GetCurrentThreadId()==ofd_thread) {InterlockedIncrement64(&ofd_own);return ofd_original()(entry);}
    InterlockedIncrement64(&ofd_asked);
    return ofd_listed(entry);
}
__attribute__((noinline)) static unsigned char ofd_entry(void *entry) {return ofd_dispatch((unsigned char *)entry);}
/* Whose offer this is (lockstep_gate.c lua_mpp_owner's rule): the slot of its cue or nearest claimed ancestor, 0 nobody's. */
static unsigned (*ofd_owner_test)(uint64_t id);
static unsigned ofd_owner(const unsigned char *entry) {
    uint64_t id=0;
    if(!read_local(entry,&id,8) || !id) return 0;
    if(ofd_owner_test) return ofd_owner_test(id);
    return mpp_count || mpp_first_count?mpp_slot_of(uimis_cue(id)):0u;
}
/* X4's own routine for every offer the list exports would ask about (an entry whose +0x2e0 is set they skip) that is
 * slot k's or nobody's, for X4's player of now (slot k's); 1 when the manager's list could be read. */
static int ofd_discover_all(unsigned char *m,unsigned k) {
    unsigned char *begin=NULL,*end=NULL;
    if(!m || !read_local(m+UIMIS_OFFERS,&begin,8) || !read_local(m+UIMIS_OFFERS+8,&end,8) || !begin || end<begin) return 0;
    const size_t n=(size_t)(end-begin)/UIMIS_OFFER_SIZE;
    if(n>OFD_OFFERS_MAX) return 0;
    ofd_thread=GetCurrentThreadId();++ofd_depth;
    for(size_t i=0;i<n;i++) {
        unsigned char *entry=begin+i*UIMIS_OFFER_SIZE,flag=0;
        if(!read_local(entry+OFD_FLAG,&flag,1) || flag) continue;
        const unsigned owner=ofd_owner(entry);
        if(owner && owner!=k) continue;
        if(ofd_entry(entry)) InterlockedIncrement64(&ofd_listed_count);
    }
    --ofd_depth;
    return 1;
}
static int ofd_intact(void);
/* The slots' pass (frame thread, no scope open), at its phase: slot 1 as X4's own player, slot k inside its scope. An
 * entry that is no longer ours (rewritten by somebody else): no pass, the status says "lost" (the menus would change
 * the memory again on their own client; the pass cannot make that the same everywhere). */
static void ofd_pass(uint64_t tick) {
    unsigned char *m;
    if(!ofd_installed || !mpp_armed || tick%OFD_PERIOD!=OFD_PHASE || pstk_scope_slot || mpp_active_open || pres_open || mpp_a1_open ||
       !(ofd_frame_test>=0?ofd_frame_test:pslot_frame_thread()) || !(m=uimis_manager(UIMIS_MISSION_MANAGER))) return;
    if(!ofd_intact()) {ofd_why="lost";return;}
    for(unsigned k=1;k<=PILOT_SLOTS;k++) {
        if(k>=2 && !pslots[k].player) continue;
        if(k>=2 && !(ofd_scope_test?ofd_scope_test(k,1):pslot_enter(k))) {InterlockedIncrement64(&ofd_refused);continue;}
        if(ofd_discover_all(m,k)) InterlockedIncrement64(&ofd_passes);
        if(k>=2) {if(ofd_scope_test) ofd_scope_test(k,0);else pslot_leave(k);}
    }
}
static int ofd_pins(void) {
    return image && hash_ok(X4P(OFD_FN),OFD_FN_SIZE,OFD_FN_SHA) && !memcmp(X4P(OFD_FN),ofd_head,OFD_HEAD) &&
           hash_ok(X4P(OFD_ANCESTOR),OFD_ANCESTOR_SIZE,OFD_ANCESTOR_SHA) && hash_ok(X4P(OFD_SEEN),OFD_SEEN_SIZE,OFD_SEEN_SHA) &&
           hash_ok(X4P(OFD_ADD),OFD_ADD_SIZE,OFD_ADD_SHA);
}
static unsigned char *ofd_alloc_page(void) {
    uintptr_t at=(uintptr_t)(X4P(OFD_FN))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            uintptr_t candidate=sign<0?at-distance:at+distance;
            unsigned char *p=VirtualAlloc((void*)candidate,0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            intptr_t d=(intptr_t)p-(intptr_t)(X4P(OFD_FN));
            if(d>INT32_MIN/2 && d<INT32_MAX/2) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static int view_cas_bytes(unsigned rva,const unsigned char *expected,const unsigned char *value,unsigned n);   /* lockstep_view_points.h */
static void ofd_abs_jump(unsigned char *p,const void *target) {p[0]=0x48;p[1]=0xb8;memcpy(p+2,&target,8);p[10]=0xff;p[11]=0xe0;}
/* With missions per player (before the first tick, the frame thread). 1: the routine's entry is ours. */
static int ofd_install(void) {
    if(ofd_installed) return 1;
    if(!ofd_pins()) {ofd_why="pins";return 0;}
    if(!ofd_page && !(ofd_page=ofd_alloc_page())) {ofd_why="page";return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(ofd_page,0x1000,PAGE_READWRITE,&old)) {ofd_why="page";return 0;}
    memset(ofd_page,0xcc,0x1000);
    ofd_abs_jump(ofd_page+OFD_STUB,(const void *)ofd_entry);
    memcpy(ofd_page+OFD_TRAMPOLINE,ofd_head,OFD_HEAD);
    ofd_abs_jump(ofd_page+OFD_TRAMPOLINE+OFD_HEAD,X4P(OFD_FN)+OFD_HEAD);
    if(!VirtualProtect(ofd_page,0x1000,PAGE_EXECUTE_READ,&ignored)) {ofd_why="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),ofd_page,0x1000);
    const int32_t rel=(int32_t)((intptr_t)(ofd_page+OFD_STUB)-(intptr_t)(X4P(OFD_FN)+5));
    ofd_patched[0]=0xe9;memcpy(ofd_patched+1,&rel,4);
    ofd_asked=ofd_own=ofd_passes=ofd_listed_count=ofd_refused=0;ofd_depth=0;
    if(!view_cas_bytes(OFD_FN,ofd_head,ofd_patched,5)) {ofd_why="entry";return 0;}
    ofd_installed=1;ofd_why="-";return 1;
}
static void ofd_restore(void) {
    if(ofd_installed && view_cas_bytes(OFD_FN,ofd_patched,ofd_head,5)) {ofd_installed=0;ofd_why="off";}
    else if(ofd_installed) ofd_why="restore";
}
/* 1 while the entry is ours (or the hook is off). */
static int ofd_intact(void) {return !ofd_installed || !memcmp(X4P(OFD_FN),ofd_patched,5);}
static int ofd_status(char *out,size_t cap) {
    return snprintf(out,cap," discovery=%d/%lld/%lld/%lld/%lld/%lld/%s",ofd_installed,(long long)ofd_asked,(long long)ofd_own,
                    (long long)ofd_passes,(long long)ofd_listed_count,(long long)ofd_refused,ofd_why);
}
