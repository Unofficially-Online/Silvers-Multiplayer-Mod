/* A client does not draw its own player's stand-in figure (with native_gate_foot_avatars; presentation only, this
 * client only; no stop reason: without the pin nothing is hooked and the figure is drawn as before).
 *
 * The figures (tools/dev/native_gate_ui_replay.xml, cue Avatar) are simulation objects: every client has every
 * player's, its own included, 0.4 m behind where that player stands. A player saw its own all the same (playtest
 * of 17 Nov: another character in front of you, following you, while you walk backward out of your ship; in the
 * scripted pictures it fills the view inside the cockpit). X4 has no figure for its own player on foot at all.
 * U::NPC's draw entry (vtable 0x2b38a48 slot 693, 0x6bec90) queues the body (its call of
 * U::BodyClass::QueueRenderObjects 0x382a70 at 0x6bf405) and then goes on to the rest (its place for the views, its
 * children). The entry points at a wrapper that marks the thread while the one NPC whose ID is this client's own
 * figure's is drawn, and the body call points at a wrapper that queues nothing on a marked thread. Only the body is
 * left out: a first form skipped the whole routine, and the figure's place as the views have it stood still (the
 * test op foot_meet, which steers by it, never arrived; 17 Nov). The probe tells the ID when the cue has made the
 * figure (gate.foot_figure_own). Nothing of the simulation is read or written: the figure is where it was on every
 * client, the other clients draw it.
 *
 * Nor is it in this client's own crosshair (27 Nov, the rooms test: player 2's click at the transporter opened no menu; its
 * crosshair had named its own figure, "Talk" with its panel, standing in front of it after the guide walk; intermittent,
 * the nav-requests agent's build stopped there too). X4 has no figure for its own player, so nothing of it is in the
 * player's pick. The pick [F, pinned 9.00]: the hover pick 0x717ed0 (every frame, the player's +0x6be0 record) and the
 * click's pick 0x718d50 (+0x6c20) cast their rays with 0xbc4d0 (four calls: 0x718231 and its retry 0x71881b, 0x7190bf and
 * its retry 0x71950a), whose fifteen arguments go on to System_CastRay 0xbb5d0 as (a6, a7, a8, a9..a15) and fill its
 * XBodyFilter (vfunc 2 0xbbb00) and XShapeFilter (0xbbcb0): a7 (filter +0x10, [rsp+0x30] at the call) is an INCLUDE (only
 * that component's bodies collide, with its relatives when a8 is set: the pick names the object its player rides on
 * there, else nothing); a10 (filter +0x28, [rsp+0x48]) is the EXCLUDE: a body whose component is it does not collide; with
 * a11 ([rsp+0x50]) set the body filter also passes its descendants and the shape filter every ANCESTOR of it (its room,
 * its station). On foot X4 excludes nothing (a10 = 0; a11 0 at the hover, 1 at the others). Each of the four stores of a10
 * (mov [rsp+0x48],reg: 0x71820a r15, 0x7187f7 r15, 0x719098 rsi, 0x7194e6 rsi; each inside one 16-byte block, which the
 * call at 0x7190bf is not; each after its a11 store) jumps to a stub on a near page of the figure module's own, which makes
 * the store and, when X4 stored nothing and the cell holds the figure, stores this client's own figure there and clears
 * a11 (that component exactly: with a11 set its room's and station's shapes would go too). ffig_pick_cell is the figure
 * as a live U::NPC with the own ID, refreshed on the frame thread right before X4's picks run (pres_pick_call). An exclude
 * X4 set itself is left as it is (counted kept). Every other client still picks the figure (talks to it, it stands in the
 * way) as before. Presentation only: the pick records are this client's own (lockstep_pilot_foot.h, interact); what a
 * click ends in is replayed or refused as before. 28 Nov, two forms before this one: re-pointing the calls (the click's
 * call crosses a 16-byte block: refused, rolled back, silent), then naming the figure in a7, the include (the picks met
 * the figure alone and its relatives: "Talk" on the own figure in every look down, run final). Pins: each call's argument
 * stores and the call (sha), the store's form.
 * Status (gate.foot_figure_status): figure=installed/<own ID>/skipped/named/kept/refreshes/cell why=reason@rva (bodies not
 * queued, picks that passed the figure, picks where X4 excluded something itself, cell refreshes, whether the cell holds
 * the figure now; why the last arming was refused and at which site, '-@0' when it was not). A refused arming answers 0,
 * leaves nothing installed (the body drawn, the picks X4's) and the probe logs FOOT_FIGURE_REFUSED with the status, which
 * the station and action tests count as a stop; an armed one logs FOOT_FIGURE_STATUS. */
