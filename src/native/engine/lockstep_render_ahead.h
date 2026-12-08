/* The ships around the own one drawn ahead of the simulation, as it is (native_gate_render_ahead = true: off at the start,
 * /ahead on in the chat; 'on': on from the start; per client, display only; needs native_gate_render_motion and
 * native_gate_own_predict = 'present').
 *
 * The own ship is drawn where its controls will have it in h steps (lockstep_own_predict.h), the world where it is simulated.
 * In a fight that shows: a shot fired now leaves in h steps, and the target is by then 51 m (median; 115 m in one of ten)
 * from where it is drawn (6 Dec, 15 ships of a battle, 10 steps). Its last step's speed and turn rate foretell its place 10 steps
 * on to 2.7 m (11 m). So every moving ship of the camera's zone (lockstep_render_display.h's items) is drawn there, by the own
 * ship's own h: aimed at where it's drawn, it's hit where it will be.
 *
 * ships   Once a step per ship (rahead_step, after stage 3's sample): the pose now, on by h steps of the last one's body rates, in
 *         closed form. As a guess changes from step to step, what it jumped by (the last guess, continued, against the new one) is
 *         taken over about RAHEAD_TAU. Stage 3 draws its frames from that pose instead (rdisp_apply_items); turrets, shields
 *         and engines hang on their ship. Faded out from RAHEAD_NEAR to RAHEAD_FAR metres; a lead of at most RAHEAD_LEAD metres;
 *         at most RAHEAD_SHIPS. Not: other players' ships (the own predictor draws those), what the camera rides on.
 * shots   are drawn in their own time and bent (lockstep_render_shots.h), one rule for every shot: out of its shooter's drawn
 *         guns, and into the drawn ship it's going to pass closest. So a drawn bullet is at the drawn ship in the moment the
 *         simulation hits it: the flash, the flare and the kill are neither early nor late.
 * HUD     the boxes and icons are placed by the drawn poses (lockstep_hud_boxes.h); the manual aim's correction for the delay
 *         (paim_track) takes the target's lead into account, which leaves it next to nothing to do.
 * Not yet: missiles and beams; explosions and hit effects that hang in space (as simulated: a lead behind the ship); ships of
 * the sector's other zones.
 * Cost: RENDER_AHEAD's us= (step), under a microsecond a ship and step. */
#define RAHEAD_SHIPS 256u
#define RAHEAD_NEAR 10000.0
#define RAHEAD_FAR 12000.0
#define RAHEAD_LEAD 250.0
#define RAHEAD_TAU 0.1              /* s */
#define RAHEAD_SNAP 60.0            /* m; a larger surprise is shown at once */
#define RAHEAD_SNAP_ANGLE 0.6
#define RAHEAD_RAMP 30.0            /* steps from off to on */
#define RAHEAD_REST 0.02            /* m a step: slower, it's drawn where it is (unless it was drawn ahead) */
typedef struct {
    uint64_t id,tick;unsigned char *object,*parent;   /* id 0: free */
    double h;                                         /* steps ahead */
    rdisp_xf g;                                       /* where it will be */
    double dp[3],w[3];                                /* its motion a step there; the turn now and there */
    double cp[3],cr[3];                               /* the surprise still to be taken */
    double at[3],step[3],body[3];                     /* simulated: its place, its motion a step, that in its own axes */
} rahead_ship;
static rahead_ship rahead_ships[RAHEAD_SHIPS];
static int rahead_armed,rahead_on;
static double rahead_ramp;
static unsigned rahead_count_max;
static uint64_t rahead_steps,rahead_drawn,rahead_snaps,rahead_full,rahead_carried,rahead_us_sum,rahead_us_max;
static double rahead_lead_max,rahead_jump_max;
static double (*rahead_test_h)(void);
static unsigned char *rshot_live(uint64_t id);
static void (*ophud_more_enter)(void),(*ophud_more_leave)(void);   /* in lockstep_own_predict_hud.h's scope */
static double rahead_dt(void) {return PREDICT_DT;}
static void rahead_cross(const double a[3],const double b[3],double out[3]) {
    const double x=a[1]*b[2]-a[2]*b[1],y=a[2]*b[0]-a[0]*b[2],z=a[0]*b[1]-a[1]*b[0];out[0]=x;out[1]=y;out[2]=z;
}
/* From x, with dp a step (x's parent's axes) and w a step (its own turn), n steps on (n may be a fraction): predict_advance's
 * steps in one. end: its motion a step there. */
