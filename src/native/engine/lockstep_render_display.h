/* Display transforms between two steps, stages 2 and 3 of reports/LOCKSTEP-RENDER-FRAMES-20261101.txt,
 * DEFAULT OFF (Windows gate, stop reason 183). Both need native_gate_render_fps (lockstep_render_frames.h).
 *   native_gate_render_camera = 'extrapolate' | 'interpolate' (true = 'extrapolate')
 *       stage 2: the player camera (cockpit mouse look and head look, the chase camera; of the slot this
 *       client presents) moves in the render-only frames;
 *   native_gate_render_motion = 'extrapolate' | 'interpolate' (true = 'extrapolate')
 *       stage 3: the moving objects of the camera's zone move in the render-only frames.
 * Display only. All of it runs on the MoveWorker inside VBI slot 10 (the render RNG split's wrapper,
 * render_rng_execute) and is undone before slot 10 returns, also on an exception (the wrapper's __finally).
 * No simulation slot, pass or job runs while it is in place: in a render-only frame only slot 10 runs
 * (stage 1); in a step frame the pathing pass is joined before the slots, the mass traffic and region
 * passes start after them, and slot 11 comes after slot 10. Nothing is ever written back.
 *
 * What the renderer reads (X4.exe 9.00, read in the binary, pinned below):
 *   - The view cache of a component for bank A (object+0xe0+A*0x80, A = *0x38f4ee0 on the MoveWorker):
 *     +0x00 the cached parent, +0x10/+0x18 the children (begin/end of a vector of component pointers,
 *     PropagateCacheFlags 0x3d46b0 -> CopyToViewCache 0x997be0, each entry holds a reference), +0x28 the
 *     pose block: a 0x70-byte, 16-byte aligned allocation (0x3d4845), +0x00 the translation, +0x10/+0x20/
 *     +0x30 the rotation rows (the local axes in the parent's frame), +0x40 the scale. The render walk
 *     0x3de630 composes every model-view from these blocks (mulps from the block: aligned) and falls back
 *     to the component's own transform only when the pointer is NULL.
 *   - The player camera's view bank for bank A (camera = *(g_Universe 0x3d198f8)+0x3d0, table =
 *     camera+0x30+A*0x2b0): +0x00 the anchor (camera+0x770, referenced), entries of 0x50 bytes {key,
 *     pad, translation row, three rotation rows} inline at +0x10 (capacity +0x290, inline while 8,
 *     otherwise +0x10 holds the heap pointer), count +0x2a0. The refill 0x9799f0 (slot 3, write index,
 *     made the read index by the swap) writes entry 0 for the root (key 0), then the anchor and each live
 *     parent (+0x70) up the tree, each the camera's pose in that component's frame (GetOffset 0x97a300).
 *     The reader 0x979ef0 composes a pose with the entry of the asked component, or with the anchor's
 *     entry and then the view caches (0x3dde10) for a component that has none (the cockpit below the
 *     ship). The render's eye 0x9835a0 is the entry of the scene's zone, stored inverted at camera+0x890
 *     (0x40 bytes) for the frame.
 * So the camera relative to the cockpit, and every object relative to the cockpit through the pose
 * blocks, decide the picture; the zone-level entries decide the eye, culling and LOD.
 *
 * Timing (the display offset s, in steps, of what a slot 10 call draws). A step's picture is built in
 * its slot 10 and presented by the next FrameTick: the start of the first render-only frame of the gap
 * (t_first). A render-only frame starting at t is presented by the FrameTick after it, at about
 * t + max(frame interval, measured frame period). So s = (t + max(interval, estimate) - t_first) / T,
 * T = 1/native_gate_tick_hz, clamped to 0..1 (1 = the next step's presentation). The step frame is s 0.
 * (That is native_gate_render_clock = 'gap'; the gate's own 'best' draws it until a steady clock proves better; 'steady' runs one display clock for every frame instead, and
 * RENDER_DISPLAY counts the judder either way: see the display clock below.)
 *   extrapolate  a render-only frame draws pose(N) advanced by s along the motion N-1 -> N (no delay;
 *                the step frame itself is the simulation's; overshoot on a change, gone at the next step);
 *   interpolate  every frame, the step frame included, draws pose(N-1) advanced by s (s - 1 relative
 *                to N): never off the simulated path between two steps, everything one step late.
 * Motion: position linear, rotation along the shortest arc (R(s) = Exp(s w) R_N, w = Log(R_N R_{N-1}^T),
 * the local rotation vector, lockstep_pilot_predict.h's helpers). A step of more than 1000 m or 0.5 rad
 * (a teleport, a highway or zone change, a respawn) is drawn as simulated (snaps=).
 *
 * Stage 3, objects. In each step frame (slot 10 entry, before any presentation hook writes): the zone =
 * the first view-bank entry from the anchor up that is of class 0x6d (IsOfClass, vtable +0x11e8, the zone
 * the camera's render takes), its children for bank A (at most RDISP_ITEMS, capped=), each with its
 * runtime ID (+8), its pose block pointer and the block's first 64 bytes; matched with the previous step
 * by pointer and ID (same cached parent). In a frame that draws an offset, every child that moved gets a
 * private block: the engine's 0x70 bytes copied, the pose written (w lanes kept), and the view cache's
 * +0x28 pointer swapped to it by compare-and-swap; after slot 10 the engine's pointer goes back by
 * compare-and-swap. A block whose pointer or pose is no longer the sampled one is left alone (stale=);
 * one a predictor presents itself is left alone (owned=, below). The children of a moved object (its
 * turrets, cockpit, docked ships) follow through their parent.
 * Stage 2, camera. In each step frame the view bank (keys, poses) and, for each chain member, its pose
 * block pointer and pose. C = the camera's pose in the anchor's frame (entry 1); its motion N-1 -> N
 * (same anchor, else reset) gives C' at the frame's offset and D = C' C^-1, a change in the camera's own
 * frame. Every entry X becomes D M_X: the camera moves, the world does not. When a chain member K (the
 * own ship) is drawn displaced (stage 3, an override or a predictor's swap: its block pointer or pose
 * differs from the sample), the entries above it follow it: with P its parent's entry, M_P' = D M_K S'_K
 * (S'_K its displayed pose) and every entry from P up (and the root) becomes G M_X, G = M_P' M_P^-1. The
 * written entries go back after slot 10 when the bank still is what was written (otherwise foreign=, X4's bank
 * stays, rdisp_mark_kept); in a render-only frame the eye camera+0x890 that slot 10 recomputed from them goes back too, so
 * outside slot 10 everything is as stage 1 leaves it. The table is written whenever stage 2 is on (D) or
 * stage 3 is on and a chain member is displaced (G), in the frames that draw an offset.
 * Not covered (visible, not desync sources): the HUD (slot 6 is not run in a render-only frame: brackets and
 * the crosshair stay at the step's projection; the HUD radar's camera: lockstep_render_radar.h; bullets, which are
 * in no zone's children vector: lockstep_render_shots.h), particles and effects that are not components, objects
 * outside the camera's zone, the view-block cache of a step frame filled before slot 10 (interpolate
 * mode; cam_cached=), new input (still applied at the next step: the camera shows the camera's own motion
 * between the two last steps, not a mouse movement made since; a non-consuming read of X4's pending input
 * queue is the open RE item of report section 6).
 *
 * Hook interface for a display predictor (e.g. lockstep_own_predict.h), all on the MoveWorker in slot 10:
 *   rdisp_display_offset()   the offset s the world is drawn at in this slot 10 call, in steps relative
 *                            to the admitted step (step frame 0, interpolate -1..0, otherwise 0..1); 0
 *                            outside slot 10 or without render-only frames. Assign it to a predictor's
 *                            own pointer (opred_display_offset = rdisp_display_offset) at arm.
 *   rdisp_owns               a predictor's int owns(const void *component): 1 = it swaps that component's
 *                            pose itself in this call; stage 3 leaves it alone (owned=). Its swap must
 *                            happen in predict_present_enter, which runs after rdisp_sample and before
 *                            rdisp_enter: the camera bank then follows its displayed pose.
 *   rdisp_override(c, pose)  or let this layer do it: from rdisp_sample until rdisp_enter (i.e. inside
 *                            predict_present_enter), up to RDISP_OVERRIDES components per call, a pose
 *                            (12 floats: translation, x, y, z rows, in the parent's frame) to draw
 *                            instead; swapped and restored with stage 3's mechanism, the camera bank
 *                            follows. Needs either key armed and active (from the gate's first tick);
 *                            returns 1 when accepted.
 * Fail closed: a pose block pointer that does not hold what was written when it goes back, a nested entry,
 * stop the gate (183, why=). Pins (checked on the gate's first tick, not at arm: before the start X4.exe is
 * not verified and image is NULL): the bank reader 0x979ef0, the refill 0x9799f0, the eye 0x9835a0, the render
 * walk 0x3de630 and PropagateCacheFlags 0x3d46b0 (.pdata extents); a mismatch stops the gate (183, why=pins).
 * finish() stops new entries; an open call restores in its own __finally.
 * Status RENDER_DISPLAY (gate.render_display_status) and rows RENDER_DISPLAY_ROW per drawn frame
 * (gate.render_display_row, native_gate_render_display_rows = true). */
#define RDISP_STOP_REASON 183u
#define RDISP_VIEW_INDEX 0x38f4ee0u      /* the MoveWorker's read bank (0x979ef0, 0x3de630) */
#define RDISP_UNIVERSE 0x3d198f8u
#define RDISP_CAMERA 0x3d0u
#define RDISP_TABLE 0x30u
#define RDISP_TABLE_STRIDE 0x2b0u
#define RDISP_TABLE_ENTRIES 0x10u
#define RDISP_TABLE_CAPACITY 0x290u
#define RDISP_TABLE_COUNT 0x2a0u
#define RDISP_TABLE_INLINE 8u
#define RDISP_ENTRY 0x50u
#define RDISP_ENTRY_POSE 0x10u
#define RDISP_EYE 0x890u
#define RDISP_EYE_BYTES 0x40u
#define RDISP_CAMERA_BLOCKS 0x8e8u       /* the camera's view-block cache in use (cleared by 0x97a160) */
#define RDISP_VC 0xe0u
#define RDISP_VC_STRIDE 0x80u
#define RDISP_VC_CHILDREN 0x10u
#define RDISP_VC_BLOCK 0x28u
#define RDISP_BLOCK_BYTES 0x70u
#define RDISP_ID 0x08u
#define RDISP_CLASS_SLOT 0x11e8u
#define RDISP_ZONE_CLASS 0x6d
#define RDISP_ITEMS 4096u
#define RDISP_HASH_BITS 13u
#define RDISP_HASH (1u<<RDISP_HASH_BITS)
#define RDISP_CHAIN_MAX 24u
#define RDISP_OVERRIDES 4u
#define RDISP_SNAP_POSITION 1000.0       /* m per step */
#define RDISP_SNAP_ANGLE 0.5             /* rad per step */
#define RDISP_ROWS 1024u
#define RDISP_BUCKETS 8u
enum {RDISP_OFF,RDISP_EXTRAPOLATE,RDISP_INTERPOLATE};
typedef struct {double r[9],t[3];} rdisp_xf;   /* p_parent = p_local R + t; R's rows are the local axes */
typedef struct {
    unsigned char *object,*block,*parent;uint64_t id;
    float pose[16];                             /* the block's first 64 bytes at the step */
    double dp[3],w[3];                          /* motion N-1 -> N: translation, local rotation vector */
    unsigned char motion,moved,snap,other,fresh;   /* other: no ship (lockstep_render_ahead.h asked once); fresh: not there a step ago */
    unsigned short ahead;                       /* its place there (+1): drawn ahead of the simulation */
} rdisp_item;
static void rahead_step(void);                  /* lockstep_render_ahead.h: after the step's sample */
static unsigned rahead_count;
static int rahead_shown(unsigned place,double s,rdisp_xf *out);
typedef struct {unsigned char *slot,*engine,*mine;} rdisp_swap;
typedef struct {void *object;float pose[12];} rdisp_override_entry;
typedef struct {uint64_t n;double sum,max;uint64_t bucket[RDISP_BUCKETS];} rdisp_stat;
typedef struct {uint64_t seq,tick,wall_ms;double s,cam_rad,cam_m,disp_m;unsigned kind,moved,swapped,stale,table;} rdisp_row;
static const double rdisp_pos_edges[RDISP_BUCKETS-1]={0.001,0.01,0.03,0.1,0.3,1.0,3.0};
static int rdisp_camera_mode,rdisp_motion_mode,rdisp_armed,rdisp_pending,rdisp_rows_on,rdisp_pins_checked,rdisp_restored=1;
static volatile LONG rdisp_active;
static volatile LONG64 rdisp_failures;
static const char *rdisp_stage="off",*rdisp_why="-";
/* Tests only: replaces IsOfClass. */
static int (*rdisp_is_a_override)(void *object,int cls);
/* The hook interface (above). */
static int (*rdisp_owns)(const void *object);
static int (*rdisp_claimed)(uint64_t id);                 /* 1: another display layer draws the component of that ID itself (stage 3 leaves it) */
static uint64_t rdisp_claimed_n;
/* ---- the call being drawn (MoveWorker, slot 10) ---- */
static int rdisp_window,rdisp_render_frame;
static volatile int rdisp_open;
static volatile DWORD rdisp_open_thread;
static double rdisp_s_time,rdisp_s_world,rdisp_s_camera;
static unsigned rdisp_bank;
/* ---- stage 3 ---- */
static rdisp_item rdisp_items[2][RDISP_ITEMS];
static uint32_t rdisp_hash[2][RDISP_HASH];
static unsigned rdisp_item_count[2],rdisp_gen;
static int rdisp_items_valid;
static unsigned char *rdisp_zone;
static __declspec(align(64)) unsigned char rdisp_blocks[RDISP_ITEMS+RDISP_OVERRIDES][RDISP_BLOCK_BYTES];
static rdisp_swap rdisp_swaps[RDISP_ITEMS+RDISP_OVERRIDES];
static unsigned rdisp_swap_count;
static rdisp_override_entry rdisp_overrides[RDISP_OVERRIDES];
static unsigned rdisp_override_count;
/* ---- stage 2 ---- */
static struct {
    int valid;unsigned char *camera,*table,*entries,*anchor;uint64_t count;
    unsigned char bytes[RDISP_CHAIN_MAX*RDISP_ENTRY];        /* the entries at the step */
    unsigned char *chain_block[RDISP_CHAIN_MAX],*chain_parent[RDISP_CHAIN_MAX];
    float chain_pose[RDISP_CHAIN_MAX][16];int chain_ok[RDISP_CHAIN_MAX];
    rdisp_xf anchor_pose;                                       /* C: the camera in the anchor's frame */
} rdisp_cam;
static rdisp_xf rdisp_cam_last;static unsigned char *rdisp_cam_last_anchor;static int rdisp_cam_last_valid;
static double rdisp_cam_dp[3],rdisp_cam_w[3];static int rdisp_cam_motion,rdisp_cam_last_motion;
static unsigned char rdisp_cam_saved[RDISP_CHAIN_MAX][64],rdisp_cam_written[RDISP_CHAIN_MAX][64],rdisp_eye_saved[RDISP_EYE_BYTES];
static unsigned rdisp_cam_open_count;static int rdisp_eye_open;
/* ---- accounting ---- */
static uint64_t rdisp_samples,rdisp_sample_fail,rdisp_sample_us,rdisp_sample_us_sum,rdisp_sample_us_max,rdisp_frames,rdisp_step_frames,rdisp_render_frames;
static uint64_t rdisp_apply_us,rdisp_apply_us_sum,rdisp_apply_us_max,rdisp_items_max,rdisp_capped,rdisp_zone_missing,rdisp_moved_last;
static uint64_t rdisp_swapped,rdisp_restores,rdisp_owned,rdisp_overridden,rdisp_override_refused,rdisp_stale,rdisp_snaps,rdisp_reparented;
static uint64_t rdisp_cam_written_n,rdisp_cam_restored,rdisp_cam_identity,rdisp_cam_stale,rdisp_cam_snaps,rdisp_cam_resets,rdisp_cam_cached;
static uint64_t rdisp_chain,rdisp_chain_parent,rdisp_eye_restored,rdisp_foreign,rdisp_nested,rdisp_last_tick;
static double rdisp_s_last,rdisp_s_max,rdisp_disp_m,rdisp_disp_rad,rdisp_cam_rad_max,rdisp_cam_m_max;
static rdisp_stat rdisp_err_m,rdisp_err_rad,rdisp_cam_err_m,rdisp_cam_err_rad;
static rdisp_row rdisp_rows[RDISP_ROWS];
static uint64_t rdisp_row_seq;
static const struct {unsigned rva,size;const char *sha;} rdisp_pin_table[]={
    {0x979ef0u,0x264u,"81de8348fb8fc02d3c34c7a8a35b225a0c29b0a1b2ac668597f57da80ecd88ca"},   /* the view-bank reader */
    {0x9799f0u,0x2e6u,"5f15d5c3f7ab81f3f044910eade398bf4aec1a6acd019490797f985bcb1fd46f"},   /* the view-bank refill */
    {0x9835a0u,0x453u,"c8435e8772e0ad16ef9267fd6e3f0b42566153798dc90f13580cdcaecf98b483"},   /* the render's eye */
    {0x3de630u,0x7e5u,"c76f237791494750478ffd518026d62295ce3177c1d958b85782b8cd9b08220f"},   /* the render walk's pose blocks */
    {0x3d46b0u,0x3ccu,"84f77bb26750e1f20ccb53d4bc8863a9aa18119da21e6d1648e4659fdedc7784"}};  /* PropagateCacheFlags */
