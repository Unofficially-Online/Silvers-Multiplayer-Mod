/* lockstep_crowd_watch.h: a diagnostic, reads only (native_gate_crowd_watch = true; the pinned 9.00 build only): what X4's
 * crowd simulation does with this client's own stand-in figure while a script walks it.
 *
 * Why (5 Dec 2026). In `action_tests.py run rooms --apart` player 2's guide figure is given X4's NPC walk
 * (start_actor_walk) and stands still when player 1 is not at that station; with both players there it walks from the
 * same bay. Attention, the interior's nav mesh and X4's walk check are the same in both cases (docs/PLAYTEST.md). What
 * X4 does with a walk, read in the 9.00 image [F]:
 *  - The walker is an agent of a Detour crowd. Its NPC's movement controller (Component +0x200) is a
 *    U::CrowdAgentController (vtable 0x2ad0e30) for the walk's length: +0x70 the NPC, +0x80 the object whose interior nav
 *    helper holds the crowd. The NPC's agent index is NPC +0x420 (-1: none).
 *  - The helper: AI::NavMeshCache (*0x6cf21f8), its tree of helpers by object ID at +0xd0 (0x75b300 looks it up: root at
 *    head +8; a node's children +8 and +0x10, its key +0x20, the helper +0x28). Helper +0x10 the crowd ({int agents;
 *    agent *}), +0x18 the game time of the crowd's last update. An agent is 0x270 bytes, Detour's dtCrowdAgent with
 *    32-bit polygon references: byte 0 active, byte 1 its state (0 invalid: no place on the mesh, 1 walking, 2 on an
 *    off-mesh link), byte 2 partial (its path ends short of the target), +0x8 the path corridor (its place, 3 floats;
 *    +0x28 the number of polygons on its path), +0x30 the local boundary (to +0x164), +0x1a0 its place as integrated,
 *    +0x1d0 its velocity, +0x250 the target's state (0 none, 1 failed, 2 valid, 3 requesting, 4 and 5 waiting for the
 *    path), +0x254 the target's polygon, +0x258 its place. (The offsets below +0x250 are read off the bytes that change
 *    in a live walk: +0x164 is where the per-step timers begin, and the routine at 0x571450 clears +0x1b8, +0x250,
 *    +0x254, +0x264 and +0x268.)
 *  - The crowd is stepped by Component::Move 0x748120 of the object that has the helper (dt = now - helper +0x18, the
 *    library's update 0x151a710), the agent's step is taken over by the controller's own move (vtable slot 33, 0x5732d0;
 *    called from the NPC's Component::Move at attention 5 and up), which needs the NPC's attention at 9 or more, the
 *    helper, an active agent with a target, and casts two rays down through the zone's physics scene (slot 943) before it
 *    moves the NPC.
 * So a walk can stop in three places, and this watch tells them apart for one NPC, sampled once a step where the step's
 * display sample is taken (slot 10 of a step frame, on the MoveWorker, the simulation at rest):
 *    the crowd is not stepped         time= stays (the helper's time does not change from sample to sample);
 *    the agent has no target or died  target= / active= stay behind walking=;
 *    the crowd moves the agent and the controller does not take the step (its ray casts)
 *                                      agent= counts on (the agent's bytes change) while the figure stands.
 * Nothing is written and no X4 code is called: guarded reads only (sample_read). The tree is read without X4's lock; a
 * read that does not hold together (a node off its bounds, an agent index off the crowd) counts torn= and that sample
 * is left out.
 *
 * Status (CROWD_WATCH): on=, why= (- | off | build), samples=, figure= (samples with the figure alive), walking=
 * (its controller was the crowd agent's), ctl= (the controller's vtable RVA at the last sample, 0 none), attention=,
 * index=, body= (the NPC has its physics body), helper= (samples with the helper found), active=, target= (samples),
 * state= (the target state byte at the last sample), time= (samples at which the helper's time had changed), agent=
 * (samples at which the agent's bytes had changed), span=first..last (the changed bytes' offsets at the last change),
 * nav= (the nav object's ID), torn=; and of the agent at the last sample: st= (its state byte), walkst= (samples at which
 * it was 1, walking), partial=, npath=, at= (the corridor's place), npos=, vel=, tref= / tpos= (the target), crowd=A/N
 * (active agents of the crowd's N).
 * Synthetic test: test_lockstep_crowd_watch.h (an NPC, a controller, a tree and a crowd in owned memory). */
