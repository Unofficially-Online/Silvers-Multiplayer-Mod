/* The HUD radar's hull and shield bars drawn with the radar camera the picture is drawn with (Windows gate, display only).
 *   native_gate_render_radar_bars = 'observe' (with native_gate_render_radar: the measurement, nothing written) |
 *                                   true ('drawn') | false
 * The owner's hand tests (9 and 10 Dec, 0.26.5): the small white and blue bars of ships on the radar fly off their blips in
 * a turn, as one group, even in the lightest turn far off the radar, and come back in straight flight (screenshots: the
 * whole set of bars shifted up and left off the disc in a hard turn, the icons on the disc).
 * [R] What draws them (X4 9.00, read in the binary): slot 10 renders the radar camera (Camera slot 3 0x983160), whose
 * HoloMap slot 915 (0xe197f0) asks Camera::GetOffset 0x97a300 (camera, out, the thread's game time TLS+0x300 in xmm2,
 * the holomap) for the camera relative to the holomap, made FRESH from the focus's pose at the game time, and hands it to
 * the RadarBehavior's slot 11 (vtable +0x58): UniverseMapBehavior slot 11 0xdb8580 -> 0xdf63d0 -> 0xda7a50 takes every
 * icon into that camera's frame, and for a destructible 0xdb0cc0 builds its bars (hull when hull is not 100 %, shield,
 * and a third for class 0x60) from the camera's x and y rows, drawn by 0xdaad40. The picture of the radar is drawn
 * through the camera's VIEW BANK, which the slot 3 refill made by the same GetOffset, and which this gate rewrites inside
 * slot 10 (lockstep_render_display.h re-hangs it to the drawn ship, lockstep_render_radar.h turns it by the lead). So
 * what the behaviour builds from GetOffset's camera and what goes through the bank part by that rewrite in every frame
 * that has one: the lead, i.e. the turn rate times the predictor's horizon. [S] that this is the bars' drift: the
 * status measures it; the capture with 'drawn' proves it.
 * Here: the call at 0xe198e4 (five bytes, one CAS: E8 to GetOffset) goes to an own page (jmp [rip] to rrbars_entry), which
 * calls GetOffset as X4 does and then, for a radar camera (its controller a FixedOffsetHoloMap one with a RadarBehavior)
 * whose bank of the read index holds an entry keyed by that holomap, compares the answer with that entry: 'observe'
 * counts, 'drawn' answers with the entry (the camera the picture is drawn with). Every other holomap (the map menus) gets
 * X4's answer untouched. Nothing simulated reads either: the call runs inside slot 10's render.
 * Status RADAR_BARS (gate.render_radar_bars_status): calls, radar, matched, replaced, the angle between the two cameras
 * (rot_mrad), between their views of the holomap's origin (view_mrad: the shift of the radar's middle on screen, in the
 * radar camera's angles) split by frames whose bank render_radar turned (turned=) and the rest (still=), the
 * translation apart (dt_m), and the largest of each. Fail closed: the site's E8 must reach GetOffset at the arm (its code
 * is pinned by lockstep_render_radar.h); a changed site is counted at every gate tick and ends the module; restored at
 * the stop (the page stays: a render may be in it). */
