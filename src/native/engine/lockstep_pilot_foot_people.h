/* A station's and a ship's people can be pointed at and clicked by every player on foot (part of
 * lockstep_pilot_foot_body.h's room change; on with it when the pin matches; no stop reason of its own: without it X4's
 * own test stands).
 *
 * The user (6 Dec, player 2 on foot in a station, the Terran cadet story): a person the mission needs could not be clicked and was not highlighted. What X4 does [F, 9.00, the same bytes in hotfix 634655]: the crosshair and the click are
 * rays into the physics scene (0x717ed0, 0x718d50). A person has a body there (NPC+0x5f0) only for them: NPC::Move
 * 0x6bc420 makes it in its first lines, when the person's attention is 10 or more (its room, or the one beside it) and
 * X4's player is on foot (the player's control position +0x6ab8 is "none", 0x6bc494), and takes it away when not. NPC::Move
 * is the simulation's, so X4's player there is player 1 on every client: with player 1 in its seat no person anywhere had a
 * body, and a player 2..N on foot pointed through all of them. Seats, doors and terminals are parts of the room or the
 * ship and have bodies of their own (player 2's click on a transporter worked in the same minute).
 * Here: the test's answer is yes too while any slot 2..N's player walks. The five bytes after the compare (0x6bc49a:
 * sete al; test al,al; inside one 16-byte block) call a stub that makes them an or with the cell pfppl_cell; the je after
 * them (0x6bc49f) reads its flags. The cell is set on the simulation thread before each person's Move
 * (lockstep_move_rng.h mrng_npc) from who walks (simulation state): the same on every client, as the bodies are. The
 * stub uses al and rcx, which the code after it loads again before it reads them.
 * Not here: who is greeted (0x6c5690 asks for X4's player too).
 * Status (the bodies row): people=installed/cell/changes of the cell. */
#define PFPPL_TEST 0x6bc494u            /* cmp [rcx+0x6ab8],eax; sete al; test al,al; je; the attention test, its jl */
#define PFPPL_TEST_SIZE 0x2eu
#define PFPPL_TEST_SHA "66cf43bd1a4ca94d5e53c851796ffd2b5617c6f8b2038120f450f408023595d7"
#define PFPPL_SITE 0x6bc49au
#define PFPPL_STUB_SIZE 16u
/* pfppl_cell (declared with the bodies' status): 1 while a slot's player walks */
static const unsigned char pfppl_original[5]={0x0f,0x94,0xc0,0x84,0xc0};   /* sete al; test al,al */
static unsigned char pfppl_patched[5];
static unsigned char *pfppl_page;
/* sete al; mov rcx,&cell; or al,[rcx]; ret: al and the zero flag as the five bytes leave them, with the cell in. */
static unsigned pfppl_write(unsigned char *p,const volatile unsigned char *cell) {
    const uint64_t at=(uint64_t)(uintptr_t)cell;unsigned n=0;
    p[n++]=0x0f;p[n++]=0x94;p[n++]=0xc0;
    p[n++]=0x48;p[n++]=0xb9;memcpy(p+n,&at,8);n+=8;
    p[n++]=0x0a;p[n++]=0x01;p[n++]=0xc3;
    return n;
}
static int pfppl_walks(void) {
    for(unsigned k=2;k<=PILOT_SLOTS;k++) if(pfdoor_walker_of(k)) return 1;
    return 0;
}
/* Before each person's Move, on the simulation thread. */
static void pfppl_refresh(void) {
    if(!pfppl_installed || GetCurrentThreadId()!=ui_thread) return;
    const unsigned char now=stats.active && pfppl_walks();
    if(now!=pfppl_cell) {pfppl_cell=now;InterlockedIncrement64(&pfppl_changes);}
}
/* ---- what X4 needs of one person, read only (gate.person_look; the test op person_look, 9 Dec) ----
 * The owner as player 1 could not talk to a story person standing next to it in a station office; no click on a person
 * reached X4's PerformAction while the transporter's and the seat's did. X4's three conditions for "Talk" on a person
 * [F, 9.00]: (1) a pick body (NPC+0x5f0), made by NPC::Move only while X4's player stands (+0x6ab8 the "none" position),
 * the person's flags +0x3d0 lack 0x200 and its attention +0x1ec is 10 or more (and its zone has a physics scene);
 * (2) a UI message for it (the target system's NPC source: the player's room and the rooms next to it); (3) its comm
 * action possible (0x72b1e0, the export CanPlayerCommTarget: the conversation manager idle, a character that talks,
 * half a second after the last conversation ended, within 16 m). This answers (1) and where the person stands against
 * this client's own player: "npc=<is U::NPC> attention= body= flags= nobody_flag= anim= parent=<its parent's ID>
 * player_parent=<the own player's> same_parent= in_player_tree=<the person's parent is an ancestor of the player>
 * foot=<the own player stands>". */