#ifndef LOCKSTEP_CROWD_WATCH_H
#define LOCKSTEP_CROWD_WATCH_H
#define CWATCH_CONTROLLER 0x200u         /* Component: its movement controller */
#define CWATCH_CROWD_VTABLE 0x2ad0e30u   /* U::CrowdAgentController */
#define CWATCH_CTL_NAV 0x80u             /* the controller: the object whose interior nav helper holds the crowd */
#define CWATCH_ID 0x8u                   /* Component: its ID */
#define CWATCH_ATTENTION 0x1ecu
#define CWATCH_AGENT 0x420u              /* NPC: its crowd agent's index (int32), -1 none */
#define CWATCH_BODY 0x5f0u               /* NPC: its physics body record (made while X4's own player is on foot) */
#define CWATCH_CACHE 0x6cf21f8u          /* AI::NavMeshCache * */
#define CWATCH_CACHE_MAP 0xd0u           /* the helpers by object ID: the tree's head */
#define CWATCH_NODE_LEFT 0x8u
#define CWATCH_NODE_RIGHT 0x10u
#define CWATCH_NODE_KEY 0x20u
#define CWATCH_NODE_HELPER 0x28u
#define CWATCH_HELPER_CROWD 0x10u
#define CWATCH_HELPER_TIME 0x18u
#define CWATCH_AGENT_SIZE 0x270u
#define CWATCH_AGENT_TARGET 0x250u
#define CWATCH_AGENT_STATE 0x1u          /* 0 invalid, 1 walking, 2 off-mesh */
#define CWATCH_AGENT_PARTIAL 0x2u
#define CWATCH_AGENT_AT 0x8u             /* the corridor's place (3 floats) */
#define CWATCH_AGENT_NPATH 0x28u         /* polygons on its path (int32) */
#define CWATCH_AGENT_NPOS 0x1a0u         /* its place as integrated (3 floats) */
#define CWATCH_AGENT_VEL 0x1d0u          /* its velocity (3 floats) */
#define CWATCH_AGENT_TREF 0x254u         /* the target's polygon (uint32) */
#define CWATCH_AGENT_TPOS 0x258u         /* the target's place (3 floats) */
#define CWATCH_DEPTH 64u                 /* the tree's depth at most */
#define CWATCH_AGENTS_MAX 4096           /* a crowd's agents at most (a read that says more is torn) */
static int cwatch_on;
static const char *cwatch_why="off";
static unsigned char *(*cwatch_figure)(void);        /* NULL: ffig_own_component (tests set their own) */
static const unsigned char *cwatch_cache_test;        /* tests: the cache object in place of *CWATCH_CACHE */
static const void *cwatch_vtable_test;                /* tests: the crowd controller's vtable */
static uint64_t cwatch_samples,cwatch_figures,cwatch_walking,cwatch_helpers,cwatch_active,cwatch_target,cwatch_time_changes,
                cwatch_agent_changes,cwatch_torn,cwatch_nav_id;
static uint32_t cwatch_ctl_rva;
static int32_t cwatch_attention,cwatch_index;
static unsigned cwatch_state,cwatch_body,cwatch_span_first,cwatch_span_last;
static uint64_t cwatch_last_time;static int cwatch_have_time,cwatch_have_agent;
static uint64_t cwatch_walk_state;static unsigned cwatch_agent_state,cwatch_partial,cwatch_crowd_active;static int32_t cwatch_npath,cwatch_crowd_size;static uint32_t cwatch_tref;
static float cwatch_at[3],cwatch_npos[3],cwatch_vel[3],cwatch_tpos[3];
static unsigned char cwatch_agent_was[CWATCH_AGENT_SIZE];
/* The step's detail (5 Dec, second pass): what Detour's update had to work with at the last sample. The crowd's dt is
 * read off the agent's own timers, which the update advances by its dt (+0x164 the topology timer, +0x26c the replan
 * timer: dtCrowd::checkPathValidity 0x151a100 adds dt to +0x26c for every walking agent), and off the helper's clock
 * (helper +0x18 = the TLS game time of the thread that stepped it, set right after the update, 0x748120); the game's
 * own clock (GAME_RVA) for the step. The corridor's first polygons and the query filter tell a wall from a filtered
 * neighbour: navquery = crowd +0x13c8 (its +0 the dtNavMesh: +0x30 max tiles, +0x50 tiles of 0x68 bytes, +0x58/0x5c/
 * 0x60 salt/tile/poly bits; a tile: +0 salt, +8 header (+0x18 polygons), +0x10 polys of 0x20 bytes (+0 first link,
 * +4 verts[6], +0x10 neis[6], +0x1c flags, +0x1e vertex count), +0x18 verts, +0x20 links of 0xc (+0 ref, +4 next,
 * +8 edge)); filter = crowd +0x380 + type*0x104 (+0x100 include, +0x102 exclude flags). */
static double cwatch_htime,cwatch_hdt,cwatch_game,cwatch_gdt,cwatch_tls;static float cwatch_topo,cwatch_replan,cwatch_dtopo,cwatch_dreplan;
static float cwatch_dvel[3],cwatch_nvel[3],cwatch_corner[3],cwatch_params[3];static int32_t cwatch_ncorners,cwatch_nsegs,cwatch_nneis;
static unsigned cwatch_cflags,cwatch_uflags,cwatch_qf,cwatch_incl,cwatch_excl;static uint32_t cwatch_path[2];static int cwatch_inpoly;
static char cwatch_poly[2][24];
/* The corridor's move as X4's update makes it, asked again at the sample (pinned image only; native_gate_crowd_watch): the
 * library's moveAlongSurface 0x15138a0 (navquery, path[0], the corridor's place, npos + vel * dt, the filter, result,
 * visited[16], &n, 16), as dtPathCorridor::movePosition 0x151c320 calls it, under the helper's lock (+0x20, try only).
 * Its only side effect is the query's own scratch node pool, cleared at the start of every query, so the world does
 * not change. And poly0's corners (x, z). */