#define RRBARS_SITE 0xe198e4u          /* in U::HoloMap slot 915 0xe197f0: call Camera::GetOffset */
#define RRBARS_OFFSET 0x97a300u        /* Camera::GetOffset (pinned in rradar_pin_table) */
#define RRBARS_PAGE 0x1000u
enum {RRBARS_OFF,RRBARS_OBSERVE,RRBARS_DRAWN};
typedef void (*rrbars_offset_fn)(void *camera,float *out,double time,void *holomap);
static unsigned char *rrbars_page;static unsigned char rrbars_original[5],rrbars_patched[5];
static volatile LONG rrbars_mode,rrbars_pending;
static int rrbars_armed,rrbars_installed,rrbars_intact,rrbars_restored=1;
static const char *rrbars_stage="off";
static rrbars_offset_fn rrbars_offset_test;   /* tests only: in place of GetOffset */
static volatile LONG64 rrbars_failures;
static uint64_t rrbars_calls,rrbars_radar,rrbars_matched,rrbars_replaced,rrbars_unfinite;
static rdisp_stat rrbars_rot,rrbars_view_turned,rrbars_view_still,rrbars_dt;
static double rrbars_rot_max,rrbars_view_max,rrbars_dt_max,rrbars_view_last,rrbars_turn_last;
/* The direction from a camera to the holomap's origin, in the camera's own axes (unit; 0 when the camera sits on it). */
static int rrbars_view_dir(const rdisp_xf *c,double out[3]) {
    double n=0;
    for(unsigned j=0;j<3;j++) {out[j]=-(c->t[0]*c->r[3*j]+c->t[1]*c->r[3*j+1]+c->t[2]*c->r[3*j+2]);n+=out[j]*out[j];}
    if(!(n>1e-12)) return 0;
    n=sqrt(n);for(unsigned j=0;j<3;j++) out[j]/=n;
    return 1;
}
/* The bank entry keyed by `holomap` in the radar camera's table of the read index: its 64 bytes. */
static int rrbars_bank_entry(unsigned char *camera,unsigned char *holomap,float out[16]) {
    unsigned bank=2;unsigned char *entries=NULL,*anchor=NULL;uint64_t count=0;unsigned char bytes[RDISP_CHAIN_MAX*RDISP_ENTRY];
    if(!sample_read(X4P(RDISP_VIEW_INDEX),&bank,4) || bank>1 || !rdisp_table_of(camera,bank,&entries,&count,&anchor) ||
       !sample_read(entries,bytes,(size_t)count*RDISP_ENTRY)) return 0;
    for(unsigned i=1;i<count;i++) if(rdisp_entry_key(bytes,i)==holomap) {rdisp_entry_pose(bytes,i,out);return 1;}
    return 0;
}
/* The turn render_radar wrote into this camera's bank in this slot 10 call (rad; 0 when it wrote none). */
static double rrbars_turn_now(const unsigned char *camera) {
    for(unsigned n=0;rradar_open && n<rradar_camera_count;n++) if(rradar_cameras[n].camera==camera) return rradar_d_last;
    return 0.0;
}
static __attribute__((noinline)) void rrbars_entry(void *camera,float *out,double time,void *holomap) {
    const rrbars_offset_fn offset=rrbars_offset_test?rrbars_offset_test:(rrbars_offset_fn)(void*)(X4P(RRBARS_OFFSET));
    offset(camera,out,time,holomap);
    const LONG mode=rrbars_mode;
    if(mode==RRBARS_OFF || !camera || !holomap || !out) return;
    ++rrbars_calls;
    unsigned char *controller=NULL,*map=NULL,*behavior=NULL;
    if(!sample_read((unsigned char*)camera+RRADAR_CONTROLLER,&controller,8) || rradar_vt(controller)!=RRADAR_CONTROLLER_VT ||
       !sample_read(controller+RRADAR_HOLOMAP,&map,8) || map!=holomap ||
       !sample_read(map+RRADAR_BEHAVIOR,&behavior,8) || rradar_vt(behavior)!=RRADAR_BEHAVIOR_VT) return;
    ++rrbars_radar;
    float entry[16],asked[16];
    if(!rrbars_bank_entry((unsigned char*)camera,(unsigned char*)holomap,entry)) return;
    ++rrbars_matched;
    memcpy(asked,out,64);
    if(!rdisp_finite(entry) || !rdisp_finite(asked)) {++rrbars_unfinite;return;}
    rdisp_xf m,b;rdisp_xf_from(asked,&m);rdisp_xf_from(entry,&b);
    const double rot=rradar_angle(m.r,b.r);
    double vm[3],vb[3],view=0.0,d[3];
    if(rrbars_view_dir(&m,vm) && rrbars_view_dir(&b,vb)) {
        double dot=vm[0]*vb[0]+vm[1]*vb[1]+vm[2]*vb[2];if(dot>1.0) dot=1.0;if(dot<-1.0) dot=-1.0;view=acos(dot);
    }
    for(unsigned j=0;j<3;j++) d[j]=m.t[j]-b.t[j];
    const double dt=rdisp_norm3(d),turn=rrbars_turn_now((const unsigned char*)camera);
    rdisp_stat_add(&rrbars_rot,rot,NULL);rdisp_stat_add(turn>1e-9?&rrbars_view_turned:&rrbars_view_still,view,NULL);rdisp_stat_add(&rrbars_dt,dt,NULL);
    if(rot>rrbars_rot_max) rrbars_rot_max=rot;
    if(view>rrbars_view_max) rrbars_view_max=view;
    if(dt>rrbars_dt_max) rrbars_dt_max=dt;
    rrbars_view_last=view;rrbars_turn_last=turn;
    if(mode==RRBARS_DRAWN) {memcpy(out,entry,64);++rrbars_replaced;}
}
static int rrbars_mode_of(const char *text,size_t length) {
    if(!text) return RRBARS_OFF;
    if((length==5 && !memcmp(text,"drawn",5)) || (length==4 && !memcmp(text,"true",4))) return RRBARS_DRAWN;
    if(length==7 && !memcmp(text,"observe",7)) return RRBARS_OBSERVE;
    return RRBARS_OFF;
}
static const char *rrbars_mode_name(LONG mode) {return mode==RRBARS_DRAWN?"drawn":mode==RRBARS_OBSERVE?"observe":"off";}
static int rrbars_fail(const char *stage) {
    rrbars_stage=stage;InterlockedIncrement64(&rrbars_failures);return 0;
}
/* gate.render_radar_bars(mode): before the start (the site goes in at the gate's first tick, after render_radar's pins);
 * afterwards the same value only. */
