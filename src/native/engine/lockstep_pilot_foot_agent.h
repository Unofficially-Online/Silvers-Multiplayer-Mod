/* A slot's player keeps its own crowd agent (part of lockstep_pilot_foot_body.h's room change; on with it when the pins
 * match; no stop reason of its own: without it a slot's player keeps the index X4 left it, as before).
 *
 * Found 5 Dec 2026 (rooms --apart: player 2's guide figure, X4's NPC walk to a transporter, stood still at a station
 * player 1 was not at; with both players there it walked). The crowd watch (lockstep_crowd_watch.h) showed the crowd
 * stepped with the step's dt, the agent inside its first polygon with a path of 20 polygons and a velocity of 1.15 m/s,
 * and X4's own moveAlongSurface, asked again with the update's inputs, moving it; yet the update's corridor move was
 * handed an npos at the corridor's own place (y 64.99: a player's feet) and so never moved. Someone wrote the agent's
 * npos between the integration and the corridor move of each step: player 2.
 *
 * What X4 does [F, pinned 9.00]:
 *  - A walking player is an agent of the crowd of the walkable room it stands in (Entity +0x420: its index; -1 none),
 *    so the station's people walk round it. U::Player's own update (vfunc674 0x7113e0, which the gate runs for every
 *    slot's player in its scope, lockstep_player_timer.h) keeps it there: at 0x71325d, with the index >= 0, it finds
 *    the player's walkable (0x75b5f0(player, &out, 1)), that walkable's nav helper (0x75b300) and writes the player's
 *    place (feet: minus its capsule, 0xd82750) into the agent at that index (0x1086e60: npos = place); with the index < 0
 *    it asks for one (vfunc 938, 0x55e0a0: dtCrowd::addAgent in that walkable's crowd, the entity's ID as the agent's
 *    user data, agent +0x200).
 *  - X4 moves the index along with the player: ConnectTo's Entity::vfunc624 (0x553660), when the old and the new
 *    parent lie in different walkables, takes the agent out of the old crowd (0x55deb0 -> 0x10869d0: the agent off, the
 *    index -1) and asks for one in the new (vfunc 938).
 *  - A slot's player changes rooms by the gate's own upward pointer (lockstep_pilot_foot_body.h pfbody_walk_to, the
 *    transporter, the teleports, the seats), never by ConnectTo, so its index stayed the one it got in the walkable it
 *    first stood in: its cockpit's ship. Walking out onto the dock, its Move then wrote its feet into whatever agent of
 *    the dock's crowd had that index. At a station where player 1 is, the station's people fill the first indices and
 *    one of them was dragged along with player 2 (nobody noticed); where player 1 is not, X4 makes no station people
 *    (md/npc_instantiation.xml runs for player 1's sector) and index 0 was the first agent added there: player 2's own
 *    figure, held at player 2's feet for as long as player 2 stood on that dock.
 * Here: before each Move of a slot's player (in its scope, the UI thread, on every client at the same point of the
 * frame), the agent at its index in the crowd of the walkable it now stands in must be its own (active, user data = its
 * ID). When it is not, the gate does what ConnectTo would have done: the agent it had is taken out of the crowd it was
 * added to (X4's 0x10869d0 on that walkable's helper, found by its runtime ID as 0x75b300 finds one, and only when the
 * agent there is still the player's), and the index is -1; X4's own Move then asks for an agent in the new crowd. Reads
 * of simulation state and X4's own routines only, the same on every client.
 * Status (PILOT_FOOT bodies row): agent=installed/checks/kept/stale/foreign/removed/none/faults (stale: the index named no
 * agent of the player's in its walkable's crowd; foreign: it named another entity's; removed: its old agent taken out;
 * none: no walkable or no helper where it stands). */