static int rdisp_pins(void) {
    if(!rdisp_pins_checked) {
        int ok=1;
        for(unsigned i=0;ok && i<sizeof(rdisp_pin_table)/sizeof(*rdisp_pin_table);i++) ok=hash_ok(X4P(rdisp_pin_table[i].rva),rdisp_pin_table[i].size,rdisp_pin_table[i].sha);
        rdisp_pins_checked=ok?1:-1;
    }
    return rdisp_pins_checked==1;
}
static int rdisp_fail(const char *why) {
    if(!strcmp(rdisp_why,"-")) rdisp_why=why;
    rdisp_stage="failed";InterlockedIncrement64(&rdisp_failures);return 0;
}
/* ---- pose arithmetic (double; rows convention as lockstep_pilot_predict.h) ---- */
static int rdisp_finite(const float f[16]) {
    for(unsigned i=0;i<16;i++) if((i&3)!=3 && !isfinite(f[i])) return 0;
    return 1;
}
static void rdisp_xf_from(const float f[16],rdisp_xf *x) {
    for(unsigned i=0;i<3;i++) {x->t[i]=f[i];for(unsigned j=0;j<3;j++) x->r[3*i+j]=f[4*(i+1)+j];}
}
static void rdisp_xf_to(const rdisp_xf *x,float f[16]) { /* the w lanes stay */
    for(unsigned i=0;i<3;i++) {f[i]=(float)x->t[i];for(unsigned j=0;j<3;j++) f[4*(i+1)+j]=(float)x->r[3*i+j];}
}
static void rdisp_identity(rdisp_xf *x) {
    memset(x,0,sizeof(*x));x->r[0]=x->r[4]=x->r[8]=1.0;
}
/* a, then b (a in b's frame): p_b = (p R_a + t_a) R_b + t_b. */
static void rdisp_compose(const rdisp_xf *a,const rdisp_xf *b,rdisp_xf *out) {
    rdisp_xf c;predict_mul(a->r,b->r,c.r);
    for(unsigned j=0;j<3;j++) c.t[j]=a->t[0]*b->r[j]+a->t[1]*b->r[3+j]+a->t[2]*b->r[6+j]+b->t[j];
    *out=c;
}
static int rdisp_inverse(const rdisp_xf *a,rdisp_xf *out) {
    const double *m=a->r;
    double c[9]={m[4]*m[8]-m[5]*m[7],m[2]*m[7]-m[1]*m[8],m[1]*m[5]-m[2]*m[4],
                 m[5]*m[6]-m[3]*m[8],m[0]*m[8]-m[2]*m[6],m[2]*m[3]-m[0]*m[5],
                 m[3]*m[7]-m[4]*m[6],m[1]*m[6]-m[0]*m[7],m[0]*m[4]-m[1]*m[3]};
    double det=m[0]*c[0]+m[1]*c[3]+m[2]*c[6];
    if(!(fabs(det)>1e-12)) return 0;
    rdisp_xf v;
    for(unsigned i=0;i<9;i++) v.r[i]=c[i]/det;
    for(unsigned j=0;j<3;j++) v.t[j]=-(a->t[0]*v.r[j]+a->t[1]*v.r[3+j]+a->t[2]*v.r[6+j]);
    *out=v;return 1;
}
/* The motion from a (step N-1) to b (step N): the translation and the local rotation vector (R_b = Exp(w) R_a). */
static void rdisp_motion_of(const rdisp_xf *a,const rdisp_xf *b,double dp[3],double w[3]) {
    double e[9];
    for(unsigned i=0;i<3;i++) dp[i]=b->t[i]-a->t[i];
    predict_mul_transposed(b->r,a->r,e);predict_log(e,w);
}
/* b advanced by s steps along that motion (s = -1: a, 0: b, 1: one more step). */
static void rdisp_advance(const rdisp_xf *b,const double dp[3],const double w[3],double s,rdisp_xf *out) {
    double ws[3]={s*w[0],s*w[1],s*w[2]},e[9];rdisp_xf c;
    predict_exp(ws,e);predict_mul(e,b->r,c.r);
    for(unsigned i=0;i<3;i++) c.t[i]=b->t[i]+s*dp[i];
    *out=c;
}
static double rdisp_norm3(const double v[3]) {return sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);}
static int rdisp_is_identity(const rdisp_xf *x) {
    static const double id[9]={1,0,0,0,1,0,0,0,1};
    for(unsigned i=0;i<9;i++) if(fabs(x->r[i]-id[i])>1e-9) return 0;
    return rdisp_norm3(x->t)<=1e-6;
}
static void rdisp_stat_add(rdisp_stat *s,double v,const double *edges) {
    if(!(v>=0)) v=1e30;
    ++s->n;s->sum+=v;if(v>s->max) s->max=v;
    if(edges) {unsigned b=0;while(b<RDISP_BUCKETS-1 && v>=edges[b]) ++b;++s->bucket[b];}
}
/* Prediction error of the constant-motion step: what extrapolating (prev motion, s = 1) gives against
 * the pose the simulation then had. */
static void rdisp_error(const rdisp_xf *prev,const double dp[3],const double w[3],const rdisp_xf *now,rdisp_stat *m,rdisp_stat *rad) {
    rdisp_xf guess;rdisp_advance(prev,dp,w,1.0,&guess);
    double d[3]={now->t[0]-guess.t[0],now->t[1]-guess.t[1],now->t[2]-guess.t[2]};
    rdisp_stat_add(m,rdisp_norm3(d),rdisp_pos_edges);rdisp_stat_add(rad,predict_angle(now->r,guess.r),NULL);
}
/* ---- reading the engine ---- */
static int rdisp_is_zone(unsigned char *object) {
    if(rdisp_is_a_override) return rdisp_is_a_override(object,RDISP_ZONE_CLASS);
    void **vtable=NULL;unsigned char (*is_a)(void *,int)=NULL;
    if(!sample_read(object,&vtable,8) || !vtable || !sample_read((unsigned char*)vtable+RDISP_CLASS_SLOT,&is_a,8) || !is_a) return 0;
    return is_a(object,RDISP_ZONE_CLASS)!=0;
}
static unsigned char *rdisp_vc(unsigned char *object,unsigned bank) {return object+RDISP_VC+bank*RDISP_VC_STRIDE;}
/* The player camera's view bank for the bank: table, entries, count, anchor. */
static int rdisp_table(unsigned bank,unsigned char **camera,unsigned char **table,unsigned char **entries,uint64_t *count,unsigned char **anchor) {
    unsigned char *universe=NULL;uint64_t capacity=0;
    if(!sample_read(X4P(RDISP_UNIVERSE),&universe,8) || !universe || !sample_read(universe+RDISP_CAMERA,camera,8) || !*camera) return 0;
    *table=*camera+RDISP_TABLE+bank*RDISP_TABLE_STRIDE;
    if(!sample_read(*table+RDISP_TABLE_CAPACITY,&capacity,8) || !sample_read(*table+RDISP_TABLE_COUNT,count,8) ||
       !sample_read(*table,anchor,8)) return 0;
    if(capacity==RDISP_TABLE_INLINE) *entries=*table+RDISP_TABLE_ENTRIES;
    else if(!sample_read(*table+RDISP_TABLE_ENTRIES,entries,8)) return 0;
    return *entries && *anchor && *count>=2 && *count<=RDISP_CHAIN_MAX && *count<=capacity;
}
static unsigned char *rdisp_entry_key(const unsigned char *bytes,unsigned i) {
    unsigned char *key;memcpy(&key,bytes+i*RDISP_ENTRY,8);return key;
}
static void rdisp_entry_pose(const unsigned char *bytes,unsigned i,float out[16]) {memcpy(out,bytes+i*RDISP_ENTRY+RDISP_ENTRY_POSE,64);}
/* ---- a camera's view bank written for one slot 10 call: is it still ours at the end? ----
 * The hand test of 6 Dec, player 2: stop 184 (own-ship prediction) at tick 4788, as the user pressed the external view button:
 * OWN_PREDICT follow=9715 written, 9714 restored, failures=1. [I] X4 rebuilt the player camera's bank inside that slot 10
 * call (the new view's chain), the followed entries held X4's bytes at the end, and that counted as a failure. A bank X4
 * replaced is X4's: it stays as a WHOLE (no entry of the old chain put into the new one, nothing written through the old
 * pointers, the eye neither), the call is counted and the next one starts from the bank as it is. Nothing to fail: the
 * banks are this client's drawing (every client has its own camera) and X4 refills them from the world in every step.
 * The mark holds the bank as written: the camera, the entries' place, the anchor, and every entry's bytes, keys included.
 * Kept: the camera is still the player's or in the universe's list (so it lives), and all of that reads the same. */
typedef struct {unsigned char *camera,*entries,*anchor;unsigned bank,count;unsigned char bytes[RDISP_CHAIN_MAX*RDISP_ENTRY];} rdisp_mark;
#define RDISP_CAMERA_LIST 0x2c0u         /* the universe's cameras (pointers) */
#define RDISP_CAMERA_LIST_COUNT 0x3c0u
#define RDISP_CAMERA_LIST_MAX 32u
static int rdisp_table_of(unsigned char *camera,unsigned bank,unsigned char **entries,uint64_t *count,unsigned char **anchor);
static void rdisp_mark_set(rdisp_mark *m,unsigned char *camera,unsigned char *entries,unsigned char *anchor,unsigned bank,unsigned count,const unsigned char *bytes) {
    m->camera=camera;m->entries=entries;m->anchor=anchor;m->bank=bank;m->count=count;memcpy(m->bytes,bytes,(size_t)count*RDISP_ENTRY);
}
static void rdisp_mark_pose(rdisp_mark *m,unsigned i,const unsigned char pose[64]) {memcpy(m->bytes+i*RDISP_ENTRY+RDISP_ENTRY_POSE,pose,64);}
static int rdisp_mark_kept(const rdisp_mark *m) {
    unsigned char *universe=NULL,*camera=NULL,*entries=NULL,*anchor=NULL,now[RDISP_CHAIN_MAX*RDISP_ENTRY];uint64_t count=0,cameras=0;
    if(!image || !sample_read(X4P(RDISP_UNIVERSE),&universe,8) || !universe) return 0;
    int lives=sample_read(universe+RDISP_CAMERA,&camera,8) && camera==m->camera;
    if(!lives && sample_read(universe+RDISP_CAMERA_LIST_COUNT,&cameras,8) && cameras<=RDISP_CAMERA_LIST_MAX)
        for(uint64_t c=0;c<cameras && !lives;c++) lives=sample_read(universe+RDISP_CAMERA_LIST+8*c,&camera,8) && camera==m->camera;
    return lives && rdisp_table_of(m->camera,m->bank,&entries,&count,&anchor) && entries==m->entries && anchor==m->anchor && count==m->count &&
        sample_read(entries,now,(size_t)count*RDISP_ENTRY) && !memcmp(now,m->bytes,(size_t)count*RDISP_ENTRY);
}
/* ---- the walking camera (stage 2 on foot; armed by native_gate_render_foot, lockstep_render_foot.h) ----
 * Found 26 Nov (the showcase's walk on a dock, user: walking looks stuttery). A walking player has no camera chain: the
 * camera is the player's own pose (lockstep_pilot_walk_camera.h), so entry 1 (the camera in its anchor's frame, the player)
 * stays the same from step to step and stage 2's motion C is nil: the walk itself is the anchor's motion in its room, which
 * only slot 3's refill puts into the entries above it. In a render-only frame the camera stood still and moved a whole step
 * at the next step frame, like everything else on foot (bodies are not the zone's children).
 * Here, while this client's own player walks (slot 1: lockstep_pilot_foot.h's state WALKING; slot k: its walk in
 * lockstep_pilot_foot_slots.h): the step's sample also takes entry 2, the camera in the anchor's parent (its room: on
 * client k the refill runs in the presentation scope, so the room P_k walks in) and its motion N-1 -> N, the same anchor and
 * the same key at 2, else none (walk_resets=); more than RDISP_WALK_SNAP_M or RDISP_SNAP_ANGLE in a step is drawn as
 * simulated (walk_snaps=). In a frame that draws the camera at s (stage 2's offset): M_2' = M_2 advanced by s along it, and
 * every entry from 2 up and the root becomes G M_X, G = M_2' M_2^-1; entry 1 keeps stage 2's own D (the camera on the
 * player): what X4 draws relative to the anchor (the HUD's anchor scene, the walking UI in front of the eye) stays on the
 * camera, the world moves by the walk. A displaced chain member above it (a moving ship the player walks in) follows as
 * stage 2 does, with G in place of D. Put back after slot 10 with the rest of the bank. RENDER_DISPLAY walk=on/frames/
 * resets/snaps/m_max.
 * A landing (27 Nov, the jump): the step at which this client's own player lands (its FPC in the air at the step before, on
 * the ground at this one: rfoot_own_landing, lockstep_render_foot.h) keeps the walk's way along the floor but not its fall:
 * the vertical part of the step's motion (the room's y) is not drawn on, so the frames after the landing step do not take
 * the eye on down past where X4 put it (measured before: up to 6.5 cm below the standing eye for a frame at each landing of
 * X4's 0.5 m jump, more after a longer fall). RENDER_FOOT jump=.../landings. */
#define RDISP_WALK_SNAP_M 2.0              /* m per step: a placement, not a walk */
static int rdisp_walk_on,rdisp_walk_motion,rdisp_walk_last_valid;
static rdisp_xf rdisp_walk_last;static unsigned char *rdisp_walk_last_key,*rdisp_walk_last_anchor;
static double rdisp_walk_dp[3],rdisp_walk_w[3],rdisp_walk_m_max;
static uint64_t rdisp_walk_frames,rdisp_walk_resets,rdisp_walk_snaps,rdisp_walk_steps;
static int rfoot_own_landing(void);   /* lockstep_render_foot.h: this client's own player landed at this step */
static int rfoot_own_air(void);       /* lockstep_render_foot.h: in the air 1, on the ground 0, unknown -1 (after rfoot_own_landing) */
/* The own walk's prediction (lockstep_foot_predict.h, native_gate_foot_predict): the step's sample, the frame's shown camera. */
static void fpred_sample(unsigned char *anchor,unsigned char *room,const rdisp_xf *m2,int landed,int air);
static void fpred_frame(double s_cam,double s_time);
static int fpred_leads(void);
static int fpred_pose(rdisp_xf *out);
static int fpred_armed;
static double fpred_shift;   /* lockstep_foot_predict.h: the eye clock's offset this frame (lockstep_walk_smooth.h) */
/* The walking view's own clock (lockstep_walk_smooth.h, native_gate_walk_smooth): the frame's eye clock (slot 10, before the
 * step's sample), its offset from the scene's drawn time, the picture's eye after the own walk's frame, the present's score. */
static int wsm_armed;
static void wsm_clock(uint64_t n,double s,int64_t at,int64_t unit);
static double wsm_shift(void);
static void wsm_item_pose(void);
/* This client's own player walks (outside every scope: the gate's own state of the slot). */
static int rdisp_walk_own(void) {
    const unsigned own=pstk_capture_slot?pstk_capture_slot:1u;
    if(own>=2) return own<=PILOT_SLOTS && pfslot_armed && pfslots[own].walking;
    return pfoot_armed && pfoot_state==PFOOT_WALKING;
}
/* ---- the step's sample (step frame, slot 10 entry) ---- */
static void rdisp_cam_reset(void) {rdisp_cam.valid=0;rdisp_cam_last_valid=0;rdisp_cam_motion=0;rdisp_cam_last_motion=0;rdisp_walk_motion=0;rdisp_walk_last_valid=0;}
static unsigned rdisp_far_count,rdisp_far_items;
static void rdisp_items_reset(void) {rdisp_items_valid=0;rdisp_item_count[0]=rdisp_item_count[1]=0;rdisp_far_count=rdisp_far_items=0;}
static int rdisp_items_partial;   /* the last sample stopped at RDISP_ITEMS */
/* The own-ship predictor's clearance test (lockstep_own_predict.h, a lead at travel speed): 1 when no station, build storage
 * or L/XL ship among the camera zone's children of the last step sample lies within its class's reach plus `lead` of `at`
 * (zone coordinates), 0 when one does, -1 when the sample is not of `zone`, partial or missing (the caller caps then). The
 * reaches are generous bounds of the class's extent around its origin, not shapes. Reads only. */