static void rahead_arc(const rdisp_xf *x,const double dp[3],const double w[3],double n,rdisp_xf *out,double end[3]) {
    const double angle=rdisp_norm3(w);double m[3],k[3]={0},km[3]={0},A=n,B=0,c=1,s=0,kk=0;
    for(unsigned i=0;i<3;i++) m[i]=predict_dot3(dp,x->r+3*i);   /* the motion in its own axes */
    if(angle>1e-6) {
        const double half=0.5*angle,d=2.0*sin(half);
        for(unsigned i=0;i<3;i++) k[i]=w[i]/angle;
        kk=predict_dot3(k,m);rahead_cross(k,m,km);
        A=(sin((n+0.5)*angle)-sin(half))/d;B=(cos(half)-cos((n+0.5)*angle))/d;c=cos(n*angle);s=sin(n*angle);
    }
    double move[3],last[3];
    for(unsigned i=0;i<3;i++) {move[i]=k[i]*kk*n+(m[i]-k[i]*kk)*A+km[i]*B;last[i]=k[i]*kk+(m[i]-k[i]*kk)*c+km[i]*s;}
    double turn[3]={n*w[0],n*w[1],n*w[2]},e[9];predict_exp(turn,e);
    rdisp_xf o;predict_mul(e,x->r,o.r);
    for(unsigned i=0;i<3;i++) {
        o.t[i]=x->t[i]+move[0]*x->r[i]+move[1]*x->r[3+i]+move[2]*x->r[6+i];
        end[i]=last[0]*x->r[i]+last[1]*x->r[3+i]+last[2]*x->r[6+i];
    }
    *out=o;
}
/* The own ship's lead in steps, as it's drawn (0: not drawn ahead). */
static double rahead_h(void) {
    if(rahead_test_h) return rahead_test_h();
    if(!opred_armed || opred_mode!=OPRED_PRESENT || stats.slot<1 || stats.slot>PILOT_SLOTS) return 0.0;
    const opred_slot *p=&opred_slots[stats.slot-1];
    return p->enabled && p->ready && isfinite(p->h_eff) && p->h_eff>0 && p->h_eff<=OPRED_HORIZON_MAX?p->h_eff:0.0;
}
static int rahead_is_ship(unsigned char *object) {
    static const uint32_t ships[]={0x2b84a98u,0x2b7d738u,0x2b7feb8u,0x2b82440u,0x2b9bff8u,0x2b99a88u};   /* a ship; XS S M L XL */
    const uint32_t vt=rradar_vt(object);
    for(unsigned i=0;i<sizeof(ships)/sizeof(*ships);i++) if(vt==ships[i]) return 1;
    return 0;
}
static int rahead_left_alone(const unsigned char *object) {
    for(unsigned j=0;j<pilot_slot_count && j<PILOT_SLOTS;j++) if(pilot_slots[j].object==object) return 1;
    for(unsigned j=1;rdisp_cam.valid && j<rdisp_cam.count;j++) if(rdisp_entry_key(rdisp_cam.bytes,j)==object) return 1;
    return 0;
}
static void rahead_reset(void) {memset(rahead_ships,0,sizeof(rahead_ships));rahead_count=0;}
/* The drawn pose at s steps from this one (stage 3's offset). */
static void rahead_pose(const rahead_ship *a,double s,rdisp_xf *out) {
    const double left=exp(-s*rahead_dt()/RAHEAD_TAU);double c[3],e[9];rdisp_xf d;
    rdisp_advance(&a->g,a->dp,a->w,s,&d);
    for(unsigned i=0;i<3;i++) {d.t[i]+=left*a->cp[i];c[i]=left*a->cr[i];}
    predict_exp(c,e);predict_mul(e,d.r,d.r);*out=d;
}
static int rahead_shown(unsigned place,double s,rdisp_xf *out) {
    if(place<1 || place>RAHEAD_SHIPS || !rahead_ships[place-1].id || rahead_ships[place-1].tick!=stats.issued) return 0;
    rahead_pose(&rahead_ships[place-1],s,out);return 1;
}
/* How far that is from the simulated ship's place at s. */
static double rahead_left(double s) {return exp(-s*rahead_dt()/RAHEAD_TAU);}   /* of the surprise, at s */
static void rahead_lead_of(const rahead_ship *a,double s,double left,double lead[3]) {
    for(unsigned i=0;i<3;i++) lead[i]=a->g.t[i]+s*a->dp[i]+left*a->cp[i]-(a->at[i]+s*a->step[i]);
}
/* The ship at this place in the table, if it's still that one and of this step. */
static const rahead_ship *rahead_at(unsigned place,uint64_t id) {
    return place && place<=RAHEAD_SHIPS && rahead_ships[place-1].id==id && id && rahead_ships[place-1].tick==stats.issued && rahead_ships[place-1].h>0?&rahead_ships[place-1]:NULL;
}
static void rahead_one(rahead_ship *a,const rdisp_item *it,double want) {
    rdisp_xf now,cont;double dp[3],w[3]={0},end[3];const int same=a->id==it->id && a->tick+1==stats.issued && a->parent==it->parent,had=a->id==it->id && a->tick+1==stats.issued;
    rdisp_xf_from(it->pose,&now);memset(dp,0,sizeof(dp));
    if(it->moved) {memcpy(dp,it->dp,sizeof(dp));memcpy(w,it->w,sizeof(w));}
    else if(had && !same) {   /* another zone: other axes, the same ship in the same motion */
        for(unsigned i=0;i<3;i++) dp[i]=a->body[0]*now.r[i]+a->body[1]*now.r[3+i]+a->body[2]*now.r[6+i];
        memcpy(w,a->w,sizeof(w));++rahead_carried;
    }
    const double speed=rdisp_norm3(dp);
    if(want*speed>RAHEAD_LEAD) want=RAHEAD_LEAD/speed;
    rdisp_xf g;rahead_arc(&now,dp,w,want,&g,end);
    if(same) {
        double ignored[3],e[9],turn[3],keep=exp(-rahead_dt()/RAHEAD_TAU);
        rahead_arc(&a->g,a->dp,a->w,1.0+want-a->h,&cont,ignored);
        predict_mul_transposed(cont.r,g.r,e);predict_log(e,turn);
        for(unsigned i=0;i<3;i++) {a->cp[i]=keep*(a->cp[i]+cont.t[i]-g.t[i]);a->cr[i]=keep*(a->cr[i]+turn[i]);}
        const double p=rdisp_norm3(a->cp);if(p>rahead_jump_max) rahead_jump_max=p;
        if(!(p<RAHEAD_SNAP) || !(rdisp_norm3(a->cr)<RAHEAD_SNAP_ANGLE)) {memset(a->cp,0,sizeof(a->cp));memset(a->cr,0,sizeof(a->cr));++rahead_snaps;}
    } else {memset(a->cp,0,sizeof(a->cp));memset(a->cr,0,sizeof(a->cr));}
    a->id=it->id;a->tick=stats.issued;a->object=it->object;a->parent=it->parent;a->h=want;a->g=g;
    memcpy(a->dp,end,sizeof(end));memcpy(a->w,w,sizeof(w));memcpy(a->at,now.t,sizeof(a->at));memcpy(a->step,dp,sizeof(dp));
    for(unsigned i=0;i<3;i++) a->body[i]=predict_dot3(dp,now.r+3*i);
    double lead[3];rahead_lead_of(a,0,1.0,lead);const double l=rdisp_norm3(lead);
    if(l>rahead_lead_max) rahead_lead_max=l;
}
/* What appears where a ship drawn ahead died (a measurement: an explosion or a wreck is drawn where it's simulated, a lead behind
 * where the ship was drawn; status kinds= vtable:count:distance). */
