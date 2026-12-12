/* lockstep_pilot_foot_doors.h: the answer about a trigger with walking slots (synthetic: X4's own test and the walking
 * slots are stood in for; the doors themselves are checked live: tools/dev/action_tests.py rooms). */
static unsigned char test_pfdoor_players[4][8];
static int test_pfdoor_calls;
static const void *test_pfdoor_at;            /* the one entity that stands at the trigger */
static unsigned test_pfdoor_walking;          /* bit k: slot k walks */
static uint64_t test_pfdoor_native(void *unused,void *entity,void *component,void *trigger) {
    (void)unused;(void)component;(void)trigger;++test_pfdoor_calls;
    return 0x1200u|(entity==test_pfdoor_at?1u:0u);
}
static unsigned char *test_pfdoor_walker(unsigned k) {return k<4 && (test_pfdoor_walking>>k&1u)?test_pfdoor_players[k]:NULL;}
static int test_pfdoor_slot(unsigned char *player,void *component,void *trigger) {return (int)(test_pfdoor_native(NULL,player,component,trigger)&1u);}
static void test_pilot_foot_doors(void) {
    const int was=pfdoor_installed;const pfdoor_present_fn native=pfdoor_native;unsigned char *(*const walker)(unsigned)=pfdoor_walker_of;
    int (*const slot_at)(unsigned char *,void *,void *)=pfdoor_slot_at;pfdoor_slot_at=test_pfdoor_slot;
    const uint64_t issued=stats.issued;
    unsigned char npc[8],door[8],box[8],box2[8];
    pfdoor_native=test_pfdoor_native;pfdoor_walker_of=test_pfdoor_walker;pfdoor_installed=1;memset(&pfdoor_last,0,sizeof(pfdoor_last));
    /* X4's own yes stands, and nobody's slot is asked then */
    stats.issued=500;test_pfdoor_walking=1u<<2;test_pfdoor_at=npc;test_pfdoor_calls=0;
    assert((pfdoor_present(NULL,npc,door,box)&0xffu)==1 && test_pfdoor_calls==1);
    /* nobody there and nobody walks: no */
    test_pfdoor_walking=0;test_pfdoor_at=NULL;test_pfdoor_calls=0;
    assert((pfdoor_present(NULL,npc,door,box)&0xffu)==0 && test_pfdoor_calls==1);
    /* slot 2 walks elsewhere, slot 3 stands at the trigger: yes, X4's upper bytes kept (the entity, slot 2, slot 3) */
    stats.issued=501;test_pfdoor_walking=(1u<<2)|(1u<<3);test_pfdoor_at=test_pfdoor_players[3];test_pfdoor_calls=0;
    const uint64_t yes=pfdoor_present(NULL,npc,door,box);
    assert((yes&0xffu)==1 && (yes&~(uint64_t)0xffu)==0x1200u && test_pfdoor_calls==3);
    /* the same trigger in the same tick (the next entity of X4's walk): the slots' answer is kept */
    test_pfdoor_calls=0;assert((pfdoor_present(NULL,npc,door,box)&0xffu)==1 && test_pfdoor_calls==1);
    /* another trigger, and the next tick: asked again */
    test_pfdoor_calls=0;assert((pfdoor_present(NULL,npc,door,box2)&0xffu)==1 && test_pfdoor_calls==3);
    stats.issued=502;test_pfdoor_at=NULL;test_pfdoor_calls=0;
    assert((pfdoor_present(NULL,npc,door,box2)&0xffu)==0 && test_pfdoor_calls==3);
    /* not installed: X4's answer alone */
    pfdoor_installed=0;stats.issued=503;test_pfdoor_at=test_pfdoor_players[2];test_pfdoor_calls=0;
    assert((pfdoor_present(NULL,npc,door,box)&0xffu)==0 && test_pfdoor_calls==1);
    /* X4's cylinder: inside the half sizes, within the radius across (outside the box), the height up and down */
    {const float box[14]={1.0f,2.0f,0.5f,0,10.0f,0.0f,-3.0f,0,0,0,0,0,1.5f,0.25f};
     const float inside[3]={10.5f,1.0f,-3.2f},across[3]={12.4f,0.0f,-3.0f},beyond[3]={12.6f,0.0f,-3.0f},above[3]={10.0f,2.3f,-3.0f},high[3]={10.0f,2.2f,-3.0f};
     assert(pfdoor_in_cylinder(inside,box) && pfdoor_in_cylinder(across,box) && !pfdoor_in_cylinder(beyond,box));
     assert(!pfdoor_in_cylinder(above,box) && pfdoor_in_cylinder(high,box));}
    pfdoor_installed=was;pfdoor_native=native;pfdoor_walker_of=walker;pfdoor_slot_at=slot_at;stats.issued=issued;memset(&pfdoor_last,0,sizeof(pfdoor_last));
    pfdoor_asks=pfdoor_slot_asks=pfdoor_opened=pfdoor_other_room=pfdoor_far=0;test_pfdoor_walking=0;test_pfdoor_at=NULL;
    puts("pilot foot doors: X4's answer, walking slots at a trigger, kept for a tick's walk PASS");
}
/* lockstep_pilot_foot_doors.h, door locks: a slot's player's records take X4's own player's 'locked' (synthetic memories
 * in X4's layout: the list at +0x8a698, nodes with the vector at +0x20, entries 0x20 apart, records 0x68 apart).
 * The case of 11 Dec: player 2's record of the Trader's Corner door locked, player 1's not. */