#define RDISP_REACH_STATION 12000.0
#define RDISP_REACH_STORAGE 6000.0
#define RDISP_REACH_XL 2500.0
#define RDISP_REACH_L 1500.0
static double rdisp_reach_of(uint32_t vt) {
    return vt==0x2b764d8u?RDISP_REACH_STATION:vt==0x2aaca18u?RDISP_REACH_STORAGE:vt==0x2b99a88u?RDISP_REACH_XL:vt==0x2b9bff8u?RDISP_REACH_L:0.0;
}
static int rdisp_clear_of(const unsigned char *zone,const void *self,const double at[3],double lead) {
    if(!rdisp_items_valid || rdisp_items_partial || !zone || zone!=rdisp_zone || !image || !isfinite(lead) || lead<0) return -1;
    const rdisp_item *items=rdisp_items[rdisp_gen];
    for(unsigned i=0;i<rdisp_item_count[rdisp_gen];i++) {
        if(items[i].object==self || items[i].parent!=zone) continue;   /* another zone's child (rdisp_sample_far): other coordinates */
        uintptr_t vt=0;
        if(!sample_read(items[i].object,&vt,8) || vt<(uintptr_t)image || vt>=(uintptr_t)X4P(0x6fa9000u)) continue;
        const double reach=rdisp_reach_of((uint32_t)(X4R(vt)));
        if(reach<=0) continue;
        double d2=0;for(unsigned k=0;k<3;k++) {const double d=(double)items[i].pose[k]-at[k];d2+=d*d;}
        if(d2<(reach+lead)*(reach+lead)) return 0;
    }
    return 1;
}
static int rdisp_sample_camera(unsigned bank) {
    rdisp_cam.valid=0;
    unsigned char *camera,*table,*entries,*anchor;uint64_t count;
    if(!rdisp_table(bank,&camera,&table,&entries,&count,&anchor) || !sample_read(entries,rdisp_cam.bytes,(size_t)count*RDISP_ENTRY)) return 0;
    if(rdisp_entry_key(rdisp_cam.bytes,0) || rdisp_entry_key(rdisp_cam.bytes,1)!=anchor) return 0;
    for(unsigned i=0;i<count;i++) {float f[16];rdisp_entry_pose(rdisp_cam.bytes,i,f);if(!rdisp_finite(f)) return 0;}
    rdisp_cam.camera=camera;rdisp_cam.table=table;rdisp_cam.entries=entries;rdisp_cam.anchor=anchor;rdisp_cam.count=count;
    for(unsigned i=1;i<count;i++) {
        unsigned char *key=rdisp_entry_key(rdisp_cam.bytes,i),*vc=key?rdisp_vc(key,bank):NULL;
        rdisp_cam.chain_ok[i]=vc && sample_read(vc,&rdisp_cam.chain_parent[i],8) && sample_read(vc+RDISP_VC_BLOCK,&rdisp_cam.chain_block[i],8) &&
            rdisp_cam.chain_block[i] && sample_read(rdisp_cam.chain_block[i],rdisp_cam.chain_pose[i],64);
    }
    float c[16];rdisp_entry_pose(rdisp_cam.bytes,1,c);rdisp_xf_from(c,&rdisp_cam.anchor_pose);
    /* The camera's own motion between the last two steps (in the anchor's frame). */
    int had=rdisp_cam_motion;double dp[3],w[3];memcpy(dp,rdisp_cam_dp,sizeof(dp));memcpy(w,rdisp_cam_w,sizeof(w));
    rdisp_cam_motion=0;
    if(rdisp_cam_last_valid && rdisp_cam_last_anchor==anchor) {
        if(had) rdisp_error(&rdisp_cam_last,dp,w,&rdisp_cam.anchor_pose,&rdisp_cam_err_m,&rdisp_cam_err_rad);
        rdisp_motion_of(&rdisp_cam_last,&rdisp_cam.anchor_pose,rdisp_cam_dp,rdisp_cam_w);
        if(rdisp_norm3(rdisp_cam_dp)>RDISP_SNAP_POSITION || rdisp_norm3(rdisp_cam_w)>RDISP_SNAP_ANGLE) ++rdisp_cam_snaps;
        else rdisp_cam_motion=1;
    } else if(rdisp_cam_last_valid) ++rdisp_cam_resets;
    rdisp_cam_last=rdisp_cam.anchor_pose;rdisp_cam_last_anchor=anchor;rdisp_cam_last_valid=1;
    /* On foot: the camera's motion in the anchor's parent (entry 2, the room it walks in); the own walk's prediction samples
     * the same entry (lockstep_foot_predict.h). */
    rdisp_walk_motion=0;
    const int walking=count>=3 && (rdisp_walk_on || fpred_armed) && rdisp_walk_own();
    unsigned char *key=NULL;rdisp_xf m2;int landed=0;rdisp_identity(&m2);
    if(walking) {key=rdisp_entry_key(rdisp_cam.bytes,2);rdisp_entry_pose(rdisp_cam.bytes,2,c);rdisp_xf_from(c,&m2);landed=rfoot_own_landing();}
    if(rdisp_walk_on && walking) {
        if(rdisp_walk_last_valid && rdisp_walk_last_anchor==anchor && rdisp_walk_last_key==key && key) {
            rdisp_motion_of(&rdisp_walk_last,&m2,rdisp_walk_dp,rdisp_walk_w);++rdisp_walk_steps;
            if(rdisp_norm3(rdisp_walk_dp)>RDISP_WALK_SNAP_M || rdisp_norm3(rdisp_walk_w)>RDISP_SNAP_ANGLE) ++rdisp_walk_snaps;
            else rdisp_walk_motion=1;
        } else if(rdisp_walk_last_valid) ++rdisp_walk_resets;
        if(landed) rdisp_walk_dp[1]=0;   /* a landing (above): along the floor only */
        rdisp_walk_last=m2;rdisp_walk_last_key=key;rdisp_walk_last_anchor=anchor;rdisp_walk_last_valid=1;
    } else rdisp_walk_last_valid=0;
    if(fpred_armed) fpred_sample(walking?anchor:NULL,key,walking?&m2:NULL,landed,walking?rfoot_own_air():-1);
    rdisp_cam.valid=1;return 1;
}
static uint32_t rdisp_slot_of(const void *p) {
    uint64_t x=((uint64_t)(uintptr_t)p>>4)*0x9e3779b97f4a7c15ULL;return (uint32_t)(x>>(64-RDISP_HASH_BITS));
}
static int rdisp_lookup(unsigned gen,const void *object) {
    uint32_t h=rdisp_slot_of(object);
    for(unsigned probe=0;probe<RDISP_HASH;probe++,h=(h+1)&(RDISP_HASH-1)) {
        uint32_t v=rdisp_hash[gen][h];
        if(!v) return -1;
        if(rdisp_items[gen][v-1].object==object) return (int)(v-1);
    }
    return -1;
}
static void rdisp_insert(unsigned gen,unsigned index) {
    uint32_t h=rdisp_slot_of(rdisp_items[gen][index].object);
    while(rdisp_hash[gen][h]) h=(h+1)&(RDISP_HASH-1);
    rdisp_hash[gen][h]=index+1;
}
/* ---- stage 3 beyond the camera's zone (4 Dec; native_gate_render_wide, on with stage 3; false: the camera zone's own
 * children only, as before; the key also covers the children of the camera's own chain, below) ----
 * The user's 0.25 test (4 Dec): with the frames between the steps even, what still jumps once a step is what no display
 * layer moves; first the ships of the sector's OTHER zones (a fight a few kilometres off is usually in a zone of its
 * own). They are components like the camera zone's children: a view cache per bank, a pose block in their cached parent
 * (their zone), drawn through the same render walk. So the step's sample goes on after the camera's zone: the zone's
 * cached parent (the sector), its children for the bank; each one whose cached parent is the sector, whose origin lies
 * within RDISP_FAR_ZONE_M of the camera and which is a zone (IsOfClass, asked only for those), its children; each child
 * within RDISP_FAR_M of the camera (its place in the sector through its zone's pose block; the camera's through the view
 * bank's entry of its zone and that zone's pose block) joins the items with its own zone as the parent. From there on it
 * is an item like any other: its motion N-1 -> N in its zone (same ID, same parent: a change of zone is one step without
 * motion, reparented=), a private pose block swapped in for slot 10 and swapped back. The camera zone's children come
 * first and keep RDISP_ITEMS to themselves when they fill it (far_capped=). The zones in reach are kept for the step
 * (rdisp_far_list) for the bullets (lockstep_render_shots.h). Farther than RDISP_FAR_M a step's motion is under a pixel
 * (10 m at 30 km: a third of a milliradian). Reads only at the sample; nothing new is written anywhere but those swaps. */
#define RDISP_FAR_M 30000.0
#define RDISP_FAR_ZONE_M 300000.0
#define RDISP_FAR_ZONES 256u
#define RDISP_FAR_WALK 8192u
/* rdisp_wide_on: 0 off (the camera zone's own children only), 1 the sector's other zones and the children of the camera's
 * chain (native_gate_render_wide = true), 2 the other zones only ('far': the gate's own since 9 Dec).
 * Off from 5 Dec: on the rc3 base, rooms --apart with this stage on and the frame cap at 240 had the runtime-ID word of the two
 * clients apart in five short bursts (ticks 12,289 to 12,461; two people of the room player 1 stood in spoke their lines in
 * the opposite order), clean with the stage off and with the cap at 60. The cause was not this stage (6 Dec:
 * lockstep_character_play.h, "What a body draws for its looks": a person's drawing writes a distance under 8 m that its
 * idle-animation draw reads; docs/PIPELINING.md). 'far' (9 Dec): a hand-test fight at 20 steps a second (the bars stuttered)
 * had every ship of another zone drawn at its step pose: standing still for the two or three pictures of a step and then
 * jumping a whole step (a fighter at 250 m/s 1 km off crossing the view: 12.5 m, about 17 px at 1370 px/rad; 3 km off,
 * about 6 px), against 3 to 7 px of whole-scene judder from the clock. The other zones hold ships and stations, no one
 * within 8 m of the camera, so 'far' leaves out the part that moves people near it (the camera chain's children: the
 * people of the own room, the own turrets) and keeps the other zones' ships and bullets moving between the steps.
 * Cost: the step's walk of the sector's zones (sample_us) and per drawn far ship one block swap a frame (as the camera
 * zone's items: well under a microsecond each). */
static int rdisp_wide_on=2;
static struct {unsigned char *zone;rdisp_xf xf;} rdisp_far_list[RDISP_FAR_ZONES];   /* rdisp_far_count, rdisp_far_items: above, with the reset */
static double rdisp_far_eye[3];             /* the camera in the sector at the step */
static uint64_t rdisp_far_samples,rdisp_far_zones_max,rdisp_far_items_max,rdisp_far_walked,rdisp_far_capped,rdisp_far_beyond,rdisp_far_no_sector,rdisp_far_shots;
static int rdisp_wide_arm(int on,int started) {
    if(on!=0 && on!=1 && on!=2) return 0;
    if(started) return rdisp_wide_on==on;
    rdisp_wide_on=on;return 1;
}
/* A place in a zone's frame, in the sector: within `reach` of the camera? */
static int rdisp_far_within(const rdisp_xf *zone,const float pose[16],double reach) {
    double d2=0;
    for(unsigned j=0;j<3;j++) {
        const double at=(double)pose[0]*zone->r[j]+(double)pose[1]*zone->r[3+j]+(double)pose[2]*zone->r[6+j]+zone->t[j]-rdisp_far_eye[j];
        d2+=at*at;
    }
    return d2<=reach*reach;
}
/* The zone's pose in the sector when it is one of the step's zones in reach (not the camera's own), else NULL. */
static const rdisp_xf *rdisp_far_zone(const unsigned char *zone) {
    for(unsigned i=0;i<rdisp_far_count;i++) if(rdisp_far_list[i].zone==zone) return &rdisp_far_list[i].xf;
    return NULL;
}
/* One child of `parent` into the step's sample (far: its zone's pose in the sector, NULL for the camera's zone). */
static int rdisp_sample_child(unsigned next,unsigned *count,unsigned char *object,unsigned char *parent,unsigned bank,const rdisp_xf *zxf) {
    rdisp_item *it=&rdisp_items[next][*count];unsigned char *vc;
    if(!object || *count>=RDISP_ITEMS) return 0;
    vc=rdisp_vc(object,bank);
    if(!sample_read(vc,&it->parent,8) || it->parent!=parent || !sample_read(vc+RDISP_VC_BLOCK,&it->block,8) || !it->block ||
       ((uintptr_t)it->block&15) || !sample_read(it->block,it->pose,64) || !rdisp_finite(it->pose) || !sample_read(object+RDISP_ID,&it->id,8)) return 0;
    if(zxf && !rdisp_far_within(zxf,it->pose,RDISP_FAR_M)) {++rdisp_far_beyond;return 0;}
    it->object=object;it->motion=it->moved=it->snap=it->other=0;it->fresh=1;it->ahead=0;
    /* The previous step's pose of the same object (same ID, same parent): the motion N-1 -> N. */
    int k=rdisp_items_valid?rdisp_lookup(rdisp_gen,object):-1;
    if(k>=0) {
        const rdisp_item *p=&rdisp_items[rdisp_gen][k];
        int changed=memcmp(p->pose,it->pose,64)!=0;
        if(p->id==it->id) {it->other=p->other;it->ahead=p->ahead;it->fresh=0;}
        if(p->id!=it->id || p->parent!=it->parent) ++rdisp_reparented;
        else if(changed || (p->motion && !p->snap)) {
            rdisp_xf a,b;rdisp_xf_from(p->pose,&a);rdisp_xf_from(it->pose,&b);
            /* What extrapolating the previous motion one step would have drawn, against this step. */
            if(p->motion && !p->snap) rdisp_error(&a,p->dp,p->w,&b,&rdisp_err_m,&rdisp_err_rad);
            if(changed) {
                rdisp_motion_of(&a,&b,it->dp,it->w);it->motion=1;
                if(rdisp_norm3(it->dp)>RDISP_SNAP_POSITION || rdisp_norm3(it->w)>RDISP_SNAP_ANGLE) {it->snap=1;++rdisp_snaps;}
                else it->moved=1;
            }
        }
    }
    rdisp_insert(next,*count);++*count;
    return 1;
}
static int rdisp_children_of(unsigned char *object,unsigned bank,unsigned char **begin,uint64_t *count) {
    unsigned char *end=NULL;*begin=NULL;*count=0;
    if(!sample_read(rdisp_vc(object,bank)+RDISP_VC_CHILDREN,begin,8) || !sample_read(rdisp_vc(object,bank)+RDISP_VC_CHILDREN+8,&end,8) ||
       end<*begin || (end-*begin)%8) return 0;
    *count=*begin?(uint64_t)(end-*begin)/8:0;
    return 1;
}
/* The sector's other zones near the camera (zi: the view bank's entry of the camera's zone). */
static void rdisp_sample_far(unsigned bank,unsigned next,unsigned *count,unsigned zi) {
    unsigned char *zvc=rdisp_vc(rdisp_zone,bank),*sector=NULL,*block=NULL,*begin=NULL;float f[16];rdisp_xf zxf,cam;uint64_t zones=0;
    if(!sample_read(zvc,&sector,8) || !sector || !sample_read(zvc+RDISP_VC_BLOCK,&block,8) || !block || !sample_read(block,f,64) || !rdisp_finite(f) ||
       !rdisp_children_of(sector,bank,&begin,&zones)) {++rdisp_far_no_sector;return;}
    rdisp_xf_from(f,&zxf);rdisp_entry_pose(rdisp_cam.bytes,zi,f);rdisp_xf_from(f,&cam);
    for(unsigned j=0;j<3;j++) rdisp_far_eye[j]=cam.t[0]*zxf.r[j]+cam.t[1]*zxf.r[3+j]+cam.t[2]*zxf.r[6+j]+zxf.t[j];
    ++rdisp_far_samples;
    if(zones>RDISP_FAR_WALK) {zones=RDISP_FAR_WALK;++rdisp_far_capped;}
    for(uint64_t z=0;z<zones;z++) {
        unsigned char *zone=NULL,*parent=NULL,*kids=NULL;uint64_t n=0;
        if(!sample_read(begin+8*z,&zone,8) || !zone || zone==rdisp_zone) continue;
        unsigned char *vc=rdisp_vc(zone,bank);
        if(!sample_read(vc,&parent,8) || parent!=sector || !sample_read(vc+RDISP_VC_BLOCK,&block,8) || !block || !sample_read(block,f,64) || !rdisp_finite(f)) continue;
        double d2=0;for(unsigned j=0;j<3;j++) {const double d=(double)f[j]-rdisp_far_eye[j];d2+=d*d;}
        if(d2>RDISP_FAR_ZONE_M*RDISP_FAR_ZONE_M || !rdisp_is_zone(zone)) continue;
        ++rdisp_far_walked;
        if(rdisp_far_count>=RDISP_FAR_ZONES) {++rdisp_far_capped;break;}
        rdisp_far_list[rdisp_far_count].zone=zone;rdisp_xf_from(f,&rdisp_far_list[rdisp_far_count].xf);
        const rdisp_xf *xf=&rdisp_far_list[rdisp_far_count++].xf;
        if(!rdisp_children_of(zone,bank,&kids,&n)) continue;
        for(uint64_t c=0;c<n;c++) {
            unsigned char *object=NULL;
            if(*count>=RDISP_ITEMS) {++rdisp_far_capped;break;}
            if(sample_read(kids+8*c,&object,8)) rdisp_sample_child(next,count,object,zone,bank,xf);
        }
    }
    if(rdisp_far_count>rdisp_far_zones_max) rdisp_far_zones_max=rdisp_far_count;
}
/* ---- stage 3 below the camera's zone: the children of the camera's own chain (4 Dec, the same key) ----
 * What else stood still between the steps close to the player: the people of the room a player walks in (a walking NPC
 * is a child of its room, not of the zone; lockstep_render_foot.h moves only the other players' figures) and the parts of
 * the ship the camera sits in that move on their own (its turrets). Each member of the camera's chain below the zone (the
 * view bank's entries 1 .. the zone's - 1: the anchor, the room or the ship, their parents up to the zone's child) has a
 * children vector like the zone's: each child whose cached parent is that member and which is no chain member itself
 * (those are stage 2's and the chain's, rdisp_chain_above) joins the items with the member as its parent, at most
 * RDISP_NEAR_PER a member (near_capped=). A component another display layer draws itself is left to it
 * (rdisp_claimed: the foot layer's figures, by their ID; claimed=). The limbs of a walking figure stay X4's (slot 8 runs in
 * step frames only): the body moves on between the steps, the stride does not. */
