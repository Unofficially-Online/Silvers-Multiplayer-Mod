/* Real mass traffic ships stay near every view point of their sector: native_gate_traffic_keep = true | 'observe' (region
 * camera call TK_CALL, group traffic_rows; included by lockstep_region_camera.h after lockstep_traffic_rows.h).
 *
 * Zone::Move's temp-component update 0x8be450 ends a real mass traffic ship (RemoveTempComponentEvent: its pilot retires,
 * the ship goes into the reuse cache) when, two seconds after its making, it is farther than the traffic distance from the
 * camera: d2 = 0x3e3a60(component, camera) at 0x8be887 against limit^2 * 1.0201, limit = [0x6cf1538]+0x5358 (the game's
 * parameters, the same on every client). The camera comes from the policy sites 0x8be7df / 0x8be85b, i.e. from the stand-in
 * of the component's sector (rc_object_k): view point 1's whenever the players are not in two sectors, and only the first
 * view point of each further sector. The traffic pass (tp_pass, lockstep_traffic_rows.h) makes members real near EVERY view
 * point latched in the zone's sector. So a ship the pass made real near player 2 in player 1's sector, beyond the traffic
 * distance of player 1, was removed at the next update and made again by the next pass: the owner's overnight game of 7 Dec
 * made and removed about five ships with pilots a step from the step the two parked ships came within ~25 km in one sector
 * (identical on both clients; the session's runtime IDs were gone an hour later, and it costs a step's work every step).
 *
 * The call 0x8be887 goes through a region camera stub. X4's answer first; when it is beyond the traffic distance (limit^2,
 * without X4's 1.0201: an answer within it is kept by X4 for sure, so nothing else is asked), the squared distance to the
 * nearest view point latched in the component's sector (rc_shape_points / rc_shape_sectors, as the crystal and XS distance
 * calls; rc_gtr at the thread's game time) is asked too and the smaller one is the answer: X4's own compare then keeps a ship
 * within the traffic distance of ANY view point of its sector (the set the pass makes real) and removes the rest, as before.
 * 'observe' counts what it would keep and answers X4's own distance.
 *
 * Inputs of the decision, the same on every client: X4's distance to the stand-in camera (as before), the latched view points
 * (view_points / view_ids of the latch, every client latches every player's), their sectors, the component's and the view
 * points' simulation transforms at the thread's game time, and the parameters table. Three and more players: every view
 * point of the sector counts (nearest wins). A player on foot: its view point is the person; the distance is to it. A hot
 * join: the joiner's view point counts from the latch that holds it, on every client at the same step. Cost: one compare per
 * call while X4 keeps; up to VIEW_MAX transform walks for a component X4 would remove (a few per step).
 *
 * Not touched: the counted set (+0x2d0, UI holds: lockstep_ui_holds.h), the camera anchor test 0x8be7ae, the expiry, and
 * X4's reuse cache: a ship that is kept simply stays a ship until its time is up or it leaves every view point's range. */
#define TK_CALL 69u            /* 0x8be887 in 0x8be450: 0x3e3a60(component, camera), the squared camera distance */
#define TK_PARAMETERS 0x6cf1538u   /* the parameters table pointer; +0x5358 the traffic distance (float, metres) */
#define TK_DISTANCE 0x5358u
#define TK_OFF 0
#define TK_OBSERVE 1
#define TK_ON 2
typedef float (*tk_distance_fn)(void *,void *);
static tk_distance_fn tk_distance_native; /* tests only: replaces 0x3e3a60 */
static volatile LONG tk_mode;
/* calls; X4's answer beyond the distance; of those kept for another view point / still removed; latched view point i nearest
 * among those kept (latch order); the parameters table unreadable (X4's answer kept). */