#define RAHEAD_GRAVES 16u
#define RAHEAD_KINDS 12u
typedef struct {uint64_t tick;unsigned char *parent;double at[3];} rahead_grave;
static rahead_grave rahead_graves[RAHEAD_GRAVES];
static struct {uint32_t vt;unsigned count;double away;} rahead_kinds[RAHEAD_KINDS];
static uint64_t rahead_died;
static void rahead_mourn(const rdisp_item *it) {
    for(unsigned r=0;r<RAHEAD_GRAVES;r++) {
        const rahead_grave *v=&rahead_graves[r];
        if(!v->tick || stats.issued>v->tick+4u || v->parent!=it->parent) continue;
        double d[3];for(unsigned k=0;k<3;k++) d[k]=(double)it->pose[k]-v->at[k];
        const double away=rdisp_norm3(d);
        if(!(away<300.0)) continue;
        const uint32_t vt=rradar_vt(it->object);
        for(unsigned k=0;k<RAHEAD_KINDS;k++) if(!rahead_kinds[k].count || rahead_kinds[k].vt==vt) {rahead_kinds[k].vt=vt;++rahead_kinds[k].count;rahead_kinds[k].away=away;break;}
        return;
    }
}
/* Once a step, after stage 3's sample of it. items[].ahead: the place in the table (+1), carried from the step before. */
static void rahead_step(void) {
    if(!rahead_armed) return;
    const double h=rahead_h();
    rahead_ramp+=(rahead_on && h>0?1.0:-1.0)/RAHEAD_RAMP;
    if(rahead_ramp>1) rahead_ramp=1;
    if(rahead_ramp<=0) {rahead_ramp=0;if(rahead_count) {rahead_reset();for(unsigned i=0;i<rdisp_item_count[rdisp_gen];i++) rdisp_items[rdisp_gen][i].ahead=0;}return;}
    LARGE_INTEGER t0,t1;QueryPerformanceCounter(&t0);
    rdisp_item *items=rdisp_items[rdisp_gen];const unsigned n=rdisp_item_count[rdisp_gen];unsigned next=0,count=0;
    const unsigned char *ship=stats.slot>=1 && stats.slot<=PILOT_SLOTS?pilot_slots[stats.slot-1].object:NULL;
    const int me=ship?rdisp_lookup(rdisp_gen,ship):-1;
    /* those of the step before that are not here any more free their places first */
    static unsigned char seen[RAHEAD_SHIPS];memset(seen,0,sizeof(seen));
    for(unsigned i=0;i<n;i++) {
        rdisp_item *it=&items[i];
        if(it->ahead && rahead_ships[it->ahead-1].id!=it->id) it->ahead=0;
        if(it->ahead) seen[it->ahead-1]=1;
    }
    for(unsigned i=0;i<RAHEAD_SHIPS;i++) if(!seen[i] && rahead_ships[i].id) {
        if(rahead_ships[i].tick+1u==stats.issued && rshot_live(rahead_ships[i].id)!=rahead_ships[i].object) {   /* it died */
            rahead_grave *r=&rahead_graves[rahead_died++%RAHEAD_GRAVES];r->tick=stats.issued;r->parent=rahead_ships[i].parent;memcpy(r->at,rahead_ships[i].at,sizeof(r->at));
        }
        rahead_ships[i].id=0;
    }
    for(unsigned i=0;i<n;i++) {
        rdisp_item *it=&items[i];
        if(it->fresh && rahead_died) rahead_mourn(it);
        if(!it->ahead) {
            if(!it->moved || it->other || it->parent!=rdisp_zone || rdisp_norm3(it->dp)<RAHEAD_REST) continue;
            if(!rahead_is_ship(it->object)) {it->other=1;continue;}   /* asked once */
        }
        if(rahead_left_alone(it->object)) {if(it->ahead) {rahead_ships[it->ahead-1].id=0;it->ahead=0;}continue;}
        double fade=1.0;
        if(me>=0 && items[me].parent==it->parent) {
            double d[3];for(unsigned k=0;k<3;k++) d[k]=(double)it->pose[k]-(double)items[me].pose[k];
            const double away=rdisp_norm3(d);
            fade=away<RAHEAD_NEAR?1.0:(RAHEAD_FAR-away)/(RAHEAD_FAR-RAHEAD_NEAR);
        }
        if(!(fade>0)) {if(it->ahead) {rahead_ships[it->ahead-1].id=0;it->ahead=0;}continue;}
        if(!it->ahead) {
            while(next<RAHEAD_SHIPS && rahead_ships[next].id) ++next;
            if(next>=RAHEAD_SHIPS) {++rahead_full;continue;}
            it->ahead=(unsigned short)(next+1u);rahead_ships[next].tick=0;
        }
        rahead_one(&rahead_ships[it->ahead-1],it,h*rahead_ramp*fade);++count;
    }
    rahead_count=count;if(count>rahead_count_max) rahead_count_max=count;
    ++rahead_steps;rahead_drawn+=count;
    QueryPerformanceCounter(&t1);const uint64_t us=rf_us(t1.QuadPart-t0.QuadPart);
    rahead_us_sum+=us;if(us>rahead_us_max) rahead_us_max=us;
}
/* The lead in steps of a ship by its component (the manual aim's correction): 0 when it's not drawn ahead. */
static double rahead_steps_of(const void *object) {
    if(!rahead_armed || !(rahead_ramp>0) || !object) return 0.0;
    for(unsigned i=0;i<RAHEAD_SHIPS;i++)
        if(rahead_ships[i].id && rahead_ships[i].object==object && rahead_ships[i].tick+1u>=stats.issued) return rahead_ships[i].h;
    return 0.0;
}
/* The lead marker, and the boxes where lockstep_hud_boxes.h does not place them: X4's scripts do, in slot 6, by the ships' simulated
 * poses. In their scope (lockstep_own_predict_hud.h) the ships have their drawn ones, as in slot 10: the last step's guess, a
 * step on. The own player's target first, then the others, RAHEAD_HUD at most. A ship may have died since that step: its
 * ID must still be live in X4's registry. */