#define RDISP_NEAR_PER 1024u
static unsigned rdisp_near_items;
static uint64_t rdisp_near_items_max,rdisp_near_capped;
static void rdisp_sample_near(unsigned bank,unsigned next,unsigned *count,unsigned zi) {
    for(unsigned i=1;i<zi;i++) {
        unsigned char *member=rdisp_entry_key(rdisp_cam.bytes,i),*kids=NULL;uint64_t n=0;
        if(!member || !rdisp_children_of(member,bank,&kids,&n)) continue;
        if(n>RDISP_NEAR_PER) {n=RDISP_NEAR_PER;++rdisp_near_capped;}
        for(uint64_t c=0;c<n;c++) {
            unsigned char *object=NULL;int chain=0;
            if(*count>=RDISP_ITEMS) {++rdisp_near_capped;return;}
            if(!sample_read(kids+8*c,&object,8) || !object) continue;
            for(unsigned j=1;j<rdisp_cam.count && !chain;j++) chain=rdisp_entry_key(rdisp_cam.bytes,j)==object;
            if(!chain) rdisp_sample_child(next,count,object,member,bank,NULL);
        }
    }
}
static int rdisp_sample_items(unsigned bank) {
    unsigned next=rdisp_gen^1,n=0,zi=0;
    memset(rdisp_hash[next],0,sizeof(rdisp_hash[next]));rdisp_item_count[next]=0;rdisp_zone=NULL;rdisp_far_count=0;rdisp_far_items=0;
    for(unsigned i=1;rdisp_cam.valid && i<rdisp_cam.count && !rdisp_zone;i++) {
        unsigned char *key=rdisp_entry_key(rdisp_cam.bytes,i);
        if(key && rdisp_is_zone(key)) {rdisp_zone=key;zi=i;}
    }
    unsigned char *begin=NULL,*end=NULL;
    if(!rdisp_zone || !sample_read(rdisp_vc(rdisp_zone,bank)+RDISP_VC_CHILDREN,&begin,8) || !sample_read(rdisp_vc(rdisp_zone,bank)+RDISP_VC_CHILDREN+8,&end,8) ||
       end<begin || (end-begin)%8) {++rdisp_zone_missing;rdisp_items_valid=0;rdisp_gen=next;return 0;}
    uint64_t children=(uint64_t)(end-begin)/8;
    rdisp_items_partial=children>RDISP_ITEMS;
    if(children>RDISP_ITEMS) {++rdisp_capped;children=RDISP_ITEMS;}
    for(uint64_t c=0;c<children;c++) {
        unsigned char *object=NULL;
        if(sample_read(begin+8*c,&object,8)) rdisp_sample_child(next,&n,object,rdisp_zone,bank,NULL);
    }
    rdisp_near_items=0;
    if(rdisp_wide_on) {
        const unsigned zone_n=n;
        if(rdisp_wide_on==1) rdisp_sample_near(bank,next,&n,zi);   /* 'far' (2): the other zones only */
        rdisp_near_items=n-zone_n;if(rdisp_near_items>rdisp_near_items_max) rdisp_near_items_max=rdisp_near_items;
        const unsigned own=n;
        rdisp_sample_far(bank,next,&n,zi);
        rdisp_far_items=n-own;if(rdisp_far_items>rdisp_far_items_max) rdisp_far_items_max=rdisp_far_items;
    }
    rdisp_item_count[next]=n;rdisp_gen=next;rdisp_items_valid=1;
    if(n>rdisp_items_max) rdisp_items_max=n;
    return 1;
}
/* gate.render_wide_status(): the step's other zones and their items. */
static int rdisp_wide_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity,"on=%d zones=%u zones_max=%llu items=%u items_max=%llu samples=%llu walked=%llu beyond=%llu capped=%llu no_sector=%llu shots=%llu reach_m=%.0f "
        "near=%u near_max=%llu near_capped=%llu claimed=%llu",
        rdisp_wide_on,rdisp_far_count,(unsigned long long)rdisp_far_zones_max,rdisp_far_items,(unsigned long long)rdisp_far_items_max,
        (unsigned long long)rdisp_far_samples,(unsigned long long)rdisp_far_walked,(unsigned long long)rdisp_far_beyond,(unsigned long long)rdisp_far_capped,
        (unsigned long long)rdisp_far_no_sector,(unsigned long long)rdisp_far_shots,RDISP_FAR_M,
        rdisp_near_items,(unsigned long long)rdisp_near_items_max,(unsigned long long)rdisp_near_capped,(unsigned long long)rdisp_claimed_n);
    return n>0 && (size_t)n<capacity?n:0;
}
/* ---- the frame's display offset ---- */
/* The time one step's motion is spread over (QPC units). 'classic': the tick. 'even' / 'frames': the steps' measured period
 * while the session runs below the tick rate (rmid_unit: a fast mean, lockstep_render_midstep.h; more than 2% over the
 * tick, at most RF_PERIOD_TICKS ticks). With the tick as the unit a session at 15 steps a second drew the whole step's
 * motion in the first half of each period and stood still in the second: every extra frame after it showed the same
 * picture (a fast PC waiting for a slow one draws most of its frames there). Pure but for the two words it reads. */
static int64_t rdisp_unit_of(int64_t step,int64_t unit) {
    if(rf_pacing==RF_PACING_CLASSIC || step<=0) return step;
    if(unit<=step+step/50) return step;
    return unit<RF_PERIOD_TICKS*step?unit:RF_PERIOD_TICKS*step;
}
static int64_t rdisp_unit(int64_t step) {return rdisp_unit_of(step,InterlockedCompareExchange64(&rmid_unit,0,0));}
/* A render-only frame's: its picture is the one of the step that just ran, shown until the next step's picture comes, a
 * time that is the NEXT step's period (the passes' join after that step included): rmid_unit_gap when the periods are
 * kept per phase of the pass stride (lockstep_render_midstep.h), else the unit above. */
static int64_t rdisp_unit_gap(int64_t step) {
    const int64_t gap=InterlockedCompareExchange64(&rmid_unit_gap,0,0);
    return gap>0?rdisp_unit_of(step,gap):rdisp_unit(step);
}
static double rdisp_time_offset(void) {
    int64_t step=gate_tick_hz?rf_freq()/(int64_t)gate_tick_hz:0;
    if(step<=0) return 0;
    step=rdisp_unit_gap(step);
    double s=(double)(rf_present_estimate()-rf_gap_first)/(double)step;   /* lockstep_render_frames.h: when this picture is shown */
    return s<0?0:s>1?1:s;
}
/* ---- the display clock (native_gate_render_clock) and its judder ----
 * 'gap' (the gate's own until 9 Dec, now 'best' below, which draws it until the other clock proves better): s as above, anchored at each step's presentation: the step frame 0, the first
 * render-only frame of its gap about 0.5, a second one 1.0 (clamped). With the step cadence following the permits (24 Nov,
 * player 2's log: 0/1/2/3/4+ render-only frames in 11/76/12/0.3/0.2 % of the gaps, 99 % of them late) the drawn time then
 * advances by 0, 0.5 or 1 step between two presented frames: everything moving relative to the camera judders by up to half
 * a step's motion. 'steady': one display clock for every frame, step frames included: D = (P - base) / T with P the
 * frame's presentation (a render-only frame: its start + max(interval, estimate); a step frame: the next frame's start),
 * s = D - N clamped to 0..1, the base slewed by RDISP_CLOCK_GAIN of the error towards s = RDISP_CLOCK_TARGET per frame
 * (the middle: a steady 2-frame cadence draws 0.25 and 0.75, half a frame of room either way), reset when it is more
 * than 2 steps off or N jumped (a pause, a join, a stall). Either way RENDER_DISPLAY counts the judder (the drawn time's
 * advance between two frames against the presentation's, in steps: rms/max x1000, stalls = no advance, skips = a whole
 * step at once). A model of the permit-driven cadence (permits every step with 2 to 12 ms of jitter, render-only frames
 * every interval while one is missing, the step frame as soon as it is there) puts the judder rms at 0.24-0.28 steps
 * with 'gap' and 0.17-0.21 with 'steady'; the rest comes from the step frames starting whenever their permit arrives
 * (presentation intervals of 8 to 17 ms), which only a step frame waiting for the frame cadence removes (rms 0.03-0.09
 * in that model). So 'steady' is the A/B, not the default, until a live run's judder rows say which is better. */
enum {RDISP_CLOCK_GAP,RDISP_CLOCK_STEADY,RDISP_CLOCK_SMOOTH,RDISP_CLOCK_AUTO,RDISP_CLOCK_BEST};
static const char *const rdisp_clock_names[5]={"gap","steady","smooth","auto","best"};
#define RDISP_CLOCK_TARGET 0.5
#define RDISP_CLOCK_GAIN 0.02
static int rdisp_clock_mode=RDISP_CLOCK_BEST,rdisp_clock_valid,rdisp_judder_valid;   /* 'best': the gate's own since 9 Dec */
static int64_t rdisp_clock_base,rdisp_judder_last_p;
static uint64_t rdisp_clock_n,rdisp_clock_resets,rdisp_judder_last_n,rdisp_judder_n,rdisp_judder_stalls,rdisp_judder_skips;
static double rdisp_judder_last_d,rdisp_judder_sum2,rdisp_judder_max;
/* This frame's presentation (performance counter). */
static int64_t rdisp_present_at(void) {
    if(InterlockedCompareExchange(&rmid_open,0,0)) return rmid_present;   /* a midstep frame: its draw's due time */
    if(rdisp_render_frame) return rf_present_estimate();
    const int64_t now=rf_qpc(),next=rf_last_start+rf_interval;   /* a step's picture: the next frame's start */
    return next>now?next:now;
}
/* The smooth clock's presentation of this frame: a midstep frame's due time, a render-only frame's as above, and a step's
 * picture at the next FrameTick: the next step's pace deadline when one holds and no render-only frame fits before it (the
 * render-only planner's rule), else the next frame's start. (rdisp_present_at took the next frame's start from the previous
 * frame's actual start, the midstep draw's, so a step frame's estimate carried the midstep's timer lateness, which its own
 * present does not: a paced solo battle drew speed p10/p90 0.73/1.27 against gap's 0.95/1.05.) */
static int64_t rdisp_present_smooth(void) {
    if(InterlockedCompareExchange(&rmid_open,0,0)) return rmid_present;
    if(rdisp_render_frame) return rf_present_estimate();
    const int64_t now=rf_qpc(),due=gate_tick_hz?gate_pace_peek(&gate_pace,now,rf_freq(),(unsigned)gate_tick_hz):0;
    int64_t next=rf_last_start+rf_interval;if(next<now) next=now;
    return due>now && next+rf_estimate>due?due:next;
}
/* The steady clock's s for a frame presented at present, N = n, a step = step counter units. */
static double rdisp_steady(int64_t present,uint64_t n,int64_t step) {
    if(step<=0) return 0;
    double s=RDISP_CLOCK_TARGET;
    if(rdisp_clock_valid && n>=rdisp_clock_n && n<=rdisp_clock_n+4) {
        s=(double)(present-rdisp_clock_base)/(double)step-(double)n;
        if(!(fabs(s-RDISP_CLOCK_TARGET)<=2.0)) rdisp_clock_valid=0;
    } else rdisp_clock_valid=0;
    if(!rdisp_clock_valid) {
        rdisp_clock_base=present-(int64_t)(((double)n+RDISP_CLOCK_TARGET)*(double)step);s=RDISP_CLOCK_TARGET;
        rdisp_clock_valid=1;++rdisp_clock_resets;
    } else rdisp_clock_base+=(int64_t)(RDISP_CLOCK_GAIN*(s-RDISP_CLOCK_TARGET)*(double)step);
    rdisp_clock_n=n;
    return s<0?0:s>1?1:s;
}
/* 'smooth' (opt-in, 3 Dec; not better than gap, docs/PIPELINING.md): one clock for every frame, run at the steps' measured rate
 * (rmid_period: the moving mean of the step periods, stalls of two ticks or more left out; lockstep_render_midstep.h), not at
 * the tick rate. Each frame advances the drawn time D by its presentation's interval from the previous frame's over that
 * period, then pulls D toward N + RDISP_CLOCK_TARGET by RDISP_SMOOTH_GAIN of the difference; s = D - N clamped to 0..1, and
 * D kept at the clamp. Anew (at the target) when more than 2 steps off or N went back or more than 4 ahead. 'gap' anchors s
 * at each step (the step frame 0, its midstep 0.5), so the drawn time per picture follows the step cadence: with steps 30 to
 * 50 ms apart a picture half a step on shows 13 to 33 ms of real time. 'steady' runs at the tick rate with a slow slew, so a
 * game slower than real time (a busy battle at 25 steps a second) holds it at the clamp. RENDER_PACE measures either. */
#define RDISP_SMOOTH_GAIN 0.04
static double rdisp_smooth_d;
static int64_t rdisp_smooth_p;
static double rdisp_smooth(int64_t present,uint64_t n,int64_t step,int64_t period) {
    if(step<=0) return 0;
    const int64_t unit=period>step/2 && period<4*step?period:step;
    int fresh=!rdisp_clock_valid || n<rdisp_clock_n || n>rdisp_clock_n+4;
    double d=0;
    if(!fresh) {
        d=rdisp_smooth_d+(present>rdisp_smooth_p?(double)(present-rdisp_smooth_p)/(double)unit:0.0);
        const double error=(double)n+RDISP_CLOCK_TARGET-d;
        if(!(fabs(error)<=2.0)) fresh=1;else d+=RDISP_SMOOTH_GAIN*error;
    }
    if(fresh) {d=(double)n+RDISP_CLOCK_TARGET;rdisp_clock_valid=1;++rdisp_clock_resets;}
    double s=d-(double)n;
    if(s<0) s=0;else if(s>1) s=1;
    rdisp_smooth_d=(double)n+s;
    if(fresh || present>rdisp_smooth_p) rdisp_smooth_p=present;
    rdisp_clock_n=n;
    return s;
}
/* 'auto' (opt-in, 3 Dec; measured equal to gap behind real time): 'gap' while the game keeps the tick, 'smooth' while it is behind.
 * Measured with RENDER_PACE (3 Dec): in a paced solo battle (two frames a step) gap draws speed p10/p90 0.95/1.05, the
 * smooth clock 0.77/1.17 (its presentations are estimates, gap's half steps follow the paced cadence exactly); behind real
 * time (two clients, the battle, one frame a step) gap advances a whole step a picture whatever the time between them
 * (0.61/0.98). Behind = the last second's mean step period (rmid_window_mean_us, the midstep's adaptive window) over 105%
 * of the tick; back on time under 102% (hysteresis). While anchored the smooth clock follows the drawn time, so the switch
 * to it continues from the picture shown; the switch back re-anchors at the step. */
static int rdisp_auto_behind;
static uint64_t rdisp_auto_switches,rdisp_auto_smooth_frames,rdisp_auto_frames;
static int rdisp_auto_is_behind(uint64_t window_mean_us,unsigned hz) {
    const uint64_t tick_us=hz?1000000u/hz:0;
    if(!tick_us || !window_mean_us) {if(rdisp_auto_behind) ++rdisp_auto_switches;return rdisp_auto_behind=0;}
    const int was=rdisp_auto_behind;
    if(!was && window_mean_us*100>tick_us*105) rdisp_auto_behind=1;
    else if(was && window_mean_us*100<tick_us*102) rdisp_auto_behind=0;
    if(was!=rdisp_auto_behind) ++rdisp_auto_switches;
    return rdisp_auto_behind;
}
/* 'best' (9 Dec, the gate's own since then; native_gate_render_clock = 'gap' draws as before): gap and a calibrated steady
 * clock are both worked out for every picture, the one whose drawn time has followed the real presents more evenly is drawn.
 * Why. In a fight the dynamic rate holds the tick (20 a second) while the MoveWorker needs 20 to 48 ms of each 50 ms step, so a
 * step's picture is presented 27 to 55 ms after its FrameTick, and 'gap' draws it at s = 0 whenever it comes: the drawn time
 * jumps by what the busy time varies (the owner's fight, 9 Dec, RENDER_PACE windows of ticks 8900 to 14420: judder 0.055 to
 * 0.18 steps rms, drawn speed p10/p90 about 0.67/1.27). The steady clock places every picture, the step's included, by its
 * estimated present (rdisp_present_smooth: the end of the step's work is known in its own slot 10) plus that kind's measured
 * lateness (RENDER_PACE late_us), at the tick, slewed towards the middle of the step (rdisp_steady). The replay model
 * (tools/dev/render_clock_replay.py, fitted to those windows: gap 0.111 rms, 0.71/1.35) draws 0.050 rms and 0.82/1.25 with it,
 * and 0.05 to 0.12 against gap's 0.08 to 0.16 over every variation tried. But estimates can be worse than the model's (3 Dec:
 * 'smooth' on estimates lost to gap in a paced solo battle), so neither is trusted: the presents do not depend on what is drawn,
 * so on the main thread each present is scored for both clocks (rbest_note: the drawn advance against the real interval, a
 * moving mean square over about RBEST_WEIGHT^-1 pictures), and the other clock is taken when its score is under RBEST_MARGIN
 * of the drawn one's after at least RBEST_DWELL pictures. Starts on gap; a switch to steady continues from gap's drawn time
 * (rdisp_best_rebase), a switch back draws gap's at once. Status RENDER_PACE best=pick/switches/frames gap/frames steady/rms
 * gap x1000/rms steady x1000. Cost: one pace peek and the steady clock's few operations in slot 10 (under a microsecond a
 * frame); the score's in the present's accounting, under its lock. */