static int rrbars_arm(int mode,int started) {
    if(mode!=RRBARS_OBSERVE && mode!=RRBARS_DRAWN) return 0;
    if(started) return rrbars_armed && rrbars_mode==mode;
    rrbars_armed=1;InterlockedExchange(&rrbars_pending,mode);rrbars_stage="pending";return 1;
}
static unsigned char *rrbars_alloc_page(void) {
    const uintptr_t at=(uintptr_t)(X4P(RRBARS_SITE))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            unsigned char *p=VirtualAlloc((void*)(sign<0?at-distance:at+distance),RRBARS_PAGE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            const intptr_t d=(intptr_t)p-(intptr_t)(X4P(RRBARS_SITE)+5);
            if(d>INT32_MIN+0x10000 && d<INT32_MAX-0x10000) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static int rrbars_install(LONG mode) {
    int32_t rel=X4D(RRBARS_OFFSET,RRBARS_SITE+5);
    rrbars_original[0]=0xe8;memcpy(rrbars_original+1,&rel,4);
    if(memcmp(X4P(RRBARS_SITE),rrbars_original,5) || !rradar_pins()) {pin_failed_rva=RRBARS_SITE;return rrbars_fail("pins");}
    DWORD old;
    if(!rrbars_page && !(rrbars_page=rrbars_alloc_page())) return rrbars_fail("page");
    if(!VirtualProtect(rrbars_page,RRBARS_PAGE,PAGE_READWRITE,&old)) return rrbars_fail("page");
    void *entry=(void*)rrbars_entry;static const unsigned char jump[6]={0xff,0x25,0,0,0,0};   /* jmp [rip]: no frame of its own */
    memset(rrbars_page,0xcc,0x40);memcpy(rrbars_page,jump,6);memcpy(rrbars_page+6,&entry,8);
    if(!VirtualProtect(rrbars_page,RRBARS_PAGE,PAGE_EXECUTE_READ,&old)) return rrbars_fail("page");
    FlushInstructionCache(GetCurrentProcess(),rrbars_page,0x40);
    rel=(int32_t)((intptr_t)rrbars_page-(intptr_t)(X4P(RRBARS_SITE)+5));rrbars_patched[0]=0xe8;memcpy(rrbars_patched+1,&rel,4);
    InterlockedExchange(&rrbars_mode,mode);
    if(!view_cas_bytes(RRBARS_SITE,rrbars_original,rrbars_patched,5)) {InterlockedExchange(&rrbars_mode,RRBARS_OFF);return rrbars_fail("cas");}
    rrbars_installed=rrbars_intact=1;rrbars_restored=0;rrbars_stage="live";return 1;
}
/* Every gate tick (from rradar_check): the first one puts the site in; later a site no longer ours ends the module. */
static int rrbars_check(void) {
    if(!rrbars_armed) return 1;
    const LONG pending=InterlockedExchange(&rrbars_pending,0);
    if(pending && !rrbars_installed) return rrbars_install(pending);
    if(rrbars_installed && rrbars_intact && memcmp(X4P(RRBARS_SITE),rrbars_patched,5)) {
        rrbars_intact=0;InterlockedExchange(&rrbars_mode,RRBARS_OFF);return rrbars_fail("site_changed");
    }
    return 1;
}
/* The stop: X4's call back; the page stays (a render may be in it). */
static void rrbars_restore(void) {
    InterlockedExchange(&rrbars_pending,0);
    if(!rrbars_installed) return;
    InterlockedExchange(&rrbars_mode,RRBARS_OFF);
    if(memcmp(X4P(RRBARS_SITE),rrbars_original,5) && !view_cas_bytes(RRBARS_SITE,rrbars_patched,rrbars_original,5)) {rrbars_stage="restore_foreign";rrbars_intact=0;return;}
    rrbars_installed=0;rrbars_restored=1;rrbars_stage="restored";
}
static int rrbars_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,
        "mode=%s armed=%d installed=%d intact=%d stage=%s calls=%llu radar=%llu matched=%llu replaced=%llu unfinite=%llu "
        "rot_mrad=%.3f/%.3f view_mrad=%.3f/%.3f turned=%llu/%.3f still=%llu/%.3f dt_m=%.4g/%.4g last=%.3f@%.3f failures=%lld restored=%d",
        rrbars_mode_name(rrbars_installed?rrbars_mode:rrbars_pending),rrbars_armed,rrbars_installed,rrbars_intact,rrbars_stage,
        (unsigned long long)rrbars_calls,(unsigned long long)rrbars_radar,(unsigned long long)rrbars_matched,(unsigned long long)rrbars_replaced,
        (unsigned long long)rrbars_unfinite,rdisp_mean(&rrbars_rot)*1000.0,rrbars_rot_max*1000.0,
        (rrbars_view_turned.sum+rrbars_view_still.sum)/(double)(rrbars_view_turned.n+rrbars_view_still.n?rrbars_view_turned.n+rrbars_view_still.n:1)*1000.0,
        rrbars_view_max*1000.0,(unsigned long long)rrbars_view_turned.n,rdisp_mean(&rrbars_view_turned)*1000.0,
        (unsigned long long)rrbars_view_still.n,rdisp_mean(&rrbars_view_still)*1000.0,rdisp_mean(&rrbars_dt),rrbars_dt_max,
        rrbars_view_last*1000.0,rrbars_turn_last*1000.0,(long long)rrbars_failures,rrbars_restored);
    return n>0 && (size_t)n<capacity?n:0;
}