static volatile LONG64 tk_far,tk_kept,tk_removed,tk_by[VIEW_MAX],tk_unread;
static void tk_reset(void) {
    tk_mode=TK_OFF;tk_far=tk_kept=tk_removed=tk_unread=0;for(unsigned i=0;i<VIEW_MAX;i++) tk_by[i]=0;
}
/* Before the first admitted frame, after the traffic rows group: the mode for the session. A re-arm (the post-load UI reload)
 * must ask for the mode armed first. */
static int tk_arm(int mode) {
    if(mode!=TK_OBSERVE && mode!=TK_ON) return 0;
    if(tk_mode) return tk_mode==mode;
    if(!(rc_armed_groups&(1u<<RC_TRAFFIC_ROWS)) || !stats.active || stats.issued) return 0;
    InterlockedExchange(&tk_mode,mode);return 1;
}
/* 0x8be887: the squared distance of a temp component that X4 asks to keep or remove. */
static float tk_distance(void *component,void *camera) {
    InterlockedIncrement64(&rc_stub_calls[TK_CALL]);
    const float d=(tk_distance_native?tk_distance_native:(tk_distance_fn)(void *)(X4P(rc_calls[TK_CALL].target)))(component,camera);
    const LONG mode=tk_mode;
    if(mode==TK_OFF || !component) return d;
    /* The live table X4 reads in the same function (a raw read there too). */
    const unsigned char *parameters=*(const unsigned char *volatile *)(X4P(TK_PARAMETERS));
    if(!parameters) {InterlockedIncrement64(&tk_unread);return d;}
    float limit;memcpy(&limit,parameters+TK_DISTANCE,4);
    const float near2=limit*limit;
    if(!(d>near2)) return d;
    InterlockedIncrement64(&tk_far);
    const LONG count=InterlockedCompareExchange(&rc_shape_count,0,0);
    void *sector=count>0?rc_shape_sector((unsigned char*)component):NULL;
    float best=-1.0f;int at=-1;
    if(sector) {
        const double now=rc_thread_time();__declspec(align(16)) float b[16];int have=0;
        for(LONG i=0;i<count && i<(LONG)VIEW_MAX;i++) {
            void *point=rc_shape_points[i];
            if(!point || rc_shape_sectors[i]!=sector) continue;
            if(!have) {rc_gtr(component,b,now,sector);have=1;}
            __declspec(align(16)) float a[16];rc_gtr(point,a,now,sector);
            const float dx=a[0]-b[0],dy=a[1]-b[1],dz=a[2]-b[2],e=dx*dx+dy*dy+dz*dz;
            if(best<0 || e<best) {best=e;at=(int)i;}
        }
    }
    if(best>=0 && best<=near2*1.0201f) {InterlockedIncrement64(&tk_kept);InterlockedIncrement64(&tk_by[at]);}
    else InterlockedIncrement64(&tk_removed);
    return mode==TK_ON && best>=0 && best<d?best:d;
}
/* The status row: mode, calls, far (X4 would remove), kept (another view point near), removed, by=kept per latched view point. */
static int tk_status(char *out,size_t capacity) {
    if(!out || !capacity) return 0;
    char by[VIEW_MAX*21+1];int b=0;by[0]=0;
    for(unsigned i=0;i<VIEW_MAX;i++) b+=snprintf(by+b,sizeof(by)-(size_t)b,"%s%llu",i?"/":"",(unsigned long long)tk_by[i]);
    const int n=snprintf(out,capacity,"mode=%s calls=%llu far=%llu kept=%llu removed=%llu by=%s unread=%llu installed=%d",
        tk_mode==TK_ON?"on":tk_mode==TK_OBSERVE?"observe":"off",(unsigned long long)rc_stub_calls[TK_CALL],(unsigned long long)tk_far,
        (unsigned long long)tk_kept,(unsigned long long)tk_removed,by,(unsigned long long)tk_unread,(rc_installed_groups>>RC_TRAFFIC_ROWS)&1u);
    return n>0 && (size_t)n<capacity?n:0;
}