#define RBEST_WEIGHT (1.0/256.0)
#define RBEST_MARGIN 0.8
#define RBEST_DWELL 600u
static volatile LONG rdisp_best_pick,rdisp_best_rebase;   /* the main thread writes, slot 10 reads (pick 0: gap, 1: steady) */
static uint64_t rdisp_best_frames[2];                     /* slot 10 */
static double rbest_ms[2],rbest_last_d[2];                /* the main thread, under rpace_lock */
static int64_t rbest_last_p;
static int rbest_have;
static uint64_t rbest_since,rbest_switches,rbest_n;
/* Slot 10: this picture's offset under 'best'; alt gets both clocks' drawn times (N + s) for the score. */
static double rdisp_best(int64_t present,uint64_t n,int64_t step,double gap,double alt[2]) {
    if(InterlockedExchange(&rdisp_best_rebase,0) && step>0) {   /* steady continues from the picture gap would draw */
        rdisp_clock_base=present-(int64_t)(((double)n+gap)*(double)step);rdisp_clock_n=n;rdisp_clock_valid=1;
    }
    const double steady=rdisp_steady(present,n,step);
    alt[0]=(double)n+gap;alt[1]=(double)n+steady;
    const int pick=InterlockedCompareExchange(&rdisp_best_pick,0,0)!=0;
    ++rdisp_best_frames[pick];
    return pick?steady:gap;
}
/* While anchored: the smooth clock takes the drawn time as its own (no clamp, no pull), so it continues from it. */
static void rdisp_smooth_follow(int64_t present,uint64_t n,double s) {
    rdisp_smooth_d=(double)n+s;rdisp_clock_n=n;rdisp_clock_valid=1;
    if(present>rdisp_smooth_p) rdisp_smooth_p=present;
}
/* The drawn time's advance from the previous frame against the presentation's (both in steps). */
static void rdisp_judder_note(int64_t present,uint64_t n,double s,int64_t step) {
    const double d=(double)n+s;
    if(step>0 && rdisp_judder_valid && n>=rdisp_judder_last_n && n<=rdisp_judder_last_n+2 && present>rdisp_judder_last_p) {
        const double advance=d-rdisp_judder_last_d,j=advance-(double)(present-rdisp_judder_last_p)/(double)step;
        ++rdisp_judder_n;rdisp_judder_sum2+=j*j;if(fabs(j)>rdisp_judder_max) rdisp_judder_max=fabs(j);
        if(advance<0.05) ++rdisp_judder_stalls;else if(advance>0.95) ++rdisp_judder_skips;
    }
    rdisp_judder_valid=step>0;rdisp_judder_last_d=d;rdisp_judder_last_p=present;rdisp_judder_last_n=n;
}
/* ---- the frames as shown (RENDER_PACE, measurement: every client with render-only frames) ----
 * The judder above takes each frame's presentation from the plan. Here every slot 10 call's drawn time D = N + s (steps)
 * waits in a queue for the present that shows it (rmid_present_mark, the main thread after a FrameTick or a midstep draw),
 * in drawing order: a midstep frame's for a midstep present, any other for a FrameTick's present (a frame whose present
 * never came, a cancelled midstep, is dropped and counted). Per shown frame k: the drawn advance a = D_k - D_(k-1) and the
 * real interval i = (P_k - P_(k-1)) / T, both in steps; the judder a - i and the drawn speed a / i (1: the picture moves
 * with real time). An interval over RPACE_GAP_MS (a save, a load, a stall) or a jump of D starts anew without a sample.
 * Status RENDER_PACE: since the first shown frame and per window (since the previous row): frames, the mean interval, the
 * advance's p10/p50/p90 and standard deviation, the speed's p10/p50/p90, the judder rms, stalls (a < 0.05), x1000.
 * Calibration (the smooth clock): each frame also carries the presentation the clock estimated for it (rdisp_present_at);
 * per kind (a step's picture, a render-only frame, a midstep frame) a moving mean (1/8) of how late its real present came
 * (late_us=): the midstep draws after its due time, a step's picture after the next FrameTick's gate work, by amounts that
 * differ per kind. The smooth clock adds its kind's mean to the estimate, so the drawn time follows the real presents. */
#define RPACE_QUEUE 16u
#define RPACE_BINS 128u                 /* 1/32 step a bin, 0..4 steps; the last bin holds the rest */
#define RPACE_GAP_MS 250u
enum {RPACE_KIND_STEP,RPACE_KIND_RENDER,RPACE_KIND_MID,RPACE_KINDS};
typedef struct {double d;int64_t est;int kind,has_alt;double alt[2];uint64_t tick;wsm_item eye;} rpace_item;   /* alt: 'best''s two clocks (has_alt); eye: lockstep_walk_smooth.h */
static void wsm_item_open(wsm_item *eye,int kind);
static void wsm_present(const wsm_item *eye,double d,uint64_t tick,int64_t now,int64_t step);
static volatile LONG64 rpace_late[RPACE_KINDS];    /* counter units; written by the main thread, read on the MoveWorker */
static uint64_t rpace_late_n[RPACE_KINDS];
static int64_t rpace_late_of(int kind) {return kind>=0 && kind<RPACE_KINDS?InterlockedCompareExchange64(&rpace_late[kind],0,0):0;}
typedef struct {uint64_t n,stalls,hist_a[RPACE_BINS+1],hist_r[RPACE_BINS+1];double sum_a,sum_a2,sum_i,sum_j2;} rpace_stat;
static rpace_item rpace_queue[RPACE_QUEUE];
static unsigned rpace_head,rpace_count;
static SRWLOCK rpace_lock=SRWLOCK_INIT;
static double rpace_last_d;
static int64_t rpace_last_p;
static int rpace_have_last;
static uint64_t rpace_dropped,rpace_unpaired,rpace_gaps,rpace_overflow;
static rpace_stat rpace_all,rpace_win;
/* The main thread, at a present that shows a 'best' picture (under rpace_lock): both clocks scored, the pick switched. */
static void rbest_note(int64_t now,const double alt[2],int64_t step) {
    if(step>0 && rbest_have && now>rbest_last_p && (now-rbest_last_p)*1000<=(int64_t)RPACE_GAP_MS*rf_freq()) {
        const double i=(double)(now-rbest_last_p)/(double)step;double j[2];int ok=1;
        for(unsigned c=0;c<2;c++) {const double a=alt[c]-rbest_last_d[c];if(!(a>=-0.5 && a<=4.0)) ok=0;j[c]=a-i;}
        if(ok) {
            for(unsigned c=0;c<2;c++) rbest_ms[c]+=RBEST_WEIGHT*(j[c]*j[c]-rbest_ms[c]);
            ++rbest_n;++rbest_since;
            const int pick=InterlockedCompareExchange(&rdisp_best_pick,0,0)!=0,other=!pick;
            if(rbest_since>=RBEST_DWELL && rbest_ms[other]<RBEST_MARGIN*rbest_ms[pick]) {
                if(other) InterlockedExchange(&rdisp_best_rebase,1);
                InterlockedExchange(&rdisp_best_pick,other);rbest_since=0;++rbest_switches;
            }
        }
    }
    rbest_have=step>0;rbest_last_d[0]=alt[0];rbest_last_d[1]=alt[1];rbest_last_p=now;
}
static void rbest_reset(void) {
    InterlockedExchange(&rdisp_best_pick,0);InterlockedExchange(&rdisp_best_rebase,0);rdisp_best_frames[0]=rdisp_best_frames[1]=0;
    rbest_ms[0]=rbest_ms[1]=rbest_last_d[0]=rbest_last_d[1]=0;rbest_last_p=0;rbest_have=0;rbest_since=rbest_switches=rbest_n=0;
}
/* Slot 10 (MoveWorker): the drawn time of the frame being built, its kind, the presentation estimated for it (0: none) and,
 * under 'best', both clocks' drawn times (alt, else NULL). */