#define CWATCH_MOVE_ALONG 0x15138a0u
typedef uint32_t (*cwatch_mas_fn)(void *,uint32_t,const float *,const float *,const void *,float *,uint32_t *,int *,int);
static uint32_t cwatch_mas_status;static float cwatch_mas_end[3],cwatch_mas_res[3];static int cwatch_mas_n,cwatch_mas_asked;static uint32_t cwatch_mas_vis[4];
static char cwatch_verts[160];
static cwatch_mas_fn cwatch_mas_test;
/* The update's own corridor move, watched (5 Dec, third pass; pinned 9.00 only, with the watch): the call of
 * dtPathCorridor::movePosition 0x151c320 inside dtCrowd::update (0x151bdbd: rcx the agent's corridor (agent +8), rdx its
 * npos, r8 the navquery, r9 the filter; its only call) enters through a stub on a page of the watch's own; for the watched agent it notes
 * npos as the update hands it over, the corridor's place before and after, and the answer. Nothing is changed: the call
 * is X4's, with X4's arguments. */
#define CWATCH_MOVE_POS 0x151c320u
#define CWATCH_UPDATE 0x151a710u
#define CWATCH_UPDATE_SHA "02d8d155dc19a8b9ac61373ff0d7b52cb36c50bbaf79392851fbc0abad7349c8"
#define CWATCH_MOVE_POS_SHA "6382b84779e2fdd7dce2167026efb0c80cb859f23bab938d0a4efabae64ce75f"
typedef uint64_t (*cwatch_mp_fn)(void *,float *,void *,void *);
static unsigned char *cwatch_page;static unsigned char cwatch_site_patched[5];static int cwatch_site_in,cwatch_site_tried,cwatch_site_why;
static unsigned char *volatile cwatch_agent_at;           /* the watched agent (the last sample's), NULL none */
static volatile LONG64 cwatch_mp_calls,cwatch_mp_mine,cwatch_mp_fail,cwatch_mp_stuck;
static float cwatch_mp_in[3],cwatch_mp_before[3],cwatch_mp_after[3];static uint64_t cwatch_mp_answer;static uint64_t cwatch_mp_tick;
static uint64_t cwatch_move_call(void *corridor,float *npos,void *query,void *filter) {
    cwatch_mp_fn original=(cwatch_mp_fn)(void*)(cwatch_page+0x20);   /* the trampoline: X4's first 11 bytes, then X4's rest */
    unsigned char *mine=cwatch_agent_at;
    InterlockedIncrement64(&cwatch_mp_calls);
    if(!mine || (unsigned char*)corridor!=mine+CWATCH_AGENT_AT) return original(corridor,npos,query,filter);
    float in[3],before[3],after[3];memcpy(in,npos,12);memcpy(before,corridor,12);
    const uint64_t answer=original(corridor,npos,query,filter);
    memcpy(after,corridor,12);
    memcpy(cwatch_mp_in,in,12);memcpy(cwatch_mp_before,before,12);memcpy(cwatch_mp_after,after,12);cwatch_mp_answer=answer;cwatch_mp_tick=stats.issued;
    InterlockedIncrement64(&cwatch_mp_mine);
    if(!(answer&0xff)) InterlockedIncrement64(&cwatch_mp_fail);
    else if(!memcmp(before,after,12)) InterlockedIncrement64(&cwatch_mp_stuck);
    return answer;
}
/* movePosition's entry (its only caller is the update): push rbx; push r15; sub rsp,0x118 (11 bytes) are moved to a
 * trampoline on the watch's page and the entry jumps (rel32, 5 bytes, one 16-byte block: one CAS) to the stub. */