#define PFPPL_NPC_VTABLE 0x2b38a48u
#define PFPPL_ID 0x8u
#define PFPPL_PARENT 0x70u
#define PFPPL_ATTENTION 0x1ecu
#define PFPPL_FLAGS 0x3d0u
#define PFPPL_FLAG_NO_BODY 0x200u
#define PFPPL_ANIM 0x5a0u
#define PFPPL_BODY 0x5f0u
#define PFPPL_POSITION 0x6ab8u
#define PFPPL_POSITION_NONE 0x6d113d0u
#define PFPPL_DEPTH 32u
static int pfppl_look(const unsigned char *npc,const unsigned char *own,uintptr_t npc_vtable,const void *none,char *out,size_t capacity) {
    uintptr_t vt=0;int32_t attention=-1,position=-1,nobody=-1;uint32_t flags=0;unsigned char *body=NULL,*anim=NULL,*parent=NULL,*at=NULL;
    uint64_t parent_id=0,player_parent_id=0;int in_tree=0,foot=-1;
    if(!npc || !read_local(npc,&vt,8) || !read_local(npc+PFPPL_ATTENTION,&attention,4) || !read_local(npc+PFPPL_FLAGS,&flags,4) ||
       !read_local(npc+PFPPL_BODY,&body,8) || !read_local(npc+PFPPL_ANIM,&anim,8) || !read_local(npc+PFPPL_PARENT,&parent,8)) return 0;
    if(parent) (void)read_local(parent+PFPPL_ID,&parent_id,8);
    if(own) {
        unsigned char *own_parent=NULL;
        if(read_local(own+PFPPL_PARENT,&own_parent,8) && own_parent) (void)read_local(own_parent+PFPPL_ID,&player_parent_id,8);
        for(unsigned d=0,ok=read_local(own+PFPPL_PARENT,&at,8);ok && at && d<PFPPL_DEPTH;d++) {
            if(at==parent) {in_tree=1;break;}
            if(!read_local(at+PFPPL_PARENT,&at,8)) break;
        }
        if(none && read_local(own+PFPPL_POSITION,&position,4) && read_local(none,&nobody,4)) foot=position==nobody;
    }
    const int n=snprintf(out,capacity,"npc=%d attention=%d body=%d flags=0x%x nobody_flag=%d anim=%d parent=0x%llx player_parent=0x%llx "
        "same_parent=%d in_player_tree=%d foot=%d",vt==npc_vtable,(int)attention,body!=NULL,(unsigned)flags,(flags&PFPPL_FLAG_NO_BODY)!=0,anim!=NULL,
        (unsigned long long)parent_id,(unsigned long long)player_parent_id,parent && parent_id==player_parent_id && player_parent_id,in_tree,foot);
    return n>0 && (size_t)n<capacity?n:0;
}
static void pfppl_install(int on) {
    if(on && !pfppl_installed) {
        DWORD old;
        if(!pnat_base || !hash_ok(X4P(PFPPL_TEST),PFPPL_TEST_SIZE,PFPPL_TEST_SHA) || memcmp(X4B(pnat_base,PFPPL_SITE),pfppl_original,5)) return;
        if(!pfppl_page && !(pfppl_page=pslot_alloc_page())) return;
        if(!VirtualProtect(pfppl_page,PVIEW_PAGE,PAGE_READWRITE,&old)) return;
        (void)pfppl_write(pfppl_page,&pfppl_cell);
        if(!VirtualProtect(pfppl_page,PVIEW_PAGE,PAGE_EXECUTE_READ,&old)) return;
        FlushInstructionCache(GetCurrentProcess(),pfppl_page,PFPPL_STUB_SIZE);
        const int32_t rel=(int32_t)((intptr_t)pfppl_page-(intptr_t)(X4B(pnat_base,PFPPL_SITE)+5));
        pfppl_patched[0]=0xe8;memcpy(pfppl_patched+1,&rel,4);
        pfppl_cell=0;pfppl_changes=0;
        if(pview_cas(PFPPL_SITE,pfppl_original,pfppl_patched,5)) pfppl_installed=1;
    } else if(!on && pfppl_installed) {
        pfppl_cell=0;
        if(pview_cas(PFPPL_SITE,pfppl_patched,pfppl_original,5)) pfppl_installed=0;   /* the page stays: a thread may be in it */
    }
}