static int test_pflock_native_calls;
static unsigned char *test_pflock_p1;
static void test_pflock_native(void *player) {(void)player;++test_pflock_native_calls;}
static unsigned char *test_pflock_truth(void) {return test_pflock_p1;}
typedef struct {unsigned char *player,*head,*node,*vector,*entries,*records;} test_pflock_memory;
/* A player whose memory holds `rooms` entries of `per` records each: component rooms[i], connection conns[i*per+j],
 * 'locked' locks[i*per+j]. */
static test_pflock_memory test_pflock_make(unsigned rooms,unsigned per,unsigned char *const *components,unsigned char *const *conns,const unsigned char *locks) {
    test_pflock_memory m;
    m.player=calloc(1,PFLOCK_MEMORY+16);m.head=calloc(1,0x40);m.node=calloc(1,0x40);m.vector=calloc(1,0x18);
    m.entries=calloc(rooms,0x20);m.records=calloc((size_t)rooms*per,0x68);
    assert(m.player && m.head && m.node && m.vector && m.entries && m.records);
    *(unsigned char**)(m.player+PFLOCK_MEMORY)=m.head;
    *(unsigned char**)m.head=m.node;*(unsigned char**)m.node=m.head;          /* one node in the ring */
    *(unsigned char**)(m.node+0x10)=components[0];*(unsigned char**)(m.node+0x20)=m.vector;
    ((unsigned char**)m.vector)[0]=m.entries;((unsigned char**)m.vector)[1]=m.entries+0x20*rooms;
    for(unsigned i=0;i<rooms;i++) {
        unsigned char **e=(unsigned char**)(m.entries+0x20*i);
        e[0]=components[i];e[1]=m.records+0x68*per*i;e[2]=m.records+0x68*per*(i+1);
        for(unsigned j=0;j<per;j++) {
            unsigned char *r=m.records+0x68*(per*i+j);
            *(unsigned char**)r=conns[i*per+j];r[0x1c]=locks[i*per+j];r[0x10]=4;   /* at rest */
        }
    }
    return m;
}
static void test_pflock_free(test_pflock_memory *m) {free(m->player);free(m->head);free(m->node);free(m->vector);free(m->entries);free(m->records);}
static unsigned char test_pflock_locked(const test_pflock_memory *m,unsigned record) {return m->records[0x68*record+0x1c];}
static void test_pilot_foot_door_locks(void) {
    const int was=pflock_installed;const pflock_refresh_fn native=pflock_native;unsigned char *(*const truth)(void)=pflock_truth_of;
    unsigned char *const slot2=pslots[2].player,*const slot3=pslots[3].player;
    static unsigned char corner[8],booth[8],dockbay[8],c12[8],c21[8],c06[8],c32[8];
    /* player 1: the corner's door (connection12) and connection06 open, the booth's connection21 locked (an NPC rides it) */
    unsigned char *const p1_rooms[2]={corner,booth},*const p1_conns[4]={c12,c06,c21,c32};const unsigned char p1_locks[4]={0,0,1,0};
    test_pflock_memory p1=test_pflock_make(2,2,p1_rooms,p1_conns,p1_locks);
    /* player 2: the corner's door locked (stale), the booth open, and a dock bay player 1 has no copy of, locked */
    unsigned char *const p2_rooms[3]={corner,booth,dockbay},*const p2_conns[6]={c12,c06,c21,c32,c21,c32};const unsigned char p2_locks[6]={1,0,0,0,1,0};
    test_pflock_memory p2=test_pflock_make(3,2,p2_rooms,p2_conns,p2_locks);
    test_pflock_memory other=test_pflock_make(3,2,p2_rooms,p2_conns,p2_locks);
    pflock_native=test_pflock_native;pflock_truth_of=test_pflock_truth;test_pflock_p1=p1.player;
    pslots[2].player=p2.player;pslots[3].player=NULL;
    /* not installed: X4's refresh alone */
    pflock_installed=0;test_pflock_native_calls=0;pflock_updates=pflock_changed=pflock_faults=0;
    pflock_refresh(p2.player);
    assert(test_pflock_native_calls==1 && test_pflock_locked(&p2,0)==1 && pflock_updates==0);
    /* installed: player 2's corner door opens to the lock (as player 1's), the booth locks, the dock bay stays */
    pflock_installed=1;test_pflock_native_calls=0;
    pflock_refresh(p2.player);
    assert(test_pflock_native_calls==1 && pflock_updates==1 && pflock_changed==2 && pflock_faults==0);
    assert(test_pflock_locked(&p2,0)==0 && test_pflock_locked(&p2,1)==0 && test_pflock_locked(&p2,2)==1 && test_pflock_locked(&p2,3)==0);
    assert(test_pflock_locked(&p2,4)==1 && test_pflock_locked(&p2,5)==0 && p2.records[0x10]==4);
    /* again: nothing more to change */
    pflock_refresh(p2.player);
    assert(pflock_updates==2 && pflock_changed==2);
    /* player 1's lock goes (the unlock reached X4's player): player 2's follows at its next update */
    p1.records[0x68*2+0x1c]=0;pflock_refresh(p2.player);
    assert(test_pflock_locked(&p2,2)==0 && pflock_changed==3);
    /* X4's own player and a player of no slot: X4's refresh only, nothing taken */
    test_pflock_native_calls=0;p1.records[0x1c]=1;
    pflock_refresh(p1.player);pflock_refresh(other.player);
    assert(test_pflock_native_calls==2 && pflock_updates==3 && test_pflock_locked(&p1,0)==1 && test_pflock_locked(&other,0)==1 && test_pflock_locked(&other,2)==0);
    /* slot 3's player takes the lock too */
    pslots[3].player=other.player;pflock_refresh(other.player);
    assert(test_pflock_locked(&other,0)==1 && test_pflock_locked(&other,2)==0 && test_pflock_locked(&other,4)==1 && pflock_updates==4);
    /* an empty memory of X4's player: nothing taken */
    {unsigned char *const keep=*(unsigned char**)(p1.player+PFLOCK_MEMORY);*(unsigned char**)(p1.player+PFLOCK_MEMORY)=NULL;
     p2.records[0x1c]=1;pflock_refresh(p2.player);assert(test_pflock_locked(&p2,0)==1);
     *(unsigned char**)(p1.player+PFLOCK_MEMORY)=keep;}
    pslots[2].player=slot2;pslots[3].player=slot3;pflock_installed=was;pflock_native=native;pflock_truth_of=truth;
    pflock_updates=pflock_changed=pflock_faults=0;test_pflock_free(&p1);test_pflock_free(&p2);test_pflock_free(&other);
    puts("pilot foot door locks: a slot's records locked as X4's own player's (stale lock of a save mended) PASS");
}
/* The pinned image: both functions as studied, the entry's first instruction the trampoline's, the entry inside one
 * 16-byte block (pview_cas writes the jump there), and 0x73a0f0's four calls of it. */