#define PFAGENT_INDEX 0x420u            /* Entity: its crowd agent's index (int32, -1 none) */
#define PFAGENT_ID 0x8u                 /* Component: its runtime ID */
#define PFAGENT_SIZE 0x270u             /* dtCrowdAgent */
#define PFAGENT_OWNER 0x200u            /* agent: its params' user data, the entity's ID */
#define PFAGENT_HELPER_CROWD 0x10u
#define PFAGENT_CACHE 0x6cf21f8u        /* AI::NavMeshCache * */
#define PFAGENT_CACHE_LOCK 0xa0u
#define PFAGENT_CACHE_MAP 0xd0u         /* helpers by object ID: head; root at head +8; node +8/+0x10 children, +0x20 key, +0x28 helper */
#define PFAGENT_WALKABLE 0x75b5f0u
#define PFAGENT_WALKABLE_SIZE 0x184u
#define PFAGENT_WALKABLE_SHA "c5003016ebb044f24bc33276d42569ca67c792248f9a8e11f415cb2611061658"
#define PFAGENT_HELPER 0x75b300u
#define PFAGENT_HELPER_SIZE 0xc5u
#define PFAGENT_HELPER_SHA "f287a6f384bf28749d940b4061fdd6b2631b32ed2bc6cabb24ccfd1b94f253cf"
#define PFAGENT_REMOVE 0x10869d0u
#define PFAGENT_REMOVE_SIZE 0xd1u
#define PFAGENT_REMOVE_SHA "6a68eb9a6b9a4e11d9a8711806651d273bce7647b11564036790b3680e252205"
#define PFAGENT_MOVE_PART 0x71325du     /* Player::Move: the index test, the walkable, the helper, the write, vfunc 938 */
#define PFAGENT_MOVE_PART_SIZE 0xf9u
#define PFAGENT_MOVE_PART_SHA "9d670ce6b5b8a9d16bb4bc96048929d00bf9aea26177f7e0d4c6993d15322047"
#define PFAGENT_DEPTH 64u
#define PFAGENT_AGENTS_MAX 4096
typedef void **(*pfagent_walkable_fn)(void *entity,void **out,unsigned char walkable);
typedef void *(*pfagent_helper_fn)(void *object);
typedef void **(*pfagent_remove_fn)(void *helper,void **out,int index);
static pfagent_walkable_fn pfagent_walkable;
static pfagent_helper_fn pfagent_helper;
static pfagent_remove_fn pfagent_remove;
static const unsigned char *pfagent_cache_test;   /* tests: the cache object in place of *PFAGENT_CACHE */
static struct {uint64_t walk;int32_t index;int known;} pfagent_where[PILOT_SLOTS+1];   /* where its agent was last its own */
/* The helper of the object with this runtime ID, as 0x75b300 finds it, under the cache's lock; NULL none. */
static void *pfagent_helper_of(uint64_t id) {
    const unsigned char *cache=pfagent_cache_test;
    if(!cache && !read_local(X4P(PFAGENT_CACHE),&cache,8)) return NULL;
    if(!cache || !id) return NULL;
    CRITICAL_SECTION *lock=pfagent_cache_test?NULL:(CRITICAL_SECTION*)(void*)(cache+PFAGENT_CACHE_LOCK);
    const unsigned char *head=cache+PFAGENT_CACHE_MAP,*best=head,*at=NULL;void *helper=NULL;uint64_t key=0;int ok=1;
    if(lock) EnterCriticalSection(lock);
    if(!read_local(head+8,&at,8)) ok=0;
    for(unsigned depth=0;ok && at;depth++) {
        const unsigned char *next=NULL;
        if(depth>=PFAGENT_DEPTH || !read_local(at+0x20,&key,8)) {ok=0;break;}
        if(key<id) ok=read_local(at+0x10,&next,8);
        else {best=at;ok=read_local(at+8,&next,8);}
        at=next;
    }
    /* the first node whose key is not below the ID, as 0x75b300: its helper when the key is the ID */
    if(ok && best!=head && (!read_local(best+0x20,&key,8) || key!=id || !read_local(best+0x28,&helper,8))) helper=NULL;
    if(lock) LeaveCriticalSection(lock);
    return ok && best!=head?helper:NULL;
}
/* The agent at index of a helper's crowd, when it is active and the entity's (its ID as user data). */
static int pfagent_owns(void *helper,int32_t index,uint64_t id) {
    const unsigned char *crowd=NULL,*agents=NULL;int32_t count=0;unsigned char active=0;uint64_t owner=0;
    if(!helper || index<0 || !read_local((unsigned char*)helper+PFAGENT_HELPER_CROWD,&crowd,8) || !crowd || !read_local(crowd,&count,4) ||
       !read_local(crowd+8,&agents,8) || !agents || count<0 || count>PFAGENT_AGENTS_MAX || index>=count) return 0;
    const unsigned char *agent=agents+(size_t)index*PFAGENT_SIZE;
    return read_local(agent,&active,1) && active && read_local(agent+PFAGENT_OWNER,&owner,8) && owner==id;
}
/* Before slot k's Move (lockstep_player_timer.h, in its scope): its index names its own agent where it stands, or -1. */
static void pfagent_check(unsigned k,void *self) {
    unsigned char *player=self;int32_t index=-1;uint64_t id=0;void *walk=NULL,*helper=NULL;uint64_t walk_id=0;int fault=0;
    if(!pfagent_installed || k<2 || k>PILOT_SLOTS || !player || pslots[k].player!=player) return;
    if(!read_local(player+PFAGENT_INDEX,&index,4) || !read_local(player+PFAGENT_ID,&id,8)) return;
    if(index<0) {pfagent_where[k].known=0;return;}
    InterlockedIncrement64(&pfagent_checks);
    __try {
        void **out=pfagent_walkable(player,&walk,1);
        walk=out?*out:NULL;
        helper=walk?pfagent_helper(walk):NULL;
    } __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {fault=1;}
    if(fault) {InterlockedIncrement64(&pfagent_faults);return;}
    if(walk && !read_local((unsigned char*)walk+PFAGENT_ID,&walk_id,8)) return;
    if(helper && pfagent_owns(helper,index,id)) {
        pfagent_where[k].walk=walk_id;pfagent_where[k].index=index;pfagent_where[k].known=1;
        InterlockedIncrement64(&pfagent_kept);return;
    }
    InterlockedIncrement64(&pfagent_stale);
    if(!helper) InterlockedIncrement64(&pfagent_none);
    else {
        const unsigned char *crowd=NULL,*agents=NULL;int32_t count=0;unsigned char active=0;uint64_t owner=0;
        if(read_local((unsigned char*)helper+PFAGENT_HELPER_CROWD,&crowd,8) && crowd && read_local(crowd,&count,4) && read_local(crowd+8,&agents,8) && agents &&
           index<count && read_local(agents+(size_t)index*PFAGENT_SIZE,&active,1) && active &&
           read_local(agents+(size_t)index*PFAGENT_SIZE+PFAGENT_OWNER,&owner,8) && owner!=id) InterlockedIncrement64(&pfagent_foreign);
    }
    /* ConnectTo's part (header): out of the crowd it was added to, when its agent there is still its own */
    if(pfagent_where[k].known && pfagent_where[k].index==index && pfagent_where[k].walk!=walk_id) {
        void *old=pfagent_helper_of(pfagent_where[k].walk);
        if(old && pfagent_owns(old,index,id)) {
            void *found=NULL;
            __try {pfagent_remove(old,&found,index);InterlockedIncrement64(&pfagent_removed);}
            __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {InterlockedIncrement64(&pfagent_faults);}
        }
    }
    pfagent_where[k].known=0;
    *(volatile int32_t*)(player+PFAGENT_INDEX)=-1;   /* X4's Move asks for one where it stands (vfunc 938) */
}
static void pfagent_install(int on) {
    if(on && !pfagent_installed) {
        if(!hash_ok(X4P(PFAGENT_WALKABLE),PFAGENT_WALKABLE_SIZE,PFAGENT_WALKABLE_SHA) || !hash_ok(X4P(PFAGENT_HELPER),PFAGENT_HELPER_SIZE,PFAGENT_HELPER_SHA) ||
           !hash_ok(X4P(PFAGENT_REMOVE),PFAGENT_REMOVE_SIZE,PFAGENT_REMOVE_SHA) || !hash_ok(X4P(PFAGENT_MOVE_PART),PFAGENT_MOVE_PART_SIZE,PFAGENT_MOVE_PART_SHA)) return;
        pfagent_walkable=(pfagent_walkable_fn)(void*)X4P(PFAGENT_WALKABLE);pfagent_helper=(pfagent_helper_fn)(void*)X4P(PFAGENT_HELPER);
        pfagent_remove=(pfagent_remove_fn)(void*)X4P(PFAGENT_REMOVE);
        memset(pfagent_where,0,sizeof(pfagent_where));
        pt_slot_agent=pfagent_check;pfagent_installed=1;
    } else if(!on && pfagent_installed) {
        pt_slot_agent=NULL;pfagent_installed=0;
    }
}