#define FFIG_NPC_VTABLE 0x2b38a48u
#define FFIG_DRAW_SLOT 693u
#define FFIG_DRAW 0x6bec90u
#define FFIG_DRAW_SHA "81786975fb288cff97eaf4bdf0ea0795867bf0d5bf4e2d0d664c5c6a6c470e82"   /* its first 0x40 bytes */
#define FFIG_BODY 0x382a70u
#define FFIG_BODY_SITE 0x6bf405u          /* the NPC routine's call of it */
#define FFIG_BODY_STUB 0xf60u             /* on the slots' near page, after the transporter's (0xf40) */
typedef void (*ffig_draw_fn)(void *,void *,unsigned char,uint32_t,uint32_t,void *);
typedef void (*ffig_body_fn)(void *,void *,unsigned char,float,uint64_t,uint64_t,uint64_t,uint64_t);
static ffig_draw_fn ffig_native;          /* the image's, a test's */
static ffig_body_fn ffig_body_native;
static volatile LONG64 ffig_own_id,ffig_skips;
static int ffig_installed;
static unsigned char ffig_site_patched[5];
static __thread int ffig_hiding;          /* this thread draws this client's own figure */
/* ---- the crosshair (above) ---- */
#define FFIG_PICK_SITES 4u
#define FFIG_PICK_STUB 0x80u              /* bytes of one site's stub on the figure's page (108 used) */
static const struct {unsigned call,store;const char *sha;} ffig_pick_sites[FFIG_PICK_SITES]={   /* sha: call-0x38 .. call+5 */
    {0x718231u,0x71820au,"99c164670e37cda720cb4159af4e2c46892e591e2ba58ab815ff16ae509986b3"},   /* the hover pick: a10 = r15 (0) */
    {0x71881bu,0x7187f7u,"59e9b952aab2bfd62f8dfacd0e3582b730705bc0ed23dd2104cf7142ad0e80bc"},   /* ...its retry: r15 (0) */
    {0x7190bfu,0x719098u,"22ca0aeaf15a15af856f4841cbeace6ff4d100751cfd442402d73b3c3203322c"},   /* the click's pick: rsi */
    {0x71950au,0x7194e6u,"2b335b3844156dd7dd4a3b2038101edbf8fd6e9b73dade41059b405ea1a5c2e5"}};  /* ...its retry: rsi */