static void test_pilot_foot_doors_native_image(const char *path) {
    unsigned char *mapped=test_pmath_map(path);
    test_pftr_end_image(mapped);   /* the transporter's effects precede carrying anyone through the booth */
    assert(hash_ok(X4B(mapped,PFDOOR_PRESENT),PFDOOR_PRESENT_SIZE,PFDOOR_PRESENT_SHA));
    assert(hash_ok(X4B(mapped,PFDOOR_PASS),PFDOOR_PASS_SIZE,PFDOOR_PASS_SHA));
    assert(!memcmp(X4B(mapped,PFDOOR_PRESENT),pfdoor_head,sizeof(pfdoor_head)) && ((PFDOOR_PRESENT+4u)&~15u)==(PFDOOR_PRESENT&~15u));
    assert(hash_ok(X4B(mapped,PFDOOR_ROOM),PFDOOR_ROOM_SIZE,PFDOOR_ROOM_SHA) && hash_ok(X4B(mapped,PFDOOR_FILTER),PFDOOR_FILTER_SIZE,PFDOOR_FILTER_SHA));
    static const unsigned calls[4]={0x73a4feu,0x73a5e0u,0x73a7f3u,0x73a89cu};
    for(unsigned i=0;i<4;i++) {
        int32_t rel=0;memcpy(&rel,X4B(mapped,calls[i])+1,4);
        assert(X4B(mapped,calls[i])[0]==0xe8 && X4REL(calls[i]+5u,rel)==PFDOOR_PRESENT);
    }
    /* the door locks' site: U::Player's update calls the memory's refresh, inside one 16-byte block, the pass next */
    {int32_t rel=0;memcpy(&rel,X4B(mapped,PFLOCK_SITE)+1,4);
     assert(X4B(mapped,PFLOCK_SITE)[0]==0xe8 && X4REL(PFLOCK_SITE+5u,rel)==PFLOCK_REFRESH && ((PFLOCK_SITE+4u)&~15u)==(PFLOCK_SITE&~15u));
     assert((((uintptr_t)X4B(mapped,PFLOCK_SITE)+4u)&~(uintptr_t)15u)==((uintptr_t)X4B(mapped,PFLOCK_SITE)&~(uintptr_t)15u));
     memcpy(&rel,X4B(mapped,PFLOCK_SITE+8u)+1,4);
     assert(X4B(mapped,PFLOCK_SITE+8u)[0]==0xe8 && X4REL(PFLOCK_SITE+13u,rel)==PFDOOR_PASS);}
    {unsigned char keep=X4B(mapped,PFDOOR_PRESENT)[0x20];X4B(mapped,PFDOOR_PRESENT)[0x20]^=1;
     assert(!hash_ok(X4B(mapped,PFDOOR_PRESENT),PFDOOR_PRESENT_SIZE,PFDOOR_PRESENT_SHA));X4B(mapped,PFDOOR_PRESENT)[0x20]=keep;}
    VirtualFree(mapped,0,MEM_RELEASE);
    printf("pinned native image pilot foot doors verified (the presence test 0x739e30 and its entry, the trigger pass 0x73a0f0 and its four calls)\n");
}