static void rpace_drawn_alt(double d,int kind,int64_t est,const double *alt) {
    AcquireSRWLockExclusive(&rpace_lock);
    if(rpace_count==RPACE_QUEUE) {rpace_head=(rpace_head+1)%RPACE_QUEUE;--rpace_count;++rpace_overflow;}
    rpace_item *it=&rpace_queue[(rpace_head+rpace_count)%RPACE_QUEUE];it->d=d;it->est=est;it->kind=kind;++rpace_count;
    it->has_alt=alt!=NULL;it->alt[0]=alt?alt[0]:0.0;it->alt[1]=alt?alt[1]:0.0;
    it->tick=stats.issued;wsm_item_open(&it->eye,kind);
    ReleaseSRWLockExclusive(&rpace_lock);
}
__attribute__((unused)) static void rpace_drawn(double d,int kind,int64_t est) {rpace_drawn_alt(d,kind,est,NULL);}
static unsigned rpace_bin(double x) {if(!(x>0)) return 0;double b=x*32.0;return b>=(double)RPACE_BINS?RPACE_BINS:(unsigned)b;}
static void rpace_add(rpace_stat *s,double a,double i) {
    ++s->n;s->sum_a+=a;s->sum_a2+=a*a;s->sum_i+=i;s->sum_j2+=(a-i)*(a-i);if(a<0.05) ++s->stalls;
    ++s->hist_a[rpace_bin(a)];++s->hist_r[rpace_bin(i>0?a/i:0)];
}
/* The main thread, at the end of a present (mid: a midstep's draw) at `now` (performance counter). */
static void rpace_present(int mid,int64_t now) {
    const int64_t step=gate_tick_hz?rf_freq()/(int64_t)gate_tick_hz:0;
    if(step<=0) return;
    AcquireSRWLockExclusive(&rpace_lock);
    int found=0;double d=0;rpace_item shown;memset(&shown,0,sizeof(shown));
    while(rpace_count) {
        const rpace_item it=rpace_queue[rpace_head];rpace_head=(rpace_head+1)%RPACE_QUEUE;--rpace_count;
        if((it.kind==RPACE_KIND_MID)==(mid!=0)) {
            d=it.d;found=1;shown=it;
            /* the calibration: how late this kind's real present came against the estimate (a tenth of a second at most) */
            const int64_t late=it.est?now-it.est:INT64_MAX;
            if(late!=INT64_MAX && late<rf_freq()/10 && late>-rf_freq()/10) {
                const int64_t was=InterlockedCompareExchange64(&rpace_late[it.kind],0,0);
                InterlockedExchange64(&rpace_late[it.kind],rpace_late_n[it.kind]++?was+(late-was)/8:late);
            }
            break;
        }
        ++rpace_dropped;
    }
    if(!found) ++rpace_unpaired;
    else {
        if(rpace_have_last && now>rpace_last_p) {
            const double i=(double)(now-rpace_last_p)/(double)step,a=d-rpace_last_d;
            if((now-rpace_last_p)*1000>(int64_t)RPACE_GAP_MS*rf_freq() || a<-0.5 || a>4.0) ++rpace_gaps;
            else {rpace_add(&rpace_all,a,i);rpace_add(&rpace_win,a,i);}
        }
        rpace_have_last=1;rpace_last_d=d;rpace_last_p=now;
        if(shown.has_alt) rbest_note(now,shown.alt,step);
        wsm_present(&shown.eye,shown.d,shown.tick,now,step);
    }
    ReleaseSRWLockExclusive(&rpace_lock);
}
/* The value (x1000) below which `permille` of a histogram's samples lie (a bin's middle). */
static unsigned rpace_pct(const uint64_t *h,uint64_t n,unsigned permille) {
    if(!n) return 0;
    uint64_t want=(n*permille+999)/1000,seen=0;if(!want) want=1;
    for(unsigned b=0;b<=RPACE_BINS;b++) {seen+=h[b];if(seen>=want) return (unsigned)((2*b+1)*1000/64);}
    return (unsigned)((2*RPACE_BINS+1)*1000/64);
}
static int rpace_stat_text(const rpace_stat *s,const char *p,char *out,size_t capacity) {
    const double n=s->n?(double)s->n:1.0,mean=s->sum_a/n,var=s->sum_a2/n-mean*mean;
    int k=snprintf(out,capacity," %sn=%llu %sint_x1000=%.0f %sadv_mean_x1000=%.0f %sadv_x1000=%u/%u/%u %sadv_sd_x1000=%.0f %sspeed_x1000=%u/%u/%u %sjudder_x1000=%.0f %sstalls=%llu",
        p,(unsigned long long)s->n,p,1000.0*s->sum_i/n,p,1000.0*mean,p,rpace_pct(s->hist_a,s->n,100),rpace_pct(s->hist_a,s->n,500),rpace_pct(s->hist_a,s->n,900),
        p,1000.0*sqrt(var>0?var:0),p,rpace_pct(s->hist_r,s->n,100),rpace_pct(s->hist_r,s->n,500),rpace_pct(s->hist_r,s->n,900),
        p,1000.0*sqrt(s->sum_j2/n),p,(unsigned long long)s->stalls);
    return k>0 && (size_t)k<capacity?k:0;
}
static int rpace_status(char *out,size_t capacity) {
    AcquireSRWLockExclusive(&rpace_lock);
    int n=snprintf(out,capacity,"clock=%s dropped=%llu unpaired=%llu gaps=%llu overflow=%llu auto=%d/%llu/%llu/%llu late_us=%lld/%lld/%lld",
        rdisp_clock_names[rdisp_clock_mode],(unsigned long long)rpace_dropped,(unsigned long long)rpace_unpaired,(unsigned long long)rpace_gaps,
        (unsigned long long)rpace_overflow,rdisp_auto_behind,(unsigned long long)rdisp_auto_switches,(unsigned long long)rdisp_auto_smooth_frames,
        (unsigned long long)rdisp_auto_frames,
        (long long)(rpace_late_of(RPACE_KIND_STEP)*1000000/rf_freq()),(long long)(rpace_late_of(RPACE_KIND_RENDER)*1000000/rf_freq()),
        (long long)(rpace_late_of(RPACE_KIND_MID)*1000000/rf_freq()));
    int k=n>0 && (size_t)n<capacity?rpace_stat_text(&rpace_all,"",out+n,capacity-(size_t)n):0;
    n=k?n+k:0;
    k=n?rpace_stat_text(&rpace_win,"w_",out+n,capacity-(size_t)n):0;
    n=k?n+k:0;
    if(n && rdisp_clock_mode==RDISP_CLOCK_BEST) {   /* pick/switches/frames gap/frames steady/rms gap x1000/rms steady x1000 */
        k=snprintf(out+n,capacity-(size_t)n," best=%ld/%llu/%llu/%llu/%.0f/%.0f",(long)InterlockedCompareExchange(&rdisp_best_pick,0,0),
            (unsigned long long)rbest_switches,(unsigned long long)rdisp_best_frames[0],(unsigned long long)rdisp_best_frames[1],
            1000.0*sqrt(rbest_ms[0]>0?rbest_ms[0]:0),1000.0*sqrt(rbest_ms[1]>0?rbest_ms[1]:0));
        n=k>0 && (size_t)k<capacity-(size_t)n?n+k:0;
    }
    memset(&rpace_win,0,sizeof(rpace_win));
    ReleaseSRWLockExclusive(&rpace_lock);
    return n;
}
/* gate.render_clock(mode): 'gap', 'steady', 'smooth', 'auto' or 'best', before the start; afterwards the same value only. */
static int rdisp_clock_of(const char *text,size_t length) {
    if(text && length==3 && !memcmp(text,"gap",3)) return RDISP_CLOCK_GAP;
    if(text && length==6 && !memcmp(text,"steady",6)) return RDISP_CLOCK_STEADY;
    if(text && length==6 && !memcmp(text,"smooth",6)) return RDISP_CLOCK_SMOOTH;
    if(text && length==4 && !memcmp(text,"auto",4)) return RDISP_CLOCK_AUTO;
    if(text && length==4 && !memcmp(text,"best",4)) return RDISP_CLOCK_BEST;
    return -1;
}
static int rdisp_clock_arm(int mode,int started) {
    if(mode!=RDISP_CLOCK_GAP && mode!=RDISP_CLOCK_STEADY && mode!=RDISP_CLOCK_SMOOTH && mode!=RDISP_CLOCK_AUTO && mode!=RDISP_CLOCK_BEST) return 0;
    if(started) return rdisp_clock_mode==mode;
    rdisp_clock_mode=mode;rdisp_clock_valid=0;
    AcquireSRWLockExclusive(&rpace_lock);rbest_reset();ReleaseSRWLockExclusive(&rpace_lock);
    return 1;
}
__attribute__((unused)) static double rdisp_display_offset(void) { /* the hook interface */return rdisp_window || rdisp_open?rdisp_s_world:0.0;}
/* Slot 10 entry (MoveWorker, before predict_present_enter): the offset, and in a step frame the step's sample. */
static void rdisp_sample(void) {
    rdisp_window=0;rdisp_override_count=0;rdisp_s_time=rdisp_s_world=rdisp_s_camera=0;fpred_shift=0;
    if(!stats.active || !rf_fps) return;
    rdisp_render_frame=InterlockedCompareExchange(&rf_frame_open,0,0)!=0;
    {
        const int64_t present=rdisp_present_at(),step=gate_tick_hz?rf_freq()/(int64_t)gate_tick_hz:0;
        const int kind=InterlockedCompareExchange(&rmid_open,0,0)?RPACE_KIND_MID:rdisp_render_frame?RPACE_KIND_RENDER:RPACE_KIND_STEP;
        int64_t estimate=present;double alt[2];int have_alt=0;
        if(rdisp_clock_mode==RDISP_CLOCK_STEADY) rdisp_s_time=rdisp_steady(present,stats.issued,step);
        else if(rdisp_clock_mode==RDISP_CLOCK_BEST) {   /* gap's offset and the calibrated steady clock's; the main thread's pick */
            const double gap=!rdisp_render_frame?0.0:kind==RPACE_KIND_MID?rmid_s:rdisp_time_offset();
            estimate=rdisp_present_smooth();
            rdisp_s_time=rdisp_best(estimate+rpace_late_of(kind),stats.issued,step,gap,alt);have_alt=1;
        }
        else if(rdisp_clock_mode==RDISP_CLOCK_SMOOTH) {   /* at the presentation the kind's real presents come at (RENDER_PACE) */
            estimate=rdisp_present_smooth();
            rdisp_s_time=rdisp_smooth(estimate+rpace_late_of(kind),stats.issued,step,InterlockedCompareExchange64(&rmid_period,0,0));
        }
        else if(rdisp_clock_mode==RDISP_CLOCK_AUTO) {
            estimate=rdisp_present_smooth();++rdisp_auto_frames;
            if(rdisp_auto_is_behind((uint64_t)InterlockedCompareExchange64(&rmid_window_mean_us,0,0),gate_tick_hz)) {
                rdisp_s_time=rdisp_smooth(estimate+rpace_late_of(kind),stats.issued,step,InterlockedCompareExchange64(&rmid_period,0,0));
                ++rdisp_auto_smooth_frames;
            } else {
                rdisp_s_time=!rdisp_render_frame?0.0:kind==RPACE_KIND_MID?rmid_s:rdisp_time_offset();
                rdisp_smooth_follow(estimate+rpace_late_of(kind),stats.issued,rdisp_s_time);
            }
        }
        else if(rdisp_render_frame) rdisp_s_time=kind==RPACE_KIND_MID?rmid_s:rdisp_time_offset();
        if(wsm_armed) {   /* the walking view's own clock, at the presentation 'best' estimates for this picture */
            const int64_t at=(rdisp_clock_mode==RDISP_CLOCK_BEST || rdisp_clock_mode==RDISP_CLOCK_SMOOTH || rdisp_clock_mode==RDISP_CLOCK_AUTO?
                estimate:rdisp_present_smooth())+rpace_late_of(kind);
            wsm_clock(stats.issued,rdisp_s_time,at,rdisp_unit(step));
            fpred_shift=wsm_shift();
        }
        rdisp_judder_note(present,stats.issued,rdisp_s_time,step);
        rpace_drawn_alt((double)stats.issued+rdisp_s_time,kind,estimate,have_alt?alt:NULL);
    }
    rdisp_s_world=rdisp_motion_mode==RDISP_INTERPOLATE?rdisp_s_time-1.0:rdisp_s_time;
    rdisp_s_camera=rdisp_camera_mode==RDISP_INTERPOLATE?rdisp_s_time-1.0:rdisp_s_time;
    rdisp_window=1;
    if(!rdisp_render_frame) cwatch_sample();   /* lockstep_crowd_watch.h (a diagnostic, off unless asked): once a step */
    if(!rdisp_armed || !InterlockedCompareExchange(&rdisp_active,0,0) || rdisp_render_frame) return;
    unsigned bank=2;
    if(!InterlockedCompareExchange(&rf_ready_flag,0,0) || !sample_read(X4P(RDISP_VIEW_INDEX),&bank,4) || bank>1) {
        rdisp_cam_reset();rdisp_items_reset();return;
    }
    LARGE_INTEGER t0,t1;QueryPerformanceCounter(&t0);
    rdisp_bank=bank;++rdisp_samples;
    if(!rdisp_sample_camera(bank)) {++rdisp_sample_fail;rdisp_cam_reset();rdisp_items_reset();}
    else if(rdisp_motion_mode) {rdisp_sample_items(bank);if(rdisp_items_valid) rahead_step();}
    QueryPerformanceCounter(&t1);
    rdisp_sample_us=rf_us(t1.QuadPart-t0.QuadPart);rdisp_sample_us_sum+=rdisp_sample_us;if(rdisp_sample_us>rdisp_sample_us_max) rdisp_sample_us_max=rdisp_sample_us;
    rdisp_last_tick=stats.issued;
}
/* The hook interface: a pose drawn instead for one component in this slot 10 call (see above). */
__attribute__((unused)) static int rdisp_override(void *object,const float pose[12]) { /* the hook interface */
    if(!rdisp_armed || !InterlockedCompareExchange(&rdisp_active,0,0) || !rdisp_window || !object || !pose || rdisp_override_count>=RDISP_OVERRIDES) {
        ++rdisp_override_refused;return 0;
    }
    for(unsigned i=0;i<12;i++) if(!isfinite(pose[i])) {++rdisp_override_refused;return 0;}
    for(unsigned i=0;i<rdisp_override_count;i++) if(rdisp_overrides[i].object==object) {memcpy(rdisp_overrides[i].pose,pose,sizeof(rdisp_overrides[i].pose));return 1;}
    rdisp_overrides[rdisp_override_count].object=object;memcpy(rdisp_overrides[rdisp_override_count].pose,pose,sizeof(rdisp_overrides[0].pose));
    ++rdisp_override_count;return 1;
}
/* ---- slot 10: the swaps ---- */
static int rdisp_is_overridden(const void *object) {
    for(unsigned i=0;i<rdisp_override_count;i++) if(rdisp_overrides[i].object==object) return 1;
    return 0;
}
/* A private copy of the engine's block with this pose, swapped into the view cache's +0x28. */
static int rdisp_swap_in(unsigned char *vc,unsigned char *engine,const float pose[16]) {
    if(rdisp_swap_count>=sizeof(rdisp_swaps)/sizeof(*rdisp_swaps)) return 0;
    unsigned char *mine=rdisp_blocks[rdisp_swap_count];
    if(!sample_read(engine,mine,RDISP_BLOCK_BYTES)) return 0;
    for(unsigned i=0;i<4;i++) memcpy(mine+16*i,pose+4*i,12);
    if(InterlockedCompareExchangePointer((void*volatile*)(vc+RDISP_VC_BLOCK),mine,engine)!=engine) return 0;
    rdisp_swaps[rdisp_swap_count].slot=vc+RDISP_VC_BLOCK;rdisp_swaps[rdisp_swap_count].engine=engine;rdisp_swaps[rdisp_swap_count].mine=mine;
    ++rdisp_swap_count;return 1;
}
static void rdisp_apply_items(double s,unsigned *moved,unsigned *swapped,unsigned *stale,double *disp) {
    const rdisp_item *items=rdisp_items[rdisp_gen];unsigned count=rdisp_item_count[rdisp_gen];
    for(unsigned i=0;i<count;i++) {
        const rdisp_item *it=&items[i];
        if(!it->moved && !it->ahead) continue;
        ++*moved;
        if(rdisp_is_overridden(it->object) || (rdisp_owns && rdisp_owns(it->object))) {++rdisp_owned;continue;}
        if(rdisp_claimed && rdisp_claimed(it->id)) {++rdisp_claimed_n;continue;}   /* the foot layer draws its figures itself */
        unsigned char *vc=rdisp_vc(it->object,rdisp_bank),*block=NULL;float now[16];
        if(!sample_read(vc+RDISP_VC_BLOCK,&block,8) || block!=it->block || !sample_read(block,now,64) || memcmp(now,it->pose,64)) {++*stale;++rdisp_stale;continue;}
        rdisp_xf b,d;float shown[16];rdisp_xf_from(it->pose,&b);
        if(!it->ahead || !rahead_shown(it->ahead,s,&d)) {if(!it->moved) continue;rdisp_advance(&b,it->dp,it->w,s,&d);}
        memcpy(shown,it->pose,64);rdisp_xf_to(&d,shown);
        double moved_m=fabs(s)*rdisp_norm3(it->dp),moved_rad=fabs(s)*rdisp_norm3(it->w);
        if(moved_m>*disp) *disp=moved_m;
        if(moved_m>rdisp_disp_m) rdisp_disp_m=moved_m;
        if(moved_rad>rdisp_disp_rad) rdisp_disp_rad=moved_rad;
        if(rdisp_swap_in(vc,block,shown)) {++*swapped;++rdisp_swapped;} else {++*stale;++rdisp_stale;}
    }
}
static void rdisp_apply_overrides(unsigned *swapped) {
    for(unsigned i=0;i<rdisp_override_count;i++) {
        unsigned char *vc=rdisp_vc(rdisp_overrides[i].object,rdisp_bank),*block=NULL;float shown[16];
        if(!sample_read(vc+RDISP_VC_BLOCK,&block,8) || !block || ((uintptr_t)block&15) || !sample_read(block,shown,64)) {++rdisp_override_refused;continue;}
        for(unsigned r=0;r<4;r++) memcpy(shown+4*r,rdisp_overrides[i].pose+3*r,12);
        if(rdisp_swap_in(vc,block,shown)) {++*swapped;++rdisp_overridden;} else ++rdisp_override_refused;
    }
}
/* ---- slot 10: the camera's view bank ---- */
/* The camera's chain above its first displaced member k (1 Dec, the user's 0.24 test: 'inside a capital ship's sphere of
 * influence, when I turn my ship, the ship appears to stutter'). X4 carries a small ship in a capital's local space there:
 * the own ship's cached parent is the capital, which stage 3 draws displaced too (interpolated at the world's offset).
 * Every follower took only the first displaced member: G = M'_(k+1) M_(k+1)^-1 for every entry above it, the capital's
 * entry as simulated, while its mesh was drawn at its displaced pose; the camera rode the simulated capital by the
 * capital's display offset (a whole step of its motion in a step frame of interpolate mode, about half in a frame
 * between), so the capital, and the world with it, jumped against the view at the step rate. Here every member above k
 * that is drawn displaced in this call (rdisp_drawn_pose: stage 3's swaps, an override, the predictor's), under its
 * cached parent, carries the chain on: M'_(i+1) = M'_i D_i with D_i its drawn pose; a member drawn as simulated keeps
 * its place relative to the one below: M'_(i+1) = (M'_i M_i^-1) M_(i+1). out[i] for i > k, and out[0] (the root) =
 * G_top M_0 with G_top the last member's M'_i M_i^-1. Returns the members above k it carried on displaced (0: as before),
 * or -1 when a matrix does not invert. */