static unsigned char *ffig_page;          /* its own near page */
static unsigned char ffig_pick_store[FFIG_PICK_SITES][5],ffig_pick_patched[FFIG_PICK_SITES][5];
static int ffig_picks_installed;
static unsigned char *volatile ffig_pick_cell;            /* the own figure the stubs name (NULL: none), refreshed before each pick */
static const char *ffig_why="-";                           /* why the last arming was refused (status why=), and where */
static unsigned ffig_why_rva;
static int (*ffig_cas)(unsigned rva,const unsigned char *expected,const unsigned char *value,unsigned n);   /* NULL: pview_cas (tests) */
static int ffig_refuse(const char *why,unsigned rva) {ffig_why=why;ffig_why_rva=rva;return 0;}
static int ffig_patch(unsigned rva,const unsigned char *expected,const unsigned char *value) {
    return ffig_cas?ffig_cas(rva,expected,value,5):pview_cas(rva,expected,value,5);
}
static volatile LONG64 ffig_pick_named,ffig_pick_kept,ffig_pick_refreshes;
static unsigned char *rshot_live(uint64_t id);              /* lockstep_render_shots.h: the registry's object of an ID */
static unsigned char *(*ffig_lookup)(uint64_t id);         /* NULL: rshot_live (tests set their own) */
/* This client's own figure as a live U::NPC with that ID, else NULL. */
static unsigned char *ffig_own_component(void) {
    const uint64_t id=(uint64_t)InterlockedCompareExchange64(&ffig_own_id,0,0);
    if(!id) return NULL;
    unsigned char *c=ffig_lookup?ffig_lookup(id):rshot_live(id);void *vt=NULL;uint64_t check=0;
    return c && sample_read(c,&vt,8) && vt==(void*)(X4P(FFIG_NPC_VTABLE)) && sample_read(c+8,&check,8) && check==id?c:NULL;
}
/* Before X4's picks run (lockstep_pilot_present.h, pres_pick_call, on the frame thread that runs them): the cell the stubs
 * read, the own figure if it is alive now. The figure can only go in the simulation, never during the pick. */
static void ffig_pick_refresh(void) {
    if(!ffig_picks_installed) return;
    ffig_pick_cell=ffig_own_component();InterlockedIncrement64(&ffig_pick_refreshes);
}
static int ffig_pick_pinned(void) {
    for(unsigned i=0;i<FFIG_PICK_SITES;i++)
        if(!hash_ok(X4P(ffig_pick_sites[i].call)-0x38u,0x3du,ffig_pick_sites[i].sha)) return ffig_refuse("pick_pin",ffig_pick_sites[i].call);
    return 1;
}
/* The form of X4's store at a site: mov [rsp+0x48],reg (REX.W, R for r8..r15), inside one 16-byte block. */
static int ffig_store_form(unsigned at,const unsigned char s[5]) {
    return ((at+4u)&~15u)==(at&~15u) && (s[0]&~4u)==0x48 && s[1]==0x89 && (s[2]&0xc7u)==0x44 && s[3]==0x24 && s[4]==0x48;
}
/* One site's stub: X4's store of the exclude (mov [rsp+0x48],reg); when it stored nothing and the cell holds the figure,
 * the figure in its place and a11 ([rsp+0x50], stored before) cleared; back after the store. r9 is free there (the call's
 * fourth argument, written after it, read by nothing before); the flags too (only moves follow up to the call). No call,
 * no stack: the stub runs in X4's frame. */
static unsigned ffig_stub_write(unsigned char *p,const unsigned char store[5],const unsigned char *back) {
    const unsigned reg=(store[2]>>3)&7u,ext=(store[0]&4u)?1u:0u;unsigned n=0;uint64_t a;
    memcpy(p+n,store,5);n+=5;
    p[n++]=(unsigned char)(0x48u|(ext?5u:0u));p[n++]=0x85;p[n++]=(unsigned char)(0xc0u|(reg<<3)|reg);   /* test reg,reg */
    p[n++]=0x75;unsigned char *kept=p+n++;                                                           /* jnz: X4 excluded something */
    const unsigned kept_from=n;
    p[n++]=0x49;p[n++]=0xb9;a=(uint64_t)(uintptr_t)&ffig_pick_cell;memcpy(p+n,&a,8);n+=8;           /* mov r9,&cell */
    p[n++]=0x4d;p[n++]=0x8b;p[n++]=0x09;                                                             /* mov r9,[r9] */
    p[n++]=0x4d;p[n++]=0x85;p[n++]=0xc9;                                                             /* test r9,r9 */
    p[n++]=0x74;unsigned char *none=p+n++;                                                           /* jz: no figure */
    const unsigned none_from=n;
    p[n++]=0x4c;p[n++]=0x89;p[n++]=0x4c;p[n++]=0x24;p[n++]=0x48;                                     /* mov [rsp+0x48],r9 */
    p[n++]=0xc6;p[n++]=0x44;p[n++]=0x24;p[n++]=0x50;p[n++]=0x00;                                     /* mov byte [rsp+0x50],0 */
    p[n++]=0x49;p[n++]=0xb9;a=(uint64_t)(uintptr_t)&ffig_pick_named;memcpy(p+n,&a,8);n+=8;
    p[n++]=0xf0;p[n++]=0x49;p[n++]=0xff;p[n++]=0x01;                                                 /* lock inc qword [r9] */
    n+=pview_abs_jump(p+n,back);
    *none=(unsigned char)(n-none_from);
    n+=pview_abs_jump(p+n,back);
    *kept=(unsigned char)(n-kept_from);
    p[n++]=0x49;p[n++]=0xb9;a=(uint64_t)(uintptr_t)&ffig_pick_kept;memcpy(p+n,&a,8);n+=8;
    p[n++]=0xf0;p[n++]=0x49;p[n++]=0xff;p[n++]=0x01;
    n+=pview_abs_jump(p+n,back);
    return n;
}
/* All four or none, and never silently: a refusal names its reason and the site (ffig_why, status why=reason@rva) and
 * the arming (ffig_own) is refused with it. 28 Nov: the first form's patch of the call at 0x7190bf was refused (it crosses
 * a 16-byte block), the other three were rolled back and the arming still answered 1, so nothing told it apart. */