static unsigned char *paim_slot_target(unsigned slot);
#define RAHEAD_HUD 64u
static __declspec(align(64)) unsigned char rahead_blocks[RAHEAD_HUD][RDISP_BLOCK_BYTES];
static struct {unsigned char *slot,*engine;} rahead_hud[RAHEAD_HUD];
static unsigned rahead_hud_count;
static uint64_t rahead_huds;
static void rahead_hud_one(const rahead_ship *a,unsigned bank,double offset) {
    unsigned char *parent=NULL,*block=NULL,*mine=rahead_blocks[rahead_hud_count%RAHEAD_HUD];float pose[16];rdisp_xf d;
    if(rahead_hud_count>=RAHEAD_HUD || !a->id || a->tick+1u<stats.issued || rshot_live(a->id)!=a->object) return;
    unsigned char *vc=rdisp_vc(a->object,bank);
    if(!sample_read(vc,&parent,8) || parent!=a->parent || !sample_read(vc+RDISP_VC_BLOCK,&block,8) || !block || ((uintptr_t)block&15) ||
       !sample_read(block,mine,RDISP_BLOCK_BYTES)) return;
    memcpy(pose,mine,64);if(!rdisp_finite(pose)) return;
    rahead_pose(a,(double)(stats.issued-a->tick)+offset,&d);rdisp_xf_to(&d,pose);
    for(unsigned i=0;i<4;i++) memcpy(mine+16*i,pose+4*i,12);
    if(InterlockedCompareExchangePointer((void*volatile*)(vc+RDISP_VC_BLOCK),mine,block)!=block) return;
    rahead_hud[rahead_hud_count].slot=vc+RDISP_VC_BLOCK;rahead_hud[rahead_hud_count].engine=block;++rahead_hud_count;++rahead_huds;
}
static void rahead_hud_enter(void) {
    unsigned bank=2,first=RAHEAD_SHIPS;
    rahead_hud_count=0;
    if(!rahead_armed || !rahead_count || !stats.slot || !sample_read(X4P(RDISP_VIEW_INDEX),&bank,4) || bank>1) return;
    const unsigned char *target=paim_slot_target(stats.slot);const double offset=opred_hud_offset();
    for(unsigned i=0;target && i<RAHEAD_SHIPS && first==RAHEAD_SHIPS;i++) if(rahead_ships[i].id && rahead_ships[i].object==target) first=i;
    if(first<RAHEAD_SHIPS) rahead_hud_one(&rahead_ships[first],bank,offset);
    for(unsigned i=0;i<RAHEAD_SHIPS && rahead_hud_count<RAHEAD_HUD;i++) if(i!=first && rahead_ships[i].id) rahead_hud_one(&rahead_ships[i],bank,offset);
}
static void rahead_hud_leave(void) {
    while(rahead_hud_count) {
        const unsigned i=--rahead_hud_count;
        __try {InterlockedCompareExchangePointer((void*volatile*)rahead_hud[i].slot,rahead_hud[i].engine,rahead_blocks[i]);}   /* another pointer there: X4's, it stands */
        __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {}
    }
}
static int rahead_arm(int on) {
    if(on!=0 && on!=1) return 0;
    if(rahead_armed) return 1;   /* again after a loading-UI reload: the player's switch stays */
    if(stats.issued || !rdisp_motion_mode || !opred_armed) return 0;
    rahead_reset();rahead_ramp=0;rahead_on=on;rahead_armed=1;
    ophud_more_enter=rahead_hud_enter;ophud_more_leave=rahead_hud_leave;
    return 1;
}
static void rahead_restore(void) {
    rahead_armed=0;rahead_on=0;
    if(ophud_more_enter==rahead_hud_enter) {ophud_more_enter=NULL;ophud_more_leave=NULL;}
}
static int rahead_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity," ahead: armed=%d on=%d ramp=%.2f h=%.1f huds=%llu ships=%u/%u steps=%llu drawn=%llu snaps=%llu full=%llu carried=%llu lead_max=%.0f jump_max=%.1f us=%.1f/%llu",
        rahead_armed,rahead_on,rahead_ramp,rahead_h(),(unsigned long long)rahead_huds,rahead_count,rahead_count_max,(unsigned long long)rahead_steps,(unsigned long long)rahead_drawn,
        (unsigned long long)rahead_snaps,(unsigned long long)rahead_full,(unsigned long long)rahead_carried,rahead_lead_max,rahead_jump_max,
        rahead_steps?(double)rahead_us_sum/(double)rahead_steps:0.0,(unsigned long long)rahead_us_max);
    if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n," died=%llu kinds=",(unsigned long long)rahead_died);
    for(unsigned k=0;k<RAHEAD_KINDS && rahead_kinds[k].count && n>0 && (size_t)n<capacity;k++)
        n+=snprintf(out+n,capacity-(size_t)n,"%x:%u:%.0f,",rahead_kinds[k].vt,rahead_kinds[k].count,rahead_kinds[k].away);
    return n>0 && (size_t)n<capacity?n:0;
}