static int rdisp_drawn_pose(unsigned char *object,unsigned bank,float out[16]);
static uint64_t rdisp_chain_carried;
static int rdisp_chain_above(const unsigned char *bytes,unsigned count,unsigned k,const rdisp_xf *next,unsigned bank,rdisp_xf out[RDISP_CHAIN_MAX]) {
    int carried=0;rdisp_xf cur=*next;float f[16];
    for(unsigned i=k+1;i<count;i++) {
        out[i]=cur;
        if(i+1>=count) break;
        rdisp_xf mi,mi_inv,g,mn;rdisp_entry_pose(bytes,i,f);rdisp_xf_from(f,&mi);
        unsigned char *key=rdisp_entry_key(bytes,i),*parent=NULL;float drawn[16];
        if(key && rdisp_drawn_pose(key,bank,drawn) && sample_read(rdisp_vc(key,bank),&parent,8) && parent==rdisp_entry_key(bytes,i+1)) {
            rdisp_xf d;rdisp_xf_from(drawn,&d);rdisp_compose(&cur,&d,&cur);++carried;continue;
        }
        if(!rdisp_inverse(&mi,&mi_inv)) return -1;
        rdisp_compose(&cur,&mi_inv,&g);rdisp_entry_pose(bytes,i+1,f);rdisp_xf_from(f,&mn);rdisp_compose(&g,&mn,&cur);
    }
    rdisp_xf top,top_inv,g,m0;rdisp_entry_pose(bytes,count-1,f);rdisp_xf_from(f,&top);
    if(!rdisp_inverse(&top,&top_inv)) return -1;
    rdisp_compose(&out[count-1],&top_inv,&g);rdisp_entry_pose(bytes,0,f);rdisp_xf_from(f,&m0);rdisp_compose(&g,&m0,&out[0]);
    if(carried) ++rdisp_chain_carried;
    return carried;
}
static rdisp_mark rdisp_cam_mark;
static int rdisp_cam_apply(double s,int camera_moves,double *cam_rad,double *cam_m) {
    if(!rdisp_cam.valid) return 0;
    unsigned char *camera,*table,*entries,*anchor;uint64_t count;unsigned char now[RDISP_CHAIN_MAX*RDISP_ENTRY];
    if(!rdisp_table(rdisp_bank,&camera,&table,&entries,&count,&anchor) || camera!=rdisp_cam.camera || table!=rdisp_cam.table ||
       entries!=rdisp_cam.entries || anchor!=rdisp_cam.anchor || count!=rdisp_cam.count || !sample_read(entries,now,(size_t)count*RDISP_ENTRY) ||
       memcmp(now,rdisp_cam.bytes,(size_t)count*RDISP_ENTRY)) {++rdisp_cam_stale;return 0;}
    /* D: the camera's own change in its frame. */
    rdisp_xf d,c1,inverse;rdisp_identity(&d);
    if(camera_moves && rdisp_cam_motion && s!=0) {
        rdisp_advance(&rdisp_cam.anchor_pose,rdisp_cam_dp,rdisp_cam_w,s,&c1);
        if(!rdisp_inverse(&rdisp_cam.anchor_pose,&inverse)) {++rdisp_cam_stale;return 0;}
        rdisp_compose(&c1,&inverse,&d);
        *cam_rad=fabs(s)*rdisp_norm3(rdisp_cam_w);*cam_m=fabs(s)*rdisp_norm3(rdisp_cam_dp);
        if(*cam_rad>rdisp_cam_rad_max) rdisp_cam_rad_max=*cam_rad;
        if(*cam_m>rdisp_cam_m_max) rdisp_cam_m_max=*cam_m;
    }
    /* On foot (above): entries from 2 up take the walk's G, entry 1 keeps D. M_2' is the own walk's prediction when it leads
     * (lockstep_foot_predict.h: the step frame too), else M_2 advanced by s along the last step. */
    rdisp_xf d2=d,predicted;int walk=0;
    const int foot=camera_moves && count>=3 && fpred_pose(&predicted);
    if(foot || (camera_moves && rdisp_walk_motion && s!=0 && count>=3)) {
        rdisp_xf m2,m2s,m2_inv;float f[16];double dp[3],w[3];
        rdisp_entry_pose(rdisp_cam.bytes,2,f);rdisp_xf_from(f,&m2);
        if(!rdisp_inverse(&m2,&m2_inv)) {++rdisp_cam_stale;return 0;}
        if(foot) {m2s=predicted;rdisp_motion_of(&m2,&m2s,dp,w);}
        else {rdisp_advance(&m2,rdisp_walk_dp,rdisp_walk_w,s,&m2s);for(unsigned i=0;i<3;i++) {dp[i]=s*rdisp_walk_dp[i];w[i]=s*rdisp_walk_w[i];}}
        rdisp_compose(&m2s,&m2_inv,&d2);walk=1;
        const double m=rdisp_norm3(dp),rad=rdisp_norm3(w);
        if(m>rdisp_walk_m_max) rdisp_walk_m_max=m;
        if(*cam_m<m) *cam_m=m;
        if(*cam_rad<rad) *cam_rad=rad;
    }
    /* The first chain member drawn displaced (stage 3, an override, a predictor's swap): the entries above follow it. */
    rdisp_xf g=d2;unsigned k=0;
    for(unsigned i=1;i+1<count && !k;i++) {
        if(!rdisp_cam.chain_ok[i]) continue;
        unsigned char *key=rdisp_entry_key(rdisp_cam.bytes,i),*block=NULL;float pose[16];
        if(!sample_read(rdisp_vc(key,rdisp_bank)+RDISP_VC_BLOCK,&block,8) || !block || !sample_read(block,pose,64)) continue;
        if(block==rdisp_cam.chain_block[i] && !memcmp(pose,rdisp_cam.chain_pose[i],64)) continue;
        if(rdisp_cam.chain_parent[i]!=rdisp_entry_key(rdisp_cam.bytes,i+1) || !rdisp_finite(pose)) {++rdisp_chain_parent;continue;}
        rdisp_xf mk,mp,shown,mp_new,mp_inv;float f[16];
        rdisp_entry_pose(rdisp_cam.bytes,i,f);rdisp_xf_from(f,&mk);rdisp_entry_pose(rdisp_cam.bytes,i+1,f);rdisp_xf_from(f,&mp);
        rdisp_xf_from(pose,&shown);
        if(!rdisp_inverse(&mp,&mp_inv)) {++rdisp_chain_parent;continue;}
        rdisp_compose(i>=2?&d2:&d,&mk,&mp_new);rdisp_compose(&mp_new,&shown,&mp_new);rdisp_compose(&mp_new,&mp_inv,&g);
        k=i;++rdisp_chain;
    }
    if(!k && rdisp_is_identity(&d) && rdisp_is_identity(&d2)) {++rdisp_cam_identity;return 0;}
    if(walk) ++rdisp_walk_frames;
    /* The step frame of interpolate mode: X4 may have built view blocks from the bank before slot 10. */
    if(!rdisp_render_frame) {uint64_t blocks=0;if(sample_read(camera+RDISP_CAMERA_BLOCKS,&blocks,8) && blocks) ++rdisp_cam_cached;}
    rdisp_cam_open_count=0;rdisp_eye_open=0;
    if(rdisp_render_frame && sample_read(camera+RDISP_EYE,rdisp_eye_saved,RDISP_EYE_BYTES)) rdisp_eye_open=1;
    rdisp_xf above[RDISP_CHAIN_MAX];int carried=0;
    if(k) {   /* the members above k that are drawn displaced too (a capital the own ship rides in) */
        rdisp_xf mk1;float f[16];rdisp_entry_pose(rdisp_cam.bytes,k+1,f);rdisp_xf_from(f,&mk1);rdisp_compose(&g,&mk1,&above[k+1]);
        carried=rdisp_chain_above(rdisp_cam.bytes,(unsigned)count,k,&above[k+1],rdisp_bank,above);
        if(carried<0) {++rdisp_chain_parent;carried=0;}
    }
    for(unsigned i=0;i<count;i++) {
        rdisp_xf m,shown;float f[16];rdisp_entry_pose(rdisp_cam.bytes,i,f);rdisp_xf_from(f,&m);
        /* entry 1 the camera's own D (in the anchor's frame); up to the displaced member D2 (the walk's G, else D); the rest G */
        const rdisp_xf *x=i==1 && (k>=1 || walk)?&d:i>=2 && i<=k?&d2:&g;
        if(carried && (i==0 || i>k)) shown=above[i];
        else rdisp_compose(x,&m,&shown);
        memcpy(rdisp_cam_saved[i],f,64);rdisp_xf_to(&shown,f);memcpy(rdisp_cam_written[i],f,64);
    }
    rdisp_mark_set(&rdisp_cam_mark,camera,entries,anchor,rdisp_bank,(unsigned)count,rdisp_cam.bytes);
    for(unsigned i=0;i<count;i++) rdisp_mark_pose(&rdisp_cam_mark,i,rdisp_cam_written[i]);
    for(unsigned i=0;i<count;i++) memcpy(entries+i*RDISP_ENTRY+RDISP_ENTRY_POSE,rdisp_cam_written[i],64);
    rdisp_cam_open_count=(unsigned)count;++rdisp_cam_written_n;
    return 1;
}
static void rdisp_cam_leave(void) {
    if(!rdisp_cam_open_count) return;
    if(!rdisp_mark_kept(&rdisp_cam_mark)) {++rdisp_foreign;rdisp_cam_open_count=0;rdisp_eye_open=0;return;}   /* X4 replaced it: X4's, whole */
    for(unsigned i=0;i<rdisp_cam_open_count;i++) memcpy(rdisp_cam.entries+i*RDISP_ENTRY+RDISP_ENTRY_POSE,rdisp_cam_saved[i],64);
    ++rdisp_cam_restored;
    /* The eye slot 10 computed from the written bank: back to the step's (outside slot 10 nothing differs from stage 1). */
    if(rdisp_eye_open) {memcpy(rdisp_cam.camera+RDISP_EYE,rdisp_eye_saved,RDISP_EYE_BYTES);++rdisp_eye_restored;}
    rdisp_cam_open_count=0;rdisp_eye_open=0;
}
static void rdisp_swaps_leave(void) {
    for(unsigned i=rdisp_swap_count;i-->0;) {
        rdisp_swap *w=&rdisp_swaps[i];
        if(InterlockedCompareExchangePointer((void*volatile*)w->slot,w->engine,w->mine)!=w->mine) {++rdisp_foreign;rdisp_fail("block_foreign");}
        else ++rdisp_restores;
    }
    rdisp_swap_count=0;
}
static void rdisp_row_add(unsigned moved,unsigned swapped,unsigned stale,unsigned table,double s,double cam_rad,double cam_m,double disp) {
    if(!rdisp_rows_on) return;
    rdisp_row *r=&rdisp_rows[rdisp_row_seq%RDISP_ROWS];FILETIME ft;GetSystemTimePreciseAsFileTime(&ft);
    uint64_t t=((uint64_t)ft.dwHighDateTime<<32|ft.dwLowDateTime)/10000u;
    r->seq=rdisp_row_seq;r->tick=stats.issued;r->wall_ms=t>11644473600000ull?t-11644473600000ull:0;r->kind=rdisp_render_frame;
    r->s=s;r->cam_rad=cam_rad;r->cam_m=cam_m;r->disp_m=disp;r->moved=moved;r->swapped=swapped;r->stale=stale;r->table=table;
    ++rdisp_row_seq;
}
/* Slot 10 (MoveWorker, after predict_present_enter, before the original): returns 1 when anything is in place. */
static int rdisp_enter(void) {
    int window=rdisp_window;rdisp_window=0;
    if(!window || !rdisp_armed || !InterlockedCompareExchange(&rdisp_active,0,0) || !stats.active) return 0;
    if(rdisp_open) {++rdisp_nested;rdisp_fail("nested");return 0;}
    /* What this call draws: extrapolate leaves the step frame as simulated; interpolate draws it one step back. The own walk's
     * prediction draws the step frame too while it leads (lockstep_foot_predict.h). */
    if(fpred_armed) {fpred_frame(rdisp_s_camera+fpred_shift,rdisp_s_time+fpred_shift);wsm_item_pose();}
    int items=rdisp_motion_mode && rdisp_items_valid && (rdisp_s_world!=0 || rahead_count);
    int camera=rdisp_camera_mode && (rdisp_s_camera!=0 || fpred_leads());
    if(!items && !camera && !rdisp_override_count) return 0;
    LARGE_INTEGER t0,t1;QueryPerformanceCounter(&t0);
    unsigned moved=0,swapped=0,stale=0,table=0;double disp=0,cam_rad=0,cam_m=0;
    rdisp_swap_count=0;rdisp_cam_open_count=0;rdisp_eye_open=0;rdisp_open_thread=GetCurrentThreadId();rdisp_open=1;
    if(items) rdisp_apply_items(rdisp_s_world,&moved,&swapped,&stale,&disp);
    rdisp_apply_overrides(&swapped);
    rdisp_moved_last=moved;
    /* The bank follows the camera (stage 2) and a displaced chain member (stage 3, an override or a predictor's own swap). */
    if(camera || items || rdisp_override_count) table=(unsigned)rdisp_cam_apply(rdisp_s_camera,camera,&cam_rad,&cam_m);
    if(!rdisp_swap_count && !rdisp_cam_open_count) {rdisp_open=0;return 0;}   /* nothing moved: nothing to undo */
    ++rdisp_frames;if(rdisp_render_frame) ++rdisp_render_frames;else ++rdisp_step_frames;
    double s=items?rdisp_s_world:rdisp_s_camera;
    rdisp_s_last=s;if(fabs(s)>rdisp_s_max) rdisp_s_max=fabs(s);
    rdisp_row_add(moved,swapped,stale,table,s,cam_rad,cam_m,disp);
    QueryPerformanceCounter(&t1);rdisp_apply_us=rf_us(t1.QuadPart-t0.QuadPart);
    rdisp_stage="live";
    return 1;
}
/* After the original (also on unwind; before predict_present_leave): everything back. */
static void rdisp_leave(int entered) {
    if(!entered) return;
    LARGE_INTEGER t0,t1;QueryPerformanceCounter(&t0);
    rdisp_cam_leave();rdisp_swaps_leave();rdisp_open=0;
    QueryPerformanceCounter(&t1);rdisp_apply_us+=rf_us(t1.QuadPart-t0.QuadPart);
    rdisp_apply_us_sum+=rdisp_apply_us;if(rdisp_apply_us>rdisp_apply_us_max) rdisp_apply_us_max=rdisp_apply_us;
}
/* ---- the camera follows the presented own ship (own-ship prediction 'present'/'swap', every slot 10 call) ----
 * Found live 3 Nov (burst sheets of p2n, p2k and the defaults run d201f: client 2's own pilot drawn from inside or just
 * behind its head in 7 to 12 of 24 sampled frames whenever the prediction presents, render-only frames or not; none
 * without prediction (p2o), none with 'swap' (p2j)). The predictor swaps the own ship's pose block, but the camera's view
 * bank above the ship (its zone, sector, the root) is slot 3's refill from the live, simulated chain. X4 draws a character
 * relative to the render's reference through those entries (BodyClass::QueueRenderObjects 0x382a70: 0x3dde10 to
 * param_2[1], the camera through 0x979ef0), while the cockpit goes through the entries inside the ship: the pilot in the
 * own seat is drawn off by the lead, from inside or behind its head when the lead is a few centimetres (client 2's slot
 * ship has an ordinary character in its pilot seat; X4 draws no body for client 1's player). The eye, culling and LOD come
 * from the same zone-level entries.
 * So, as stage 2 does for a displaced chain member in its frames: when a ship the predictor swapped in this call is in the
 * camera's chain (key k, its cached parent the key k+1), every entry from k+1 up and the root becomes G M_X,
 * G = (M_k S'_k) M_(k+1)^-1 with S'_k the drawn pose: the camera hangs under the drawn ship. Written in this slot 10 call
 * only, after rdisp_enter (skipped when stage 2/3 wrote the bank in this call: it already follows the swap), put back
 * after the original when the bank still is what was written (else X4 replaced it, a view change: X4's stays, counted).
 * In a render-only frame the eye camera+0x890 that slot 10 recomputes goes back too (as stage 2); in a step frame it
 * stays the drawn camera's: outside slot 10 it is as client-local as the camera itself. The pins are rdisp's (checked at
 * the predictor's arm). Counted in OWN_PREDICT follow=written/restored/eye/rdisp/outside/parent/table/cached/replaced. */
static unsigned char rfol_saved[RDISP_CHAIN_MAX][64],rfol_written[RDISP_CHAIN_MAX][64],rfol_eye[RDISP_EYE_BYTES];
static unsigned char *rfol_entries,*rfol_camera;
static rdisp_mark rfol_mark;
static unsigned rfol_first,rfol_count;
static int rfol_open,rfol_eye_open;
static int rfol_written_entry(unsigned i) {return i==0 || i>rfol_first;}
static int rdisp_follow_enter(int displayed) {
    if(!opred_open) return 0;
    if(displayed && rdisp_cam_open_count) {++opred_follow_rdisp;return 0;}
    if(rfol_open) {InterlockedIncrement64(&opred_failures);opred_stage="follow_nested";return 0;}
    unsigned bank=2;unsigned char *camera,*table,*entries,*anchor;uint64_t count;unsigned char bytes[RDISP_CHAIN_MAX*RDISP_ENTRY];
    if(!image || !sample_read(X4P(RDISP_VIEW_INDEX),&bank,4) || bank>1 || !rdisp_table(bank,&camera,&table,&entries,&count,&anchor) ||
       !sample_read(entries,bytes,(size_t)count*RDISP_ENTRY) || rdisp_entry_key(bytes,0) || rdisp_entry_key(bytes,1)!=anchor) {
        ++opred_follow_table;return 0;
    }
    unsigned k=0,slot=0;
    for(unsigned i=1;i+1<count && !k;i++) {
        unsigned char *key=rdisp_entry_key(bytes,i);
        for(unsigned j=0;j<PILOT_SLOTS;j++) if(opred_open_at[j] && opred_open_object[j]==key) {k=i;slot=j;break;}
    }
    if(!k) {++opred_follow_outside;return 0;}
    unsigned char *parent=NULL;float f[16];
    rdisp_xf mk,mp,shown,mp_new,mp_inv,g;
    memcpy(f,opred_blocks[slot],64);
    if(!sample_read(rdisp_vc(rdisp_entry_key(bytes,k),bank),&parent,8) || parent!=rdisp_entry_key(bytes,k+1) || !rdisp_finite(f)) {
        ++opred_follow_parent;return 0;
    }
    rdisp_xf_from(f,&shown);rdisp_entry_pose(bytes,k,f);rdisp_xf_from(f,&mk);rdisp_entry_pose(bytes,k+1,f);rdisp_xf_from(f,&mp);
    for(unsigned i=0;i<count;i++) {rdisp_entry_pose(bytes,i,f);if(!rdisp_finite(f)) {++opred_follow_table;return 0;}}
    if(!rdisp_inverse(&mp,&mp_inv)) {++opred_follow_parent;return 0;}
    rdisp_compose(&mk,&shown,&mp_new);rdisp_compose(&mp_new,&mp_inv,&g);
    int render=InterlockedCompareExchange(&rf_frame_open,0,0)!=0;
    if(!render) {uint64_t blocks=0;if(sample_read(camera+RDISP_CAMERA_BLOCKS,&blocks,8) && blocks) ++opred_follow_cached;}
    rfol_first=k;rfol_count=(unsigned)count;
    rdisp_xf above[RDISP_CHAIN_MAX];int carried=rdisp_chain_above(bytes,(unsigned)count,k,&mp_new,bank,above);
    if(carried<0) {++opred_follow_parent;return 0;}
    for(unsigned i=0;i<rfol_count;i++) {
        if(!rfol_written_entry(i)) continue;
        rdisp_xf m,out;rdisp_entry_pose(bytes,i,f);rdisp_xf_from(f,&m);
        if(carried) out=above[i];else rdisp_compose(&g,&m,&out);
        memcpy(rfol_saved[i],f,64);rdisp_xf_to(&out,f);memcpy(rfol_written[i],f,64);
    }
    rfol_eye_open=render && sample_read(camera+RDISP_EYE,rfol_eye,RDISP_EYE_BYTES);
    rdisp_mark_set(&rfol_mark,camera,entries,anchor,bank,rfol_count,bytes);
    for(unsigned i=0;i<rfol_count;i++) if(rfol_written_entry(i)) rdisp_mark_pose(&rfol_mark,i,rfol_written[i]);
    for(unsigned i=0;i<rfol_count;i++) if(rfol_written_entry(i)) memcpy(entries+i*RDISP_ENTRY+RDISP_ENTRY_POSE,rfol_written[i],64);
    rfol_entries=entries;rfol_camera=camera;rfol_open=1;++opred_follow_written;
    return 1;
}
/* After the original (also on unwind; before rdisp_leave): the bank back, in a render-only frame the eye too. */
static void rdisp_follow_leave(int entered) {
    if(!entered || !rfol_open) return;
    if(!rdisp_mark_kept(&rfol_mark)) ++opred_follow_replaced;   /* X4 replaced it in this call (a view change): X4's, whole */
    else {
        for(unsigned i=0;i<rfol_count;i++) if(rfol_written_entry(i)) memcpy(rfol_entries+i*RDISP_ENTRY+RDISP_ENTRY_POSE,rfol_saved[i],64);
        ++opred_follow_restored;
        if(rfol_eye_open) {memcpy(rfol_camera+RDISP_EYE,rfol_eye,RDISP_EYE_BYTES);++opred_follow_eye;}
    }
    rfol_open=0;rfol_eye_open=0;rfol_count=0;
}
/* ---- the other cameras follow what they hang from (every slot 10 call that draws a component displaced) ----
 * Found live 23 Nov (mission sweep, two clients, client 2's story call "Incoming call: Haile Shinamon" while the caller's
 * ship flies to its first satellite, 37 FPS: PrintWindow bursts, 45 single-frame flashes in 20 s over the whole monitor:
 * the caller's face lit from two directions and the view through her canopy jumping between two pictures, frame after
 * frame; the same call with her ship parked at the satellite: none). Every camera of the universe's list (+0x2c0, count
 * +0x3c0: the player camera +0x3d0 and the cutscene cameras of the comm monitor, the briefings and full-screen
 * cutscenes) has a view bank refilled in the step's slot 3 (Galaxy::PopulateCache 0x9fe573 -> 0x979ce0 -> 0x9799f0 for
 * each camera; a cutscene shot's own update 0x10d8bc6 runs from the cutscene manager's frame update 0x10f1930, called
 * from the same PopulateCache 0x9fe413), never inside slot 10. Stage 3 (and an override, and the own-ship predictor)
 * draws a moving object of the zone at another pose than the simulated one in a slot 10 call, but only the player
 * camera's bank followed it (rdisp_cam_apply, rdisp_follow_enter). A cutscene camera mounted in that object (the
 * comm monitor's camera in the caller's cockpit) kept the simulated chain above it, so what X4 draws through the view
 * caches (the characters, the world outside, the lighting) and what it draws through the camera's entries inside the
 * object (the cockpit) disagreed by the object's display offset, which changes between step frames (s -1 in interpolate
 * mode) and render-only frames (s about -0.5).
 * So here, for every other camera, as for the player camera: when a member k of its chain (its cached parent the key
 * k+1) is drawn displaced in this call, every entry from k+1 up and the root becomes G M_X, G = (M_k S'_k) M_(k+1)^-1
 * with S'_k the drawn pose: the camera hangs under the drawn object. After stage 3 and the predictor (all swaps are
 * in place), before the original; put back after it when the bank still is what was written, else X4's stays and is
 * counted (others= foreign; rdisp_mark_kept). In a render-only frame the eye
 * camera+0x890 that slot 10 recomputed goes back too. Counted in RENDER_DISPLAY others=cameras/written/restored/eye/
 * foreign/table/parent. */