static int ffig_picks_install(void) {
    if(ffig_picks_installed) return 1;
    if(!pnat_base) return ffig_refuse("pick_base",0);
    if(!ffig_pick_pinned()) return 0;
    if(!ffig_page && !(ffig_page=pslot_alloc_page())) return ffig_refuse("pick_page",0);
    for(unsigned i=0;i<FFIG_PICK_SITES;i++) {
        memcpy(ffig_pick_store[i],X4B(pnat_base,ffig_pick_sites[i].store),5);
        if(!ffig_store_form(ffig_pick_sites[i].store,ffig_pick_store[i])) return ffig_refuse("pick_store_form",ffig_pick_sites[i].store);
    }
    DWORD old,ignored;
    if(!VirtualProtect(ffig_page,PVIEW_PAGE,PAGE_READWRITE,&old)) return ffig_refuse("pick_page_protect",0);
    memset(ffig_page,0xcc,FFIG_PICK_SITES*FFIG_PICK_STUB);
    for(unsigned i=0;i<FFIG_PICK_SITES;i++)
        (void)ffig_stub_write(ffig_page+FFIG_PICK_STUB*i,ffig_pick_store[i],X4B(pnat_base,ffig_pick_sites[i].store)+5);
    if(!VirtualProtect(ffig_page,PVIEW_PAGE,PAGE_EXECUTE_READ,&ignored)) return ffig_refuse("pick_page_protect",0);
    FlushInstructionCache(GetCurrentProcess(),ffig_page,PVIEW_PAGE);
    ffig_pick_cell=ffig_own_component();
    for(unsigned i=0;i<FFIG_PICK_SITES;i++) {
        const unsigned at=ffig_pick_sites[i].store;
        const int32_t rel=(int32_t)((intptr_t)(ffig_page+FFIG_PICK_STUB*i)-(intptr_t)(X4B(pnat_base,at)+5));
        ffig_pick_patched[i][0]=0xe9;memcpy(ffig_pick_patched[i]+1,&rel,4);
        if(!ffig_patch(at,ffig_pick_store[i],ffig_pick_patched[i])) {
            int back=1;
            while(i-->0) back&=ffig_patch(ffig_pick_sites[i].store,ffig_pick_patched[i],ffig_pick_store[i]);
            ffig_pick_cell=NULL;
            return ffig_refuse(back?"pick_cas":"pick_cas_unrolled",at);
        }
    }
    ffig_picks_installed=1;return 1;
}
static int ffig_picks_uninstall(void) {
    if(!ffig_picks_installed) return 1;
    int all=1;
    for(unsigned i=0;i<FFIG_PICK_SITES;i++) all&=ffig_patch(ffig_pick_sites[i].store,ffig_pick_patched[i],ffig_pick_store[i]);
    if(all) {ffig_picks_installed=0;ffig_pick_cell=NULL;}
    return all;
}
static void ffig_draw(void *self,void *view,unsigned char a,uint32_t b,uint32_t c,void *d) {
    const uint64_t own=(uint64_t)InterlockedCompareExchange64(&ffig_own_id,0,0);uint64_t id=0;
    const int mine=own && self && read_local((unsigned char*)self+8,&id,8) && id==own;
    const int was=ffig_hiding;
    if(mine) ffig_hiding=1;
    ffig_native(self,view,a,b,c,d);
    ffig_hiding=was;
}
/* The body's queueing, as the NPC routine calls it (the fourth argument is a float in xmm3, the rest as passed). */
static void ffig_body(void *body,void *view,unsigned char a,float b,uint64_t c,uint64_t d,uint64_t e,uint64_t f) {
    if(ffig_hiding) {InterlockedIncrement64(&ffig_skips);return;}
    ffig_body_native(body,view,a,b,c,d,e,f);
}
/* This client's own figure (0: none). The entry is ours from the first call on (the frame thread). */
static int ffig_body_uninstall(void);
/* gate.foot_figure_own(id): the body left out of this client's draw and the figure out of its picks, both or neither;
 * 0 with the reason in the status (why=reason@rva) when either cannot be installed. */