static const unsigned char cwatch_entry[11]={0x40,0x53,0x41,0x57,0x48,0x81,0xec,0x18,0x01,0x00,0x00};
static int cwatch_site_install(void) {
    if(cwatch_site_in) return 1;
    if(x4_build) {cwatch_site_why=1;return 0;}
    if(!image || !pnat_base) {cwatch_site_why=2;return 0;}
    if(!hash_ok(X4P(CWATCH_UPDATE),0x18de,CWATCH_UPDATE_SHA)) {cwatch_site_why=3;return 0;}
    if(!hash_ok(X4P(CWATCH_MOVE_POS),0x38c,CWATCH_MOVE_POS_SHA)) {cwatch_site_why=4;return 0;}
    if(memcmp(X4P(CWATCH_MOVE_POS),cwatch_entry,11)) {cwatch_site_why=6;return 0;}
    if(!cwatch_page && !(cwatch_page=pslot_alloc_page())) {cwatch_site_why=5;return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(cwatch_page,PVIEW_PAGE,PAGE_READWRITE,&old)) {cwatch_site_why=5;return 0;}
    pview_abs_jump(cwatch_page,(const void*)cwatch_move_call);
    memcpy(cwatch_page+0x20,cwatch_entry,11);pview_abs_jump(cwatch_page+0x20+11,(const void*)X4P(CWATCH_MOVE_POS+11));
    if(!VirtualProtect(cwatch_page,PVIEW_PAGE,PAGE_EXECUTE_READ,&ignored)) {cwatch_site_why=5;return 0;}
    FlushInstructionCache(GetCurrentProcess(),cwatch_page,PVIEW_PAGE);
    const int32_t rel=(int32_t)((intptr_t)cwatch_page-(intptr_t)(X4P(CWATCH_MOVE_POS)+5));
    cwatch_site_patched[0]=0xe9;memcpy(cwatch_site_patched+1,&rel,4);
    if(!pview_cas(CWATCH_MOVE_POS,cwatch_entry,cwatch_site_patched,5)) {cwatch_site_why=7;return 0;}
    cwatch_site_in=1;cwatch_site_why=0;return 1;
}
static void cwatch_site_uninstall(void) {
    if(cwatch_site_in && pview_cas(CWATCH_MOVE_POS,cwatch_site_patched,cwatch_entry,5)) cwatch_site_in=0;
}
static void cwatch_poly_note(const unsigned char *crowd,uint32_t ref,unsigned incl,unsigned excl,const float *at,char *out,size_t cap,int *inside) {
    const unsigned char *query=NULL,*mesh=NULL,*tiles=NULL,*tile=NULL,*polys=NULL,*verts=NULL,*links=NULL,*header=NULL;
    uint32_t maxtiles=0,saltbits=0,tilebits=0,polybits=0,salt=0,firstlink=0,npolys=0;unsigned char poly[0x20];
    snprintf(out,cap,"-");if(inside) *inside=-1;
    if(!ref) return;
    if(!sample_read(crowd+0x13c8,&query,8) || !query || !sample_read(query,&mesh,8) || !mesh || !sample_read(mesh+0x30,&maxtiles,4) ||
       !sample_read(mesh+0x50,&tiles,8) || !sample_read(mesh+0x58,&saltbits,4) || !sample_read(mesh+0x5c,&tilebits,4) || !sample_read(mesh+0x60,&polybits,4) ||
       !tiles || tilebits>31 || polybits>31 || saltbits>31) {snprintf(out,cap,"?");return;}
    const uint32_t it=(ref>>polybits)&((1u<<tilebits)-1u),ip=ref&((1u<<polybits)-1u),rs=(ref>>(polybits+tilebits))&((1u<<saltbits)-1u);
    if(it>=maxtiles) {snprintf(out,cap,"tile");return;}
    tile=tiles+(size_t)it*0x68;
    if(!sample_read(tile,&salt,4) || !sample_read(tile+8,&header,8) || !sample_read(tile+0x10,&polys,8) || !sample_read(tile+0x18,&verts,8) || !sample_read(tile+0x20,&links,8)) {snprintf(out,cap,"?");return;}
    if(salt!=rs || !header) {snprintf(out,cap,"salt");return;}
    if(!sample_read(header+0x18,&npolys,4) || ip>=npolys || !polys || !sample_read(polys+(size_t)ip*0x20,poly,0x20)) {snprintf(out,cap,"poly");return;}
    uint16_t flags=0,neis[6];memcpy(&flags,poly+0x1c,2);memcpy(neis,poly+0x10,12);memcpy(&firstlink,poly,4);
    const unsigned nv=poly[0x1e]>6?6:poly[0x1e];
    /* per edge: w a wall, i/I an inner neighbour (I: the filter refuses it), e/E a tile border with a link (E: refused), x one without */
    char edges[8];unsigned n=0;
    for(unsigned j=0;j<nv;j++) {
        const uint16_t ne=neis[j];char c='w';
        if(ne&0x8000) {
            c='x';uint32_t k=firstlink;
            for(unsigned guard=0;k!=0xffffffffu && links && guard<64;guard++) {
                unsigned char link[12];uint32_t lref=0,next=0;
                if(!sample_read(links+(size_t)k*12,link,12)) break;
                memcpy(&lref,link,4);memcpy(&next,link+4,4);
                if(link[8]==j && lref) {
                    const uint32_t lt=(lref>>polybits)&((1u<<tilebits)-1u),lp=lref&((1u<<polybits)-1u);const unsigned char *lpolys=NULL;uint16_t lf=0;
                    c='e';
                    if(lt<maxtiles && sample_read(tiles+(size_t)lt*0x68+0x10,&lpolys,8) && lpolys && sample_read(lpolys+(size_t)lp*0x20+0x1c,&lf,2) && (!(lf&incl) || (lf&excl))) c='E';
                    break;
                }
                k=next;
            }
        } else if(ne) {
            uint16_t nf=0;c='i';
            if(sample_read(polys+(size_t)(ne-1)*0x20+0x1c,&nf,2) && (!(nf&incl) || (nf&excl))) c='I';
        }
        edges[n++]=c;
    }
    edges[n]=0;
    if(inside && at && verts && nv>=3) {   /* the corridor's place in the polygon, 2D (x, z) as Detour tests it */
        float v[6][3];int ok=1,in=0;uint16_t idx[6];memcpy(idx,poly+4,12);
        for(unsigned j=0;j<nv && ok;j++) ok=sample_read(verts+(size_t)idx[j]*12,v[j],12);
        if(ok) {for(unsigned i=0,j=nv-1;i<nv;j=i++) if(((v[i][2]>at[2])!=(v[j][2]>at[2])) && (at[0]<(v[j][0]-v[i][0])*(at[2]-v[i][2])/(v[j][2]-v[i][2])+v[i][0])) in=!in;*inside=in;
                size_t w=0;cwatch_verts[0]=0;
                for(unsigned j=0;j<nv && w<sizeof(cwatch_verts)-24;j++) w+=(size_t)snprintf(cwatch_verts+w,sizeof(cwatch_verts)-w,"%s%.3f,%.3f",j?";":"",(double)v[j][0],(double)v[j][2]);}
    }
    snprintf(out,cap,"%x:%s",(unsigned)flags,edges);
}
static void cwatch_reset(void) {
    cwatch_samples=cwatch_figures=cwatch_walking=cwatch_helpers=cwatch_active=cwatch_target=cwatch_time_changes=cwatch_agent_changes=cwatch_torn=cwatch_nav_id=0;
    cwatch_ctl_rva=0;cwatch_attention=0;cwatch_index=-1;cwatch_state=cwatch_body=cwatch_span_first=cwatch_span_last=0;
    cwatch_last_time=0;cwatch_have_time=cwatch_have_agent=0;
    cwatch_walk_state=0;cwatch_agent_state=cwatch_partial=cwatch_crowd_active=0;cwatch_npath=cwatch_crowd_size=0;cwatch_tref=0;
    memset(cwatch_at,0,sizeof(cwatch_at));memset(cwatch_npos,0,sizeof(cwatch_npos));
    cwatch_htime=cwatch_hdt=cwatch_game=cwatch_gdt=cwatch_tls=0;cwatch_topo=cwatch_replan=cwatch_dtopo=cwatch_dreplan=0;cwatch_ncorners=cwatch_nsegs=cwatch_nneis=0;
    cwatch_cflags=cwatch_uflags=cwatch_qf=cwatch_incl=cwatch_excl=0;cwatch_path[0]=cwatch_path[1]=0;cwatch_inpoly=-1;cwatch_verts[0]=0;cwatch_mas_asked=0;cwatch_mas_status=0;cwatch_mas_n=-1;strcpy(cwatch_poly[0],"-");strcpy(cwatch_poly[1],"-");
    memset(cwatch_dvel,0,sizeof(cwatch_dvel));memset(cwatch_nvel,0,sizeof(cwatch_nvel));memset(cwatch_corner,0,sizeof(cwatch_corner));memset(cwatch_params,0,sizeof(cwatch_params));memset(cwatch_vel,0,sizeof(cwatch_vel));memset(cwatch_tpos,0,sizeof(cwatch_tpos));
}
/* gate.crowd_watch(on): 1 armed or already as asked; 0 refused (another build than the pinned 9.00: the offsets above
 * are that image's). */