#define RDISP_OTHERS 8u
typedef struct {
    unsigned char *camera,*entries;unsigned first,count;int eye;rdisp_mark mark;
    unsigned char saved[RDISP_CHAIN_MAX][64],written[RDISP_CHAIN_MAX][64],eye_bytes[RDISP_EYE_BYTES];
} rdisp_other;
static rdisp_other rdisp_others[RDISP_OTHERS];
static unsigned rdisp_other_open;
static uint64_t rdisp_oth_cameras,rdisp_oth_written,rdisp_oth_restored,rdisp_oth_eye,rdisp_oth_foreign,rdisp_oth_table,rdisp_oth_parent,rdisp_oth_full;
/* A camera's view bank for the bank (rdisp_table's reading for any camera). */
static int rdisp_table_of(unsigned char *camera,unsigned bank,unsigned char **entries,uint64_t *count,unsigned char **anchor) {
    unsigned char *table=camera+RDISP_TABLE+bank*RDISP_TABLE_STRIDE;uint64_t capacity=0;
    if(!sample_read(table+RDISP_TABLE_CAPACITY,&capacity,8) || !sample_read(table+RDISP_TABLE_COUNT,count,8) || !sample_read(table,anchor,8)) return 0;
    if(capacity==RDISP_TABLE_INLINE) *entries=table+RDISP_TABLE_ENTRIES;
    else if(!sample_read(table+RDISP_TABLE_ENTRIES,entries,8)) return 0;
    return *entries && *anchor && *count>=2 && *count<=RDISP_CHAIN_MAX && *count<=capacity;
}
/* The pose this slot 10 call draws for a component that is displaced in it (stage 3 or an override: one of the swaps;
 * the own-ship predictor's): 1 and its first 64 bytes; 0 when it is drawn as simulated. */
static int rdisp_drawn_pose(unsigned char *object,unsigned bank,float out[16]) {
    if(rdisp_open && bank==rdisp_bank) {
        unsigned char *const slot=rdisp_vc(object,bank)+RDISP_VC_BLOCK;
        for(unsigned i=0;i<rdisp_swap_count;i++) if(rdisp_swaps[i].slot==slot) {
            unsigned char *block=NULL;
            if(!sample_read(slot,&block,8) || block!=rdisp_swaps[i].mine) return 0;
            memcpy(out,rdisp_swaps[i].mine,64);return rdisp_finite(out);
        }
    }
    for(unsigned j=0;opred_open && j<PILOT_SLOTS;j++) if(opred_open_at[j] && opred_open_object[j]==object) {
        memcpy(out,opred_blocks[j],64);return rdisp_finite(out);
    }
    return 0;
}
static int rdisp_others_enter(void) {
    rdisp_other_open=0;
    if(!image || (!(rdisp_open && rdisp_swap_count) && !opred_open)) return 0;   /* nothing is drawn displaced in this call */
    unsigned bank=2;unsigned char *universe=NULL,*player=NULL;uint64_t cameras=0;
    if(!sample_read(X4P(RDISP_VIEW_INDEX),&bank,4) || bank>1 || !sample_read(X4P(RDISP_UNIVERSE),&universe,8) || !universe ||
       !sample_read(universe+RDISP_CAMERA,&player,8) || !sample_read(universe+RDISP_CAMERA_LIST_COUNT,&cameras,8) || cameras>RDISP_CAMERA_LIST_MAX) {
        ++rdisp_oth_table;return 0;
    }
    const int render=InterlockedCompareExchange(&rf_frame_open,0,0)!=0;
    for(uint64_t c=0;c<cameras;c++) {
        unsigned char *camera=NULL,*entries=NULL,*anchor=NULL;uint64_t count=0;unsigned char bytes[RDISP_CHAIN_MAX*RDISP_ENTRY];
        if(!sample_read(universe+RDISP_CAMERA_LIST+8*c,&camera,8) || !camera || camera==player) continue;
        ++rdisp_oth_cameras;
        if(!rdisp_table_of(camera,bank,&entries,&count,&anchor) || !sample_read(entries,bytes,(size_t)count*RDISP_ENTRY) ||
           rdisp_entry_key(bytes,0) || rdisp_entry_key(bytes,1)!=anchor) {++rdisp_oth_table;continue;}
        unsigned k=0;float shown_f[16];
        for(unsigned i=1;i+1<count && !k;i++) {
            unsigned char *key=rdisp_entry_key(bytes,i),*parent=NULL;
            if(!key || !rdisp_drawn_pose(key,bank,shown_f)) continue;
            if(!sample_read(rdisp_vc(key,bank),&parent,8) || parent!=rdisp_entry_key(bytes,i+1)) {++rdisp_oth_parent;break;}
            k=i;
        }
        if(!k) continue;
        if(rdisp_other_open>=RDISP_OTHERS) {++rdisp_oth_full;break;}
        float f[16];int finite=1;
        for(unsigned i=0;i<count && finite;i++) {rdisp_entry_pose(bytes,i,f);finite=rdisp_finite(f);}
        rdisp_xf mk,mp,shown,mp_new,mp_inv,g;
        rdisp_xf_from(shown_f,&shown);rdisp_entry_pose(bytes,k,f);rdisp_xf_from(f,&mk);rdisp_entry_pose(bytes,k+1,f);rdisp_xf_from(f,&mp);
        if(!finite || !rdisp_inverse(&mp,&mp_inv)) {++rdisp_oth_table;continue;}
        rdisp_compose(&mk,&shown,&mp_new);rdisp_compose(&mp_new,&mp_inv,&g);
        rdisp_xf above[RDISP_CHAIN_MAX];int carried=rdisp_chain_above(bytes,(unsigned)count,k,&mp_new,bank,above);
        if(carried<0) {++rdisp_oth_table;continue;}
        rdisp_other *o=&rdisp_others[rdisp_other_open];
        o->camera=camera;o->entries=entries;o->first=k;o->count=(unsigned)count;
        for(unsigned i=0;i<o->count;i++) {
            if(i && i<=k) continue;
            rdisp_xf m,out;rdisp_entry_pose(bytes,i,f);rdisp_xf_from(f,&m);
            if(carried) out=above[i];else rdisp_compose(&g,&m,&out);
            memcpy(o->saved[i],f,64);rdisp_xf_to(&out,f);memcpy(o->written[i],f,64);
        }
        o->eye=render && sample_read(camera+RDISP_EYE,o->eye_bytes,RDISP_EYE_BYTES);
        rdisp_mark_set(&o->mark,camera,entries,anchor,bank,o->count,bytes);
        for(unsigned i=0;i<o->count;i++) if(!i || i>k) rdisp_mark_pose(&o->mark,i,o->written[i]);
        for(unsigned i=0;i<o->count;i++) if(!i || i>k) memcpy(entries+i*RDISP_ENTRY+RDISP_ENTRY_POSE,o->written[i],64);
        ++rdisp_other_open;++rdisp_oth_written;
    }
    return rdisp_other_open!=0;
}
/* After the original (also on unwind; first of the leaves): the banks back, in a render-only frame the eyes too. */
static void rdisp_others_leave(int entered) {
    if(!entered) return;
    for(unsigned n=rdisp_other_open;n-->0;) {
        rdisp_other *o=&rdisp_others[n];
        if(!rdisp_mark_kept(&o->mark)) {++rdisp_oth_foreign;continue;}
        for(unsigned i=0;i<o->count;i++) if(!i || i>o->first) memcpy(o->entries+i*RDISP_ENTRY+RDISP_ENTRY_POSE,o->saved[i],64);
        ++rdisp_oth_restored;
        if(o->eye) {memcpy(o->camera+RDISP_EYE,o->eye_bytes,RDISP_EYE_BYTES);++rdisp_oth_eye;}
    }
    rdisp_other_open=0;
}
/* ---- arming, the gate's checks, status ---- */
static int rdisp_mode_of(const char *text,size_t length) {
    if(!text) return RDISP_OFF;
    if(length==11 && !memcmp(text,"extrapolate",11)) return RDISP_EXTRAPOLATE;
    if(length==11 && !memcmp(text,"interpolate",11)) return RDISP_INTERPOLATE;
    return RDISP_OFF;
}
/* gate.render_camera(mode) / gate.render_motion(mode): after gate.render_frames, before the start; afterwards the same value only.
 * Reads no engine memory: the probe arms these in its arming pass, before gate.boot, when the gate has not verified X4.exe yet
 * and image is still NULL (reading the pins here faulted, 0xC0000005, live runs R3/R4 2026-11-01). The arm is recorded as
 * pending; the gate's first tick checks the pins and activates it (rdisp_check). Until then nothing is sampled or swapped. */
static int rdisp_arm(int camera,int mode,int started) {
    int *slot=camera?&rdisp_camera_mode:&rdisp_motion_mode;
    if(mode!=RDISP_EXTRAPOLATE && mode!=RDISP_INTERPOLATE) return 0;
    if(started) return *slot==mode;
    if(!rf_fps || rdisp_pins_checked<0) {rdisp_stage="refused";return 0;}
    *slot=mode;rdisp_armed=1;rdisp_pending=1;rdisp_restored=1;rdisp_stage="pending";rdisp_why="-";rdisp_failures=0;
    rdisp_cam_reset();rdisp_items_reset();
    InterlockedExchange(&rdisp_active,0);return 1;
}
/* Main-thread gate tick (the gate started: X4.exe verified, image set). The first one activates a pending arm when the pins
 * hold (else why=pins); a failure stops the gate (183). */
static int rdisp_check(void) {
    if(!rdisp_armed) return 1;
    if(rdisp_pending) {
        rdisp_pending=0;
        if(!image || !rdisp_pins()) return rdisp_fail("pins");
        rdisp_stage="armed";InterlockedExchange(&rdisp_active,1);
    }
    return !InterlockedCompareExchange64(&rdisp_failures,0,0);
}
/* finish(): nothing new from here; a slot 10 call in flight puts its own swaps back in its __finally. */
static void rdisp_restore(void) {
    InterlockedExchange(&rdisp_active,0);rdisp_pending=0;
    if(!rdisp_armed) return;
    for(unsigned i=0;i<200 && rdisp_open && GetCurrentThreadId()!=rdisp_open_thread;i++) Sleep(1);
    rdisp_restored=!rdisp_open && !rdisp_swap_count && !rdisp_cam_open_count;
    if(strcmp(rdisp_stage,"failed")) rdisp_stage="stopped";
}
static const char *rdisp_mode_name(int mode) {return mode==RDISP_EXTRAPOLATE?"extrapolate":mode==RDISP_INTERPOLATE?"interpolate":"off";}
static double rdisp_mean(const rdisp_stat *s) {return s->n?s->sum/(double)s->n:0.0;}
static int rdisp_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity,
        "camera=%s motion=%s armed=%d active=%ld stage=%s why=%s tick=%llu s_last=%.3f s_max=%.3f samples=%llu sample_fail=%llu "
        "sample_us=%llu/%llu/%llu frames=%llu step_frames=%llu render_frames=%llu apply_us=%llu/%llu/%llu zone=%d items=%u items_max=%llu capped=%llu "
        "zone_missing=%llu moved=%llu swapped=%llu restores=%llu owned=%llu overrides=%llu override_refused=%llu stale=%llu snaps=%llu reparented=%llu "
        "disp_m=%.4g disp_rad=%.4g err_m=%.4g/%.4g err_rad=%.4g/%.4g err_n=%llu err_hist=%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu "
        "cam_written=%llu cam_restored=%llu eye_restored=%llu cam_identity=%llu cam_stale=%llu cam_snaps=%llu cam_resets=%llu cam_cached=%llu "
        "chain=%llu chain_parent=%llu cam_rad=%.4g cam_m=%.4g cam_err_m=%.4g/%.4g cam_err_rad=%.4g/%.4g cam_err_n=%llu "
        "foreign=%llu nested=%llu failures=%lld restored=%d others=%llu/%llu/%llu/%llu/%llu/%llu/%llu/%llu "
        "clock=%s clock_resets=%llu judder_x1000=%.0f/%.0f judder_n=%llu stalls=%llu skips=%llu walk=%d/%llu/%llu/%llu/%llu/%.3g chain_carried=%llu",
        rdisp_mode_name(rdisp_camera_mode),rdisp_mode_name(rdisp_motion_mode),rdisp_armed,rdisp_active,rdisp_stage,rdisp_why,
        (unsigned long long)rdisp_last_tick,rdisp_s_last,rdisp_s_max,(unsigned long long)rdisp_samples,(unsigned long long)rdisp_sample_fail,
        (unsigned long long)rdisp_sample_us,(unsigned long long)(rdisp_samples?rdisp_sample_us_sum/rdisp_samples:0),(unsigned long long)rdisp_sample_us_max,
        (unsigned long long)rdisp_frames,(unsigned long long)rdisp_step_frames,(unsigned long long)rdisp_render_frames,
        (unsigned long long)rdisp_apply_us,(unsigned long long)(rdisp_frames?rdisp_apply_us_sum/rdisp_frames:0),(unsigned long long)rdisp_apply_us_max,
        rdisp_zone!=NULL,rdisp_item_count[rdisp_gen],(unsigned long long)rdisp_items_max,(unsigned long long)rdisp_capped,
        (unsigned long long)rdisp_zone_missing,(unsigned long long)rdisp_moved_last,(unsigned long long)rdisp_swapped,(unsigned long long)rdisp_restores,
        (unsigned long long)rdisp_owned,(unsigned long long)rdisp_overridden,(unsigned long long)rdisp_override_refused,(unsigned long long)rdisp_stale,
        (unsigned long long)rdisp_snaps,(unsigned long long)rdisp_reparented,rdisp_disp_m,rdisp_disp_rad,
        rdisp_mean(&rdisp_err_m),rdisp_err_m.max,rdisp_mean(&rdisp_err_rad),rdisp_err_rad.max,(unsigned long long)rdisp_err_m.n,
        (unsigned long long)rdisp_err_m.bucket[0],(unsigned long long)rdisp_err_m.bucket[1],(unsigned long long)rdisp_err_m.bucket[2],
        (unsigned long long)rdisp_err_m.bucket[3],(unsigned long long)rdisp_err_m.bucket[4],(unsigned long long)rdisp_err_m.bucket[5],
        (unsigned long long)rdisp_err_m.bucket[6],(unsigned long long)rdisp_err_m.bucket[7],
        (unsigned long long)rdisp_cam_written_n,(unsigned long long)rdisp_cam_restored,(unsigned long long)rdisp_eye_restored,
        (unsigned long long)rdisp_cam_identity,(unsigned long long)rdisp_cam_stale,(unsigned long long)rdisp_cam_snaps,(unsigned long long)rdisp_cam_resets,
        (unsigned long long)rdisp_cam_cached,(unsigned long long)rdisp_chain,(unsigned long long)rdisp_chain_parent,rdisp_cam_rad_max,rdisp_cam_m_max,
        rdisp_mean(&rdisp_cam_err_m),rdisp_cam_err_m.max,rdisp_mean(&rdisp_cam_err_rad),rdisp_cam_err_rad.max,(unsigned long long)rdisp_cam_err_m.n,
        (unsigned long long)rdisp_foreign,(unsigned long long)rdisp_nested,(long long)rdisp_failures,rdisp_restored,
        (unsigned long long)rdisp_oth_cameras,(unsigned long long)rdisp_oth_written,(unsigned long long)rdisp_oth_restored,
        (unsigned long long)rdisp_oth_eye,(unsigned long long)rdisp_oth_foreign,(unsigned long long)rdisp_oth_table,
        (unsigned long long)rdisp_oth_parent,(unsigned long long)rdisp_oth_full,
        rdisp_clock_names[rdisp_clock_mode],(unsigned long long)rdisp_clock_resets,
        rdisp_judder_n?1000.0*sqrt(rdisp_judder_sum2/(double)rdisp_judder_n):0.0,1000.0*rdisp_judder_max,(unsigned long long)rdisp_judder_n,
        (unsigned long long)rdisp_judder_stalls,(unsigned long long)rdisp_judder_skips,
        rdisp_walk_on,(unsigned long long)rdisp_walk_steps,(unsigned long long)rdisp_walk_frames,(unsigned long long)rdisp_walk_resets,
        (unsigned long long)rdisp_walk_snaps,rdisp_walk_m_max,(unsigned long long)rdisp_chain_carried);
    return n>0 && (size_t)n<capacity?n:0;
}
/* Row seq (or the oldest still kept); *next = the cursor after it; 0 when there is none yet. */
static int rdisp_row_text(uint64_t seq,char *out,size_t capacity,uint64_t *next) {
    if(seq>=rdisp_row_seq) return 0;
    if(rdisp_row_seq-seq>RDISP_ROWS) seq=rdisp_row_seq-RDISP_ROWS;
    const rdisp_row *r=&rdisp_rows[seq%RDISP_ROWS];
    int n=snprintf(out,capacity,"seq=%llu tick=%llu kind=%s wall_ms=%llu s=%.4f cam_mrad=%.3f cam_mm=%.1f moved=%u swapped=%u stale=%u table=%u disp_mm=%.1f",
        (unsigned long long)r->seq,(unsigned long long)r->tick,r->kind?"render":"step",(unsigned long long)r->wall_ms,r->s,r->cam_rad*1000.0,r->cam_m*1000.0,
        r->moved,r->swapped,r->stale,r->table,r->disp_m*1000.0);
    *next=seq+1;
    return n>0 && (size_t)n<capacity?n:0;
}

/* The join with the own-ship prediction, at its arm. Without it each draws the own ship on its own: the prediction at
 * offset 0 while the camera and the world are drawn at s (one step is 8 m at 240 m/s), stage 3 counting its swap as stale=
 * (live p2e: owned=0 stale=2068; with the join p2f: owned=2162 stale=0, census 0). */
static int opred_arm_joined(int mode,int others,unsigned tau_ms,unsigned cap,const char **why) {
    if(!opred_arm(mode,others,tau_ms,cap,why)) return 0;
    opred_display_offset=rdisp_display_offset;rdisp_owns=opred_owns;
    return 1;
}