static int ffig_own(uint64_t id) {
    if(!ffig_installed) {
        if(!hash_ok(X4P(FFIG_DRAW),0x40,FFIG_DRAW_SHA)) return ffig_refuse("draw_pin",FFIG_DRAW);
        if(!pnat_base || (!pslot_page && !(pslot_page=pslot_alloc_page()))) return ffig_refuse("slot_page",0);
        ffig_native=(ffig_draw_fn)(X4P(FFIG_DRAW));ffig_body_native=(ffig_body_fn)(X4P(FFIG_BODY));
        if(!pres_site_install(FFIG_BODY_SITE,FFIG_BODY,FFIG_BODY_STUB,(void*)ffig_body,ffig_site_patched)) return ffig_refuse("body_site",FFIG_BODY_SITE);
        if(!script_rng_slot_swap(FFIG_NPC_VTABLE+FFIG_DRAW_SLOT*8u,X4P(FFIG_DRAW),(void*)ffig_draw)) {
            (void)pres_site_uninstall(FFIG_BODY_SITE,FFIG_BODY,ffig_site_patched);return ffig_refuse("draw_slot",FFIG_NPC_VTABLE);
        }
        ffig_installed=1;
    }
    InterlockedExchange64(&ffig_own_id,(LONG64)id);
    if(!ffig_picks_install()) {          /* the crosshair: refused, so the whole arming is (the body drawn again) */
        InterlockedExchange64(&ffig_own_id,0);(void)ffig_body_uninstall();return 0;
    }
    ffig_pick_cell=ffig_own_component();ffig_why="-";ffig_why_rva=0;
    return 1;
}
static int ffig_body_uninstall(void) {
    if(ffig_installed && script_rng_slot_swap(FFIG_NPC_VTABLE+FFIG_DRAW_SLOT*8u,(void*)ffig_draw,X4P(FFIG_DRAW)) &&
       pres_site_uninstall(FFIG_BODY_SITE,FFIG_BODY,ffig_site_patched)) ffig_installed=0;
    return !ffig_installed;
}
static void ffig_restore(void) {
    InterlockedExchange64(&ffig_own_id,0);
    (void)ffig_picks_uninstall();
    (void)ffig_body_uninstall();
}
static int ffig_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity,"figure=%d/%llx/%lld/%lld/%lld/%lld/%d why=%s@%x",ffig_installed+ffig_picks_installed,(unsigned long long)ffig_own_id,
                   (long long)ffig_skips,(long long)ffig_pick_named,(long long)ffig_pick_kept,(long long)ffig_pick_refreshes,ffig_pick_cell!=NULL,
                   ffig_why,ffig_why_rva);
    return n>0 && (size_t)n<capacity?n:0;
}