static int cwatch_arm(int on) {
    if(on!=0 && on!=1) return 0;
    if(on && x4_build && !cwatch_cache_test) {cwatch_why="build";return 0;}
    if(on && !cwatch_on) cwatch_reset();
    if(!on) {cwatch_agent_at=NULL;cwatch_site_uninstall();cwatch_site_tried=0;}
    cwatch_on=on;cwatch_why=on?"-":"off";
    return 1;
}
/* The helper of the object with this ID, as 0x75b300 finds it (pure reads); NULL none, and *torn when a read failed. */
static const unsigned char *cwatch_helper(const unsigned char *cache,uint64_t id,int *torn) {
    const unsigned char *head=cache+CWATCH_CACHE_MAP,*best=head,*at=NULL,*helper=NULL;uint64_t key=0;
    *torn=0;
    if(!sample_read(head+CWATCH_NODE_LEFT,&at,8)) {*torn=1;return NULL;}
    for(unsigned depth=0;at;depth++) {
        const unsigned char *next=NULL;
        if(depth>=CWATCH_DEPTH || !sample_read(at+CWATCH_NODE_KEY,&key,8)) {*torn=1;return NULL;}
        if(key<id) {if(!sample_read(at+CWATCH_NODE_RIGHT,&next,8)) {*torn=1;return NULL;}}
        else {best=at;if(!sample_read(at+CWATCH_NODE_LEFT,&next,8)) {*torn=1;return NULL;}}
        at=next;
    }
    if(best==head) return NULL;
    if(!sample_read(best+CWATCH_NODE_KEY,&key,8) || !sample_read(best+CWATCH_NODE_HELPER,&helper,8)) {*torn=1;return NULL;}
    return id<key?NULL:helper;
}
/* Once a step (lockstep_render_display.h, rdisp_sample in a step frame; the MoveWorker, the simulation at rest). */
static void cwatch_sample(void) {
    if(!cwatch_on) return;
    /* the corridor move's watch goes in at the first sample (the MoveWorker, the simulation at rest; best effort: site=0) */
    if(!cwatch_site_in && !cwatch_cache_test && cwatch_site_tried<100 && cwatch_samples%30==0) {++cwatch_site_tried;cwatch_site_install();}
    ++cwatch_samples;
    unsigned char *npc=cwatch_figure?cwatch_figure():ffig_own_component();
    const unsigned char *ctl=NULL,*nav=NULL,*cache=cwatch_cache_test,*crowd=NULL,*agents=NULL;const void *vt=NULL;
    cwatch_ctl_rva=0;cwatch_index=-1;cwatch_state=0;cwatch_body=0;
    if(!npc) return;
    ++cwatch_figures;
    const unsigned char *body=NULL;
    if(!sample_read(npc+CWATCH_ATTENTION,&cwatch_attention,4) || !sample_read(npc+CWATCH_AGENT,&cwatch_index,4) || !sample_read(npc+CWATCH_BODY,&body,8) ||
       !sample_read(npc+CWATCH_CONTROLLER,&ctl,8)) {++cwatch_torn;return;}
    cwatch_body=body!=NULL;
    if(!ctl) return;
    if(!sample_read(ctl,&vt,8)) {++cwatch_torn;return;}
    const void *crowd_vt=cwatch_vtable_test?cwatch_vtable_test:(const void*)(X4P(CWATCH_CROWD_VTABLE));
    cwatch_ctl_rva=cwatch_vtable_test?(vt==crowd_vt?CWATCH_CROWD_VTABLE:1u):(const unsigned char*)vt>=image && (const unsigned char*)vt<X4P(0x6fa9000)?(uint32_t)(X4R(vt)):0xffffffffu;
    if(vt!=crowd_vt) return;
    ++cwatch_walking;
    if(!sample_read(ctl+CWATCH_CTL_NAV,&nav,8) || !nav || !sample_read(nav+CWATCH_ID,&cwatch_nav_id,8)) {++cwatch_torn;return;}
    if(!cache && (!sample_read(X4P(CWATCH_CACHE),&cache,8) || !cache)) {++cwatch_torn;return;}
    int torn=0;const unsigned char *helper=cwatch_helper(cache,cwatch_nav_id,&torn);
    if(torn) {++cwatch_torn;return;}
    if(!helper) return;
    uint64_t time=0;int32_t count=0;
    if(!sample_read(helper+CWATCH_HELPER_TIME,&time,8) || !sample_read(helper+CWATCH_HELPER_CROWD,&crowd,8)) {++cwatch_torn;return;}
    ++cwatch_helpers;
    if(cwatch_have_time && time!=cwatch_last_time) ++cwatch_time_changes;
    cwatch_last_time=time;cwatch_have_time=1;
    if(!crowd) return;
    if(!sample_read(crowd,&count,4) || !sample_read(crowd+8,&agents,8) || count<0 || count>CWATCH_AGENTS_MAX) {++cwatch_torn;return;}
    if(cwatch_index<0 || cwatch_index>=count || !agents) return;
    unsigned char now[CWATCH_AGENT_SIZE];
    if(!sample_read(agents+(size_t)cwatch_index*CWATCH_AGENT_SIZE,now,sizeof(now))) {++cwatch_torn;return;}
    cwatch_agent_at=(unsigned char*)agents+(size_t)cwatch_index*CWATCH_AGENT_SIZE;
    if(now[0]) ++cwatch_active;
    cwatch_agent_state=now[CWATCH_AGENT_STATE];cwatch_partial=now[CWATCH_AGENT_PARTIAL];
    if(now[0] && cwatch_agent_state==1) ++cwatch_walk_state;
    memcpy(cwatch_at,now+CWATCH_AGENT_AT,12);memcpy(&cwatch_npath,now+CWATCH_AGENT_NPATH,4);memcpy(cwatch_npos,now+CWATCH_AGENT_NPOS,12);
    memcpy(cwatch_vel,now+CWATCH_AGENT_VEL,12);memcpy(&cwatch_tref,now+CWATCH_AGENT_TREF,4);memcpy(cwatch_tpos,now+CWATCH_AGENT_TPOS,12);
    {   double h=0,g=0;float topo=0,replan=0;memcpy(&h,&time,8);
        if(!cwatch_cache_test) {void **tls=*(void***)((unsigned char*)NtCurrentTeb()+0x58);unsigned char *b=tls?(unsigned char*)tls[0]:NULL;
                                g=*(volatile double*)(X4P(GAME_RVA));if(!b || !b[0x10] || !sample_read(b+0x300,&cwatch_tls,8)) cwatch_tls=-1;}
        memcpy(&topo,now+0x164,4);memcpy(&replan,now+0x26c,4);
        cwatch_hdt=h-cwatch_htime;cwatch_gdt=g-cwatch_game;cwatch_dtopo=topo-cwatch_topo;cwatch_dreplan=replan-cwatch_replan;
        cwatch_htime=h;cwatch_game=g;cwatch_topo=topo;cwatch_replan=replan;
        memcpy(cwatch_dvel,now+0x1b8,12);memcpy(cwatch_nvel,now+0x1c4,12);memcpy(&cwatch_ncorners,now+0x24c,4);memcpy(cwatch_corner,now+0x208,12);cwatch_cflags=now[0x238];
        memcpy(&cwatch_nsegs,now+0x11c,4);memcpy(&cwatch_nneis,now+0x198,4);memcpy(&cwatch_params[0],now+0x1e0,4);memcpy(&cwatch_params[1],now+0x1e8,8);
        cwatch_uflags=now[0x1fc];cwatch_qf=now[0x1fe];
        const unsigned char *pathp=NULL;memcpy(&pathp,now+0x20,8);cwatch_path[0]=cwatch_path[1]=0;
        if(pathp && cwatch_npath>0) sample_read(pathp,cwatch_path,cwatch_npath>1?8:4);
        uint16_t fl[2]={0,0};cwatch_incl=cwatch_excl=0xffff;
        if(cwatch_qf<16 && sample_read(crowd+0x380+(size_t)cwatch_qf*0x104+0x100,fl,4)) {cwatch_incl=fl[0];cwatch_excl=fl[1];}
        cwatch_poly_note(crowd,cwatch_path[0],cwatch_incl,cwatch_excl,cwatch_at,cwatch_poly[0],sizeof(cwatch_poly[0]),&cwatch_inpoly);
        cwatch_poly_note(crowd,cwatch_path[1],cwatch_incl,cwatch_excl,NULL,cwatch_poly[1],sizeof(cwatch_poly[1]),NULL);
        cwatch_mas_status=0;cwatch_mas_n=-1;cwatch_mas_asked=0;memset(cwatch_mas_res,0,sizeof(cwatch_mas_res));memset(cwatch_mas_vis,0,sizeof(cwatch_mas_vis));
        void *query=NULL;const float dt=(float)(cwatch_hdt>0 && cwatch_hdt<1?cwatch_hdt:0.0);
        for(int k=0;k<3;k++) cwatch_mas_end[k]=cwatch_npos[k]+cwatch_vel[k]*dt;
        cwatch_mas_fn mas=cwatch_mas_test?cwatch_mas_test:(cwatch_cache_test?NULL:(cwatch_mas_fn)(void*)X4P(CWATCH_MOVE_ALONG));
        if(mas && cwatch_path[0] && cwatch_qf<16 && sample_read(crowd+0x13c8,&query,8) && query) {
            CRITICAL_SECTION *lock=cwatch_mas_test?NULL:(CRITICAL_SECTION*)(void*)(helper+0x20);
            if(!lock || TryEnterCriticalSection(lock)) {
                uint32_t vis[16];int n=0;
                __try {cwatch_mas_status=mas(query,cwatch_path[0],cwatch_at,cwatch_mas_end,crowd+0x380+(size_t)cwatch_qf*0x104,cwatch_mas_res,vis,&n,16);cwatch_mas_asked=1;cwatch_mas_n=n;
                       for(int k=0;k<4 && k<n;k++) cwatch_mas_vis[k]=vis[k];}
                __except(EXCEPTION_EXECUTE_HANDLER) {cwatch_mas_status=0xdeadu;}
                if(lock) LeaveCriticalSection(lock);
            }
        }
    }
    cwatch_crowd_size=count;cwatch_crowd_active=0;
    for(int32_t i=0;i<count;i++) {unsigned char on=0;if(sample_read(agents+(size_t)i*CWATCH_AGENT_SIZE,&on,1) && on) ++cwatch_crowd_active;}
    cwatch_state=now[CWATCH_AGENT_TARGET];
    if(cwatch_state) ++cwatch_target;
    if(cwatch_have_agent && memcmp(now,cwatch_agent_was,sizeof(now))) {
        unsigned first=0,last=CWATCH_AGENT_SIZE-1;
        while(first<CWATCH_AGENT_SIZE && now[first]==cwatch_agent_was[first]) ++first;
        while(last>first && now[last]==cwatch_agent_was[last]) --last;
        cwatch_span_first=first;cwatch_span_last=last;++cwatch_agent_changes;
    }
    memcpy(cwatch_agent_was,now,sizeof(now));cwatch_have_agent=1;
}
static int cwatch_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"on=%d why=%s samples=%llu figure=%llu walking=%llu ctl=%x attention=%d index=%d body=%u helper=%llu active=%llu target=%llu "
        "state=%u time=%llu agent=%llu span=%u..%u nav=%llx torn=%llu st=%u walkst=%llu partial=%u npath=%d at=%.3f,%.3f,%.3f npos=%.3f,%.3f,%.3f "
        "vel=%.3f,%.3f,%.3f tref=%x tpos=%.3f,%.3f,%.3f crowd=%u/%d",cwatch_on,cwatch_why,(unsigned long long)cwatch_samples,(unsigned long long)cwatch_figures,
        (unsigned long long)cwatch_walking,cwatch_ctl_rva,cwatch_attention,cwatch_index,cwatch_body,(unsigned long long)cwatch_helpers,(unsigned long long)cwatch_active,
        (unsigned long long)cwatch_target,cwatch_state,(unsigned long long)cwatch_time_changes,(unsigned long long)cwatch_agent_changes,cwatch_span_first,cwatch_span_last,
        (unsigned long long)cwatch_nav_id,(unsigned long long)cwatch_torn,cwatch_agent_state,(unsigned long long)cwatch_walk_state,cwatch_partial,cwatch_npath,
        (double)cwatch_at[0],(double)cwatch_at[1],(double)cwatch_at[2],(double)cwatch_npos[0],(double)cwatch_npos[1],(double)cwatch_npos[2],
        (double)cwatch_vel[0],(double)cwatch_vel[1],(double)cwatch_vel[2],cwatch_tref,(double)cwatch_tpos[0],(double)cwatch_tpos[1],(double)cwatch_tpos[2],
        cwatch_crowd_active,cwatch_crowd_size);
    if(n<=0 || (size_t)n>=capacity) return 0;
    const int m=snprintf(out+n,capacity-(size_t)n," htime=%.4f hdt=%.5f game=%.4f gdt=%.5f tls=%.4f topo=%.5f dtopo=%.6f replan=%.5f dreplan=%.6f dvel=%.3f,%.3f,%.3f "
        "nvel=%.3f,%.3f,%.3f ncorners=%d corner=%.3f,%.3f,%.3f cflags=%x nsegs=%d nneis=%d radius=%.3f accel=%.3f speed=%.3f uflags=%x qf=%u filter=%x/%x "
        "path=%x,%x poly0=%s in0=%d poly1=%s mas=%d/%x end=%.4f,%.4f res=%.4f,%.4f nvis=%d vis=%x,%x,%x,%x verts=%s site=%d/%d/%d mp=%lld/%lld fail=%lld stuck=%lld "
        "mptick=%llu mpin=%.4f,%.4f,%.4f mpbefore=%.4f,%.4f,%.4f mpafter=%.4f,%.4f,%.4f mpanswer=%llx",cwatch_htime,cwatch_hdt,cwatch_game,cwatch_gdt,cwatch_tls,(double)cwatch_topo,(double)cwatch_dtopo,(double)cwatch_replan,
        (double)cwatch_dreplan,(double)cwatch_dvel[0],(double)cwatch_dvel[1],(double)cwatch_dvel[2],(double)cwatch_nvel[0],(double)cwatch_nvel[1],(double)cwatch_nvel[2],
        cwatch_ncorners,(double)cwatch_corner[0],(double)cwatch_corner[1],(double)cwatch_corner[2],cwatch_cflags,cwatch_nsegs,cwatch_nneis,(double)cwatch_params[0],
        (double)cwatch_params[1],(double)cwatch_params[2],cwatch_uflags,cwatch_qf,cwatch_incl,cwatch_excl,cwatch_path[0],cwatch_path[1],cwatch_poly[0],cwatch_inpoly,cwatch_poly[1],
        cwatch_mas_asked,cwatch_mas_status,(double)cwatch_mas_end[0],(double)cwatch_mas_end[2],(double)cwatch_mas_res[0],(double)cwatch_mas_res[2],cwatch_mas_n,
        cwatch_mas_vis[0],cwatch_mas_vis[1],cwatch_mas_vis[2],cwatch_mas_vis[3],cwatch_verts,cwatch_site_in,cwatch_site_why,cwatch_site_tried,(long long)cwatch_mp_mine,(long long)cwatch_mp_calls,
        (long long)cwatch_mp_fail,(long long)cwatch_mp_stuck,(unsigned long long)cwatch_mp_tick,(double)cwatch_mp_in[0],(double)cwatch_mp_in[1],(double)cwatch_mp_in[2],
        (double)cwatch_mp_before[0],(double)cwatch_mp_before[1],(double)cwatch_mp_before[2],(double)cwatch_mp_after[0],(double)cwatch_mp_after[1],(double)cwatch_mp_after[2],
        (unsigned long long)cwatch_mp_answer);
    return m>0 && (size_t)(n+m)<capacity?n+m:0;
}
#endif
