/* field_scan (native_gate_field_scan, 4 Dec): the candidates of a field's fill that are certainly outside the field,
 * skipped in bulk.
 *
 * X4 fills a cell with a field's objects in 0xee7290 (loop 0xee9190..0xee9e0f): for each of N candidates one step of
 * the loop's RNG chain, three random floats from the candidate's own copy of that state, a position in the cell, then
 * 0x768f40(region, &position) at 0xee92ff = "how dense is the region there". 0x768f40 asks the region's boundaries
 * "contains?" first (0x96e910): a cylinder a capsule test (0x971440), a sphere its distance (0x970bd0), a spline tube
 * (0x972880) the box around the whole spline (0x970170, the shape at the tube's +0x128) and, inside that box, its
 * group of capsules (0x96e800, the object at the tube's +0x70: one capsule per piece of the spline, asked one after
 * the other, 0x971440 each). A candidate outside every boundary gets density 0 and the loop goes on to the next one;
 * nothing else happens for it.
 * For a candidate in a tube's box but outside the tube X4 has asked every capsule by then: about 1.5 microseconds a candidate
 * (measured 4 Dec: 4.65 million candidates of 1,309 tube fills in the 7 s a player's arrival at big fields took; three
 * clients far apart). The gate's join waits for that pass, so every player stood still for those seconds.
 *
 * The stub of that call (the stub moves rsp into r8, so it sees the loop's frame) lets X4 answer for its candidate.
 * When X4's answer sends the loop on (|density| < 0.0001), the stub runs the chain ahead itself: for each next
 * candidate the three draws and a test against the boundaries' capsules, in the gate's own arithmetic, and only
 * "certainly outside every boundary X4 would accept in" counts (margins far above X4's float error; a tube's capsules
 * are all a tube can contain (its box only narrows them); a tube's many capsules are marked once per fill in a
 * grid over the cell, and a candidate in a grid cell that none of them reaches is outside). It stops at the first candidate that is not
 * certainly outside and writes the loop's counter and chain state as X4's loop would hold them before that candidate.
 * X4 then runs that candidate with its own code, as ever.
 * So every answer X4 acts on is X4's own, and the candidates skipped are ones X4 would have answered 0 for: objects,
 * order and RNG are untouched, a client with the skip and one without stay bit-identical.
 *
 * What the skip relies on, and how it is guarded:
 *   - the loop's frame and code: SHA-256 pins of the loop, the functions it calls for a rejected candidate and the
 *     boundary tests (rc_pins, group field_scan; both X4 builds through the build table);
 *   - a boundary's class: by the functions in its vtable slots; another class (a box, an unknown one) or a tube among
 *     the excluding boundaries means no skip for that fill;
 *   - a field's class: by its two functions the loop calls per candidate (its offset, its "near the arrival" answer);
 *   - at run time, at every candidate X4 evaluates: the frame (the candidate's own state three steps from the chain
 *     state, the chain's copy, the field of this region), X4's chain state and index against the gate's own run of
 *     the chain from the candidate it last saw or handed back, and X4's answer for any candidate a scan went over;
 *   - a fill's first FSC_AUDIT candidates after its first rejected one (the anchor) are never skipped: for each the
 *     position the gate derives against X4's, and the gate's verdict against X4's answer.
 *     Any difference switches the skip off for the session (fault=, failures= in the FIELD_SCAN row, which the
 *     session's watch reports).
 * 'check' mode skips nothing and compares every candidate X4 evaluates that way: verdict (the gate says "certainly
 * outside", X4 keeps the candidate), chain (X4's chain state against the state a hand-back would have left), counter
 * (X4's next candidate against the one a hand-back would have gone on to), frame and position. All must be 0.
 * A fill with the arrival's exclusion (candidates near a point left out before the density is asked) has gaps in
 * the indices X4 evaluates: there the chain is compared over the gap, the index only for order.
 * The skip's test is conservative only, so it may use any arithmetic: nothing of it reaches the simulation. */
#pragma once
#define FSC_A 0x5851f42d4c957f2dull
#define FSC_C 0x14057b7ef767814full
/* The frame of 0xee7290 from its rsp at the call (rbp = rsp + 0x100; the function's entry rsp = rsp + 0x978). */
#define FSC_F_LOCAL 0x50u               /* the candidate's own state: the chain state, then one step per draw */
#define FSC_F_COUNTER 0x58u             /* dword: the candidate's index */
#define FSC_F_COUNT 0x90u               /* dword [rbp-0x70]: the number of candidates */
#define FSC_F_ORIGIN 0x110u             /* [rbp+0x10]: the cell's centre x, y, z */
#define FSC_F_COPY 0x178u               /* [rbp+0x78]: the chain state's copy (the generation's state after the loop) */
#define FSC_F_CHAIN 0x1a0u              /* [rbp+0xa0]: the chain state, loaded for the next candidate */
#define FSC_F_EXT_Z 0x240u              /* [rbp+0x140]: half extent of the first draw's axis (z) */
#define FSC_F_ROWS 0x300u               /* [rbp+0x200]: the offset, then the rows of x, y, z (0x10 each) */
#define FSC_F_EXT_X 0x370u              /* [rbp+0x270]: of the third draw's axis (x) */
#define FSC_F_EXT_Y 0x380u              /* [rbp+0x280]: of the second draw's axis (y) */
#define FSC_F_ARRIVAL 0x9b0u            /* byte [rbp+0x8b0]: the generation's seventh argument (candidates near a point left out) */
#define FSC_F_SIZE 0x9b8u
#define FSC_EXACT 6u                    /* up to this many capsules: every candidate against each; more: the grid */
#define FSC_SHAPES_MAX 16384u           /* capsules of one fill (a tube has one per piece of its spline) */
#define FSC_INCLUDED 64u                /* including boundaries of one region */
#define FSC_GROUPS 33u                  /* the region's own shapes, and one group per tube */
#define FSC_GRID_BITS 6u
#define FSC_GRID 64u                    /* cells per draw: a row of the grid is one 64-bit word */
#define FSC_MARKS 200000u               /* rows of the grid marked by boxes for one fill at most; past that: row by row */
#define FSC_FINE_MIN 4096u              /* a fill of this many candidates is marked row by row from the start */
#define FSC_CTXS 16u                    /* one per thread that fills (the region thread, the main thread, ...) */
#define FSC_AUDIT 16u                   /* a fill's first candidates after its anchor: compared, none skipped */
#define FSC_MIN 64u                     /* a fill of fewer candidates is left alone */
enum {FSC_OFF,FSC_CHECK,FSC_SKIP};
enum {FSC_OK,FSC_FAULT_FRAME,FSC_FAULT_CHAIN,FSC_FAULT_COUNTER,FSC_FAULT_VERDICT,FSC_FAULT_POSITION,FSC_FAULTS};
static const char *const fsc_fault_names[FSC_FAULTS]={"none","frame","chain","counter","verdict","position"};
typedef float (*fsc_native_fn)(void *region,float *point);
enum {FSC_WHY_OTHER,FSC_WHY_FIELD,FSC_WHY_FULL,FSC_WHYS};
typedef struct {
    double a[3],d[3],dd,r2,reach;   /* the capsule in its group's space: a, b - a, |b - a|^2, (radius with its margin)^2, that radius */
    uint32_t lo[3],hi[3];  /* per draw: the u32 values outside which the candidate is certainly outside this capsule */
    unsigned group;
} fsc_shape_t;
typedef struct {
    double m[3][3],b[3];   /* a position p of the region (X4's argument to the density) in this group's space: m p + b */
    double scale,size,extent,eps;
    double col[3][3];      /* the group-space move of one unit of draw 1, 2, 3 */
    double base[3];        /* the group-space position of draws 0, 0, 0 (from the anchor) */
    double w[3][3],wn[3];int boxed;   /* draw k of a group-space point x is w[k] . (x - base); |w[k]| */
} fsc_group_t;
typedef struct {
    volatile LONG owner;   /* the thread this belongs to: only that thread reads and writes the rest (the status reads its counters) */
    unsigned char *body;const unsigned char *region,*field;uint32_t count;unsigned char frame[0x90],origin[16],ext_z[4];int have;   /* the fill this is of */
    int usable,prefilter,gridded;unsigned shapes,groups,room;fsc_shape_t *shape;fsc_group_t group[FSC_GROUPS];uint32_t lo0[FSC_EXACT],hi0[FSC_EXACT];
    double step[3][3],eps;   /* the position's move per unit of draw 1, 2, 3; the position's margin */
    uint64_t slab,grid[FSC_GRID][FSC_GRID];   /* many capsules: [draw 1's cell][draw 2's cell] bit draw 3's cell = a capsule may reach it; slab: draw 1's cells with any */
    uint32_t counter;uint64_t state;           /* the candidate X4 was last seen at, or the one handed back */
    int anchored;uint32_t audited;double f0[3],point0[3],worst;   /* the anchor (the fill's first rejected candidate): its draws and X4's position for it */
    int predicted;uint32_t stop;uint64_t stop_state;        /* the scan from the last rejected candidate: where it stopped, the chain state before that one */
    uint64_t calls,small,idle,rejected,scans,skipped,handed,longest,checked,would_skip,position_ppm,grid_checked,grid_would_skip;
    int fine;uint64_t fine_checked,fine_would_skip;   /* this fill's grid was marked row by row; candidates compared on such grids */
    unsigned why;uint64_t idle_by[FSC_WHYS],idle_out[FSC_WHYS];   /* why this fill has no skip; its candidates by that reason, and those of them X4 sent on */
} fsc_ctx_t;
static int fsc_mode;static volatile LONG fsc_fault;
static fsc_ctx_t fsc_ctxs[FSC_CTXS];
static fsc_native_fn fsc_native_test;
static volatile LONG64 fsc_full_whole,fsc_full_numbers,fsc_fines,fsc_fine_boxed,fsc_fine_marked;
static volatile LONG64 fsc_built,fsc_grids,fsc_no_class,fsc_no_negative,fsc_no_geometry,fsc_no_field,fsc_no_many,fsc_no_full,
    fsc_bad_verdict,fsc_bad_chain,fsc_bad_counter,fsc_bad_frame,fsc_bad_position,fsc_contended,fsc_fault_index,fsc_fault_count;

static inline uint64_t fsc_step(uint64_t s) {s=s*FSC_A+FSC_C;return (s>>30)|(s<<34);}
static inline float fsc_f(const unsigned char *at) {float v;memcpy(&v,at,4);return v;}
/* The first function of each kind that made a fill's class unknown (its 9.00 RVA; 1: no object): a
 * boundary's "contains", a boundary's shape test, a tube's group test, a piece's shape test; a refused field's offset
 * function and its "near the arrival" one. For the status row. */
enum {FSC_ODD_CONTAINS,FSC_ODD_SHAPE,FSC_ODD_GROUP,FSC_ODD_PIECE,FSC_ODD_OFFSET,FSC_ODD_NEAR,FSC_ODDS};
static volatile LONG fsc_odd[FSC_ODDS];
static void fsc_odd_note(unsigned kind,const void *function) {
    InterlockedCompareExchange(&fsc_odd[kind],function?(LONG)X4R(function):1,0);
}
static void fsc_reset(void) {
    fsc_mode=FSC_OFF;fsc_fault=0;
    for(unsigned i=0;i<FSC_ODDS;i++) fsc_odd[i]=0;
    for(unsigned i=0;i<FSC_CTXS;i++) if(fsc_ctxs[i].shape) HeapFree(GetProcessHeap(),0,fsc_ctxs[i].shape);
    memset(fsc_ctxs,0,sizeof(fsc_ctxs));
    fsc_full_whole=fsc_full_numbers=fsc_fines=fsc_fine_boxed=fsc_fine_marked=0;
    fsc_built=fsc_grids=fsc_no_class=fsc_no_negative=fsc_no_geometry=fsc_no_field=fsc_no_many=fsc_no_full=0;
    fsc_bad_verdict=fsc_bad_chain=fsc_bad_counter=fsc_bad_frame=fsc_bad_position=0;
    fsc_contended=fsc_fault_index=fsc_fault_count=0;
}
/* A counter over every thread's context. */
#define FSC_SUM(member) fsc_sum(__builtin_offsetof(fsc_ctx_t,member),0)
#define FSC_MAX(member) fsc_sum(__builtin_offsetof(fsc_ctx_t,member),1)
static uint64_t fsc_sum(size_t at,int highest) {
    uint64_t total=0;
    for(unsigned i=0;i<FSC_CTXS;i++) {const uint64_t v=*(const volatile uint64_t *)((const unsigned char *)&fsc_ctxs[i]+at);total=highest?(v>total?v:total):total+v;}
    return total;
}
/* A difference: counted, and the skip is off for the rest of the session (the first one names the fault). */
static void fsc_fail(int why,volatile LONG64 *counter,uint32_t index,uint32_t count) {
    InterlockedIncrement64(counter);
    if(!InterlockedCompareExchange(&fsc_fault,why,0)) {fsc_fault_index=index;fsc_fault_count=count;}
}
/* A shape X4 asks through slot 1 of its vtable: a capsule (0x971440: within r of the axis a..b and with its foot on
 * a..b, so the capsule around the segment holds X4's volume) or a sphere (a = b). 0: another shape. */
static int fsc_shape_read(const unsigned char *shape,double *a,double *b,double *r) {
    void *const test=(*(void *const *const *)shape)[1];
    if(test==(void *)X4P(RCF_SPHERE_TEST)) {
        for(unsigned i=0;i<3;i++) a[i]=b[i]=fsc_f(shape+8+i*4u);
        *r=fsc_f(shape+0x18);return 1;
    }
    if(test!=(void *)X4P(RCF_CAPSULE_TEST)) return 0;
    for(unsigned i=0;i<3;i++) {a[i]=fsc_f(shape+8+i*4u);b[i]=fsc_f(shape+0x18+i*4u);}
    *r=fsc_f(shape+0x28);return 1;
}
/* A boundary's kind by its "contains" (slot 6): one shape of ours at +8 (0x5be660 asks it and nothing else), a box (a
 * test without state that the gate has no bound for), a spline tube (0x972880: its box at +0x128 first, then the
 * group of capsules at +0x70 by 0x96e800; the gate reads the group alone: outside every capsule is outside the tube
 * whatever the box says), or another class. */
#define FSC_TUBE_GROUP 0x70u
enum {FSC_B_OTHER,FSC_B_SHAPE,FSC_B_BOX,FSC_B_TUBE};
static int fsc_boundary(const unsigned char *boundary) {
    void *const *const vt=*(void *const *const *)boundary;
    if(vt[6]==(void *)X4P(RCF_TUBE_CONTAINS)) return (*(void *const *const *)(boundary+FSC_TUBE_GROUP))[1]==(void *)X4P(RCF_GROUP_TEST)?FSC_B_TUBE:FSC_B_OTHER;
    if(vt[6]!=(void *)X4P(RCF_SHAPE_CONTAINS)) return FSC_B_OTHER;
    void *const test=(*(void *const *const *)(boundary+8))[1];
    return test==(void *)X4P(RCF_BOX_TEST)?FSC_B_BOX:test==(void *)X4P(RCF_SPHERE_TEST) || test==(void *)X4P(RCF_CAPSULE_TEST)?FSC_B_SHAPE:FSC_B_OTHER;
}
static double fsc_abs3(const double *v) {
    double m=0;
    for(unsigned i=0;i<3;i++) {const double x=fabs(v[i]);if(!(x<=m)) m=x;}   /* a NaN stays */
    return m;
}
/* Room for a fill's capsules (kept by the thread's context; what it held is not needed again). */
static int fsc_room(fsc_ctx_t *c,size_t shapes) {
    if(shapes<=c->room) return 1;
    size_t room=c->room?c->room:256u;
    while(room<shapes) room*=2u;
    fsc_shape_t *const fresh=(fsc_shape_t *)HeapAlloc(GetProcessHeap(),0,room*sizeof(*fresh));
    if(!fresh) return 0;
    if(c->shape) HeapFree(GetProcessHeap(),0,c->shape);
    c->shape=fresh;c->room=(unsigned)room;return 1;
}
/* One capsule into the fill's list. 0: not a shape of ours, or not a number. */
static int fsc_take(fsc_ctx_t *c,size_t at,const unsigned char *shape,unsigned group) {
    fsc_shape_t *const h=&c->shape[at];double a[3],b[3],r;
    if(!fsc_shape_read(shape,a,b,&r)) return 0;
    if(!(r>=0) || !(r<1e30) || !(fsc_abs3(a)<1e30) || !(fsc_abs3(b)<1e30)) return -1;
    h->dd=0;
    for(unsigned i=0;i<3;i++) {h->a[i]=a[i];h->d[i]=b[i]-a[i];h->dd+=h->d[i]*h->d[i];}
    h->reach=r;h->group=group;
    fsc_group_t *const g=&c->group[group];const double extent=fsc_abs3(a)+fsc_abs3(b)+r;
    if(extent>g->extent) g->extent=extent;
    return 1;
}
/* The fill's geometry from X4's frame and region. 0: no skip for this fill (counted by reason). */
static int fsc_build(fsc_ctx_t *c,const unsigned char *body,const unsigned char *region,const unsigned char *field,const float *point) {
    c->usable=0;c->shapes=0;c->groups=0;c->gridded=0;c->anchored=0;c->audited=0;c->predicted=0;c->prefilter=1;c->worst=0;
    /* The field's two calls per candidate: its offset (slot 20: the address of a vector of the field, or of the
     * shared zero; the object fields', the fog's and the cloud's own, each "lea rax, [rcx + its place]; ret") and
     * "leaves candidates near the arrival out" (slot 27). The offset's value is not read: every position follows from
     * the anchor's, and X4's position at every candidate it evaluates is compared with that. */
    void *const *const fvt=*(void *const *const *)field;
    const int close=fvt[27]==(void *)X4P(RCF_FIELD_TRUE);
    c->why=FSC_WHY_OTHER;
    if((fvt[20]!=(void *)X4P(RCF_FIELD_OFFSET_OWN) && fvt[20]!=(void *)X4P(RCF_FIELD_OFFSET_NONE) && fvt[20]!=(void *)X4P(RCF_FIELD_OFFSET_FOG) &&
        fvt[20]!=(void *)X4P(RCF_FIELD_OFFSET_CLOUD)) || (!close && fvt[27]!=(void *)X4P(RCF_FIELD_FALSE))) {
        fsc_odd_note(FSC_ODD_OFFSET,fvt[20]);fsc_odd_note(FSC_ODD_NEAR,fvt[27]);
        c->why=FSC_WHY_FIELD;InterlockedIncrement64(&fsc_no_field);return 0;
    }
    c->prefilter=close && body[FSC_F_ARRIVAL]!=0;
    const unsigned char *const falloff=*(const unsigned char *const *)(region+0x280);
    if(!falloff) return 0;   /* X4 answers 1 everywhere: nothing is rejected */
    const unsigned char *const *const in0=*(const unsigned char *const *const *)(falloff+0x28),*const *const in1=*(const unsigned char *const *const *)(falloff+0x30);
    const unsigned char *const *const out0=*(const unsigned char *const *const *)(falloff+0x40),*const *const out1=*(const unsigned char *const *const *)(falloff+0x48);
    const size_t included=in0 && in1>in0?(size_t)(in1-in0):0u,excluded=out0 && out1>out0?(size_t)(out1-out0):0u;
    if(!included) return 0;   /* X4 answers 0 (only excluding boundaries) or 1 (none at all) without a boundary of ours */
    if(included>FSC_INCLUDED) {InterlockedIncrement64(&fsc_no_many);return 0;}
    /* X4 asks the excluding boundaries first, for every candidate: only tests without state may go unasked. */
    for(size_t i=0;i<excluded;i++) if(!out0[i] || fsc_boundary(out0[i])!=FSC_B_SHAPE) {InterlockedIncrement64(&fsc_no_negative);return 0;}
    /* The including boundaries: a shape each, or a tube's capsules (a tube without capsules contains nothing). */
    size_t shapes=0;unsigned groups=1;
    for(size_t i=0;i<included;i++) {
        const int kind=in0[i]?fsc_boundary(in0[i]):FSC_B_OTHER;
        if(kind==FSC_B_SHAPE) ++shapes;
        else if(kind==FSC_B_TUBE) {
            const unsigned char *const *const s0=*(const unsigned char *const *const *)(in0[i]+FSC_TUBE_GROUP+8),*const *const s1=*(const unsigned char *const *const *)(in0[i]+FSC_TUBE_GROUP+0x10);
            if(s0 && s1>s0) {shapes+=(size_t)(s1-s0);++groups;}
        } else {
            if(!in0[i]) fsc_odd_note(FSC_ODD_CONTAINS,NULL);
            else {
                void *const *const vt=*(void *const *const *)in0[i];
                if(vt[6]==(void *)X4P(RCF_TUBE_CONTAINS)) fsc_odd_note(FSC_ODD_GROUP,(*(void *const *const *)(in0[i]+FSC_TUBE_GROUP))[1]);
                else if(vt[6]==(void *)X4P(RCF_SHAPE_CONTAINS)) fsc_odd_note(FSC_ODD_SHAPE,(*(void *const *const *)(in0[i]+8))[1]);
                else fsc_odd_note(FSC_ODD_CONTAINS,vt[6]);
            }
            InterlockedIncrement64(&fsc_no_class);return 0;
        }
        if(shapes>FSC_SHAPES_MAX || groups>FSC_GROUPS) {InterlockedIncrement64(&fsc_no_many);return 0;}
    }
    if(!shapes) return 0;
    if(!fsc_room(c,shapes)) {InterlockedIncrement64(&fsc_no_many);return 0;}
    /* Draw 1 moves along z, draw 2 along y, draw 3 along x (0xee91cd..0xee921d); the position is their sum with the
     * rows, plus the offset, minus the field's own offset (which the anchor carries). */
    const float ext[3]={fsc_f(body+FSC_F_EXT_Z),fsc_f(body+FSC_F_EXT_Y),fsc_f(body+FSC_F_EXT_X)};
    const unsigned row_at[3]={FSC_F_ROWS+0x30u,FSC_F_ROWS+0x20u,FSC_F_ROWS+0x10u},origin_at[3]={FSC_F_ORIGIN+8u,FSC_F_ORIGIN+4u,FSC_F_ORIGIN};
    double offset[3],p[3],size=0;
    for(unsigned i=0;i<3;i++) {offset[i]=fsc_f(body+FSC_F_ROWS+i*4u);p[i]=point[i];}
    size+=fsc_abs3(offset)+2.0*fsc_abs3(p);
    for(unsigned k=0;k<3;k++) {
        double row[3];
        for(unsigned i=0;i<3;i++) row[i]=fsc_f(body+row_at[k]+i*4u);
        const double reach=fabs((double)ext[k])+fabs((double)fsc_f(body+origin_at[k]));
        for(unsigned i=0;i<3;i++) c->step[k][i]=(double)ext[k]*row[i];
        size+=3.0*reach*fsc_abs3(row);
        if(!(fabs((double)ext[k])>0)) {InterlockedIncrement64(&fsc_no_geometry);return 0;}
    }
    /* The region's own space (0x96e910): rot (p - move). */
    double rot[3][3],move[3],moved[3],scale=1.0;
    for(unsigned i=0;i<3;i++) {
        move[i]=fsc_f(falloff+0x60+i*4u);
        for(unsigned j=0;j<3;j++) {rot[i][j]=fsc_f(falloff+0x70+i*0x10u+j*4u);if(!(fabs(rot[i][j])<=scale)) scale=fabs(rot[i][j]);}
    }
    for(unsigned i=0;i<3;i++) moved[i]=rot[i][0]*move[0]+rot[i][1]*move[1]+rot[i][2]*move[2];
    size+=fsc_abs3(move);
    if(!(size<1e30) || !(scale<1e6)) {InterlockedIncrement64(&fsc_no_geometry);return 0;}   /* a NaN or an infinity somewhere */
    /* Group 0: the region's own shapes, in the region's space. A tube's capsules: in the tube's space (0x96e800:
     * rows at +0x50, offset at +0x40 of the group), applied to the region's. */
    fsc_group_t *const own=&c->group[0];
    for(unsigned i=0;i<3;i++) {own->b[i]=-moved[i];for(unsigned j=0;j<3;j++) own->m[i][j]=rot[i][j];}
    own->scale=scale;own->size=0;own->extent=0;
    size_t at=0;unsigned next=1;
    for(size_t i=0;i<included;i++) {
        if(fsc_boundary(in0[i])==FSC_B_SHAPE) {
            const int got=fsc_take(c,at,in0[i]+8,0);
            if(got!=1) {InterlockedIncrement64(got?&fsc_no_geometry:&fsc_no_class);return 0;}
            ++at;continue;
        }
        const unsigned char *const group=in0[i]+FSC_TUBE_GROUP;
        const unsigned char *const *const s0=*(const unsigned char *const *const *)(group+8),*const *const s1=*(const unsigned char *const *const *)(group+0x10);
        if(!s0 || s1<=s0) continue;
        fsc_group_t *const g=&c->group[next];
        double turn[3][3],shift[3],most=1.0;
        for(unsigned x=0;x<3;x++) {
            shift[x]=fsc_f(group+0x40+x*4u);
            for(unsigned j=0;j<3;j++) {turn[x][j]=fsc_f(group+0x50+x*0x10u+j*4u);if(!(fabs(turn[x][j])<=most)) most=fabs(turn[x][j]);}
        }
        for(unsigned x=0;x<3;x++) {
            g->b[x]=-(turn[x][0]*(moved[0]+shift[0])+turn[x][1]*(moved[1]+shift[1])+turn[x][2]*(moved[2]+shift[2]));
            for(unsigned j=0;j<3;j++) g->m[x][j]=turn[x][0]*rot[0][j]+turn[x][1]*rot[1][j]+turn[x][2]*rot[2][j];
        }
        g->scale=scale*most;g->size=fsc_abs3(shift);g->extent=0;
        if(!(g->size<1e30) || !(g->scale<1e6)) {InterlockedIncrement64(&fsc_no_geometry);return 0;}
        for(const unsigned char *const *e=s0;e<s1;e++) {
            const int got=*e?fsc_take(c,at,*e+8,next):0;
            if(!got) fsc_odd_note(FSC_ODD_PIECE,*e?(*(void *const *const *)(*e+8))[1]:NULL);
            if(got!=1) {InterlockedIncrement64(got?&fsc_no_geometry:&fsc_no_class);return 0;}
            ++at;
        }
        ++next;
    }
    /* X4's float error on a position of this size is below 2e-6 of it (ten operations of 6e-8 each on three terms); the
     * gate's position hangs on X4's for the anchor, so twice that; a tube's own space is one more such step. The
     * capsule test's rsqrt and rcp (or their exact recipes) add below 1e-3 of the radius. */
    double extent=0;
    for(unsigned n=0;n<next;n++) {
        fsc_group_t *const g=&c->group[n];
        if(g->extent>extent) extent=g->extent;
        g->eps=3e-5*(size+g->size+g->extent)*g->scale*(n?2.0:1.0)+0.01;
        if(!(g->eps<1e30)) {InterlockedIncrement64(&fsc_no_geometry);return 0;}
        for(unsigned k=0;k<3;k++) for(unsigned i=0;i<3;i++)
            g->col[k][i]=g->m[i][0]*c->step[k][0]+g->m[i][1]*c->step[k][1]+g->m[i][2]*c->step[k][2];
        /* The inverse of the draws' matrix (its columns are col[0..2]): row k is col[k+1] x col[k+2] over the determinant. */
        const double (*const m)[3]=g->col;
        const double c0[3]={m[1][1]*m[2][2]-m[1][2]*m[2][1],m[1][2]*m[2][0]-m[1][0]*m[2][2],m[1][0]*m[2][1]-m[1][1]*m[2][0]};
        const double c1[3]={m[2][1]*m[0][2]-m[2][2]*m[0][1],m[2][2]*m[0][0]-m[2][0]*m[0][2],m[2][0]*m[0][1]-m[2][1]*m[0][0]};
        const double c2[3]={m[0][1]*m[1][2]-m[0][2]*m[1][1],m[0][2]*m[1][0]-m[0][0]*m[1][2],m[0][0]*m[1][1]-m[0][1]*m[1][0]};
        const double det=m[0][0]*c0[0]+m[0][1]*c0[1]+m[0][2]*c0[2];
        const double n0=sqrt(m[0][0]*m[0][0]+m[0][1]*m[0][1]+m[0][2]*m[0][2]),n1=sqrt(m[1][0]*m[1][0]+m[1][1]*m[1][1]+m[1][2]*m[1][2]),
            n2=sqrt(m[2][0]*m[2][0]+m[2][1]*m[2][1]+m[2][2]*m[2][2]);
        g->boxed=0;
        if(!(n0*n1*n2>0) || !(fabs(det)>1e-6*n0*n1*n2)) continue;   /* a sheared or flat cell: the capsule test alone */
        const double *const inv[3]={c0,c1,c2};
        for(unsigned k=0;k<3;k++) {
            double norm=0;
            for(unsigned i=0;i<3;i++) {g->w[k][i]=inv[k][i]/det;norm+=g->w[k][i]*g->w[k][i];}
            g->wn[k]=sqrt(norm);
        }
        g->boxed=1;
    }
    c->eps=3e-5*(size+extent)*scale+0.01;
    for(size_t s=0;s<at;s++) {
        fsc_shape_t *const h=&c->shape[s];
        const double radius=h->reach*1.003+c->group[h->group].eps;
        h->reach=radius;h->r2=radius*radius;
        for(unsigned k=0;k<3;k++) {h->lo[k]=0;h->hi[k]=0xffffffffu;}
    }
    c->shapes=(unsigned)at;c->groups=next;c->usable=1;InterlockedIncrement64(&fsc_built);
    return 1;
}
/* An interval of a draw (in draw units, 0..2) as u32 values, with slack for the draw's float rounding and the bound's
 * own. 0: it does not reach the cell. */
static int fsc_span(double lo,double hi,uint32_t *first,uint32_t *last) {
    const double ulo=floor((lo-(fabs(lo)+2.0)*2.5e-7)*2147483648.0)-2.0,uhi=ceil((hi+(fabs(hi)+2.0)*2.5e-7)*2147483648.0)+2.0;
    *first=0;*last=0xffffffffu;
    if(!(ulo==ulo) || !(uhi==uhi)) return 1;   /* not a number: the whole range */
    if(ulo>4294967295.0 || uhi<0) {*first=1u;*last=0u;return 0;}
    *first=ulo<=0?0u:(uint32_t)ulo;*last=uhi>=4294967295.0?0xffffffffu:(uint32_t)uhi;
    return 1;
}
/* The grid cells a box of draws may touch, marked. 0: the box is the whole grid (nothing left to tell apart). */
static int fsc_mark(fsc_ctx_t *c,const uint32_t *lo,const uint32_t *hi,unsigned *marks) {
    const unsigned shift=32u-FSC_GRID_BITS,last=FSC_GRID-1u;
    const unsigned z0=lo[0]>>shift,z1=hi[0]>>shift,y0=lo[1]>>shift,y1=hi[1]>>shift,x0=lo[2]>>shift,x1=hi[2]>>shift;
    const uint64_t row=(x1>=63u?~0ull:(1ull<<(x1+1u))-1ull)&~((1ull<<x0)-1ull);
    if(!z0 && z1==last && !y0 && y1==last && row==~0ull) return 0;
    for(unsigned z=z0;z<=z1;z++) {
        c->slab|=1ull<<z;
        for(unsigned y=y0;y<=y1;y++) c->grid[z][y]|=row;
    }
    *marks+=(z1-z0+1u)*(y1-y0+1u);
    return 1;
}
/* One capsule against the rows of the grid it may reach (draw 1's cells z0..z1, draw 2's cells y0..y1), marked. A row
 * is a line of draw 3 through the middle of its cell of draws 1 and 2; a candidate of that row lies within the row's
 * half width of the line. So it can only be in the capsule where the line is within the capsule's radius plus that
 * half width of the capsule's axis: the stretch of the endless axis's tube (a quadratic in draw 3), held to the
 * segment's ends moved out by the half width and the position's margin. X4's capsule (0x971440) is flat at its ends:
 * a point whose foot on the axis is before a or past b is outside it (t < 0, t > 1.0), whatever its distance. All in
 * the capsule's own space, in doubles. */
static void fsc_rows(fsc_ctx_t *c,const fsc_shape_t *h,const fsc_group_t *g,unsigned z0,unsigned z1,unsigned y0,unsigned y1) {
    const unsigned shift=32u-FSC_GRID_BITS;
    const double cell=2.0/FSC_GRID,*const e=g->col[2];
    double n0=0,n1=0,ee=0,ed=0;
    for(unsigned i=0;i<3;i++) {n0+=g->col[0][i]*g->col[0][i];n1+=g->col[1][i]*g->col[1][i];ee+=e[i]*e[i];ed+=e[i]*h->d[i];}
    const double half=(0.5*cell+1e-6)*(sqrt(n0)+sqrt(n1)),wide=(h->reach+half)*(1.0+1e-9),wide2=wide*wide;
    const int line=h->dd>0;
    const double a2=line?ee-ed*ed/h->dd:ee,along=line?(half+2.0*g->eps)*(1.0+1e-9)/sqrt(h->dd):0;
    for(unsigned z=z0;z<=z1;z++) for(unsigned y=y0;y<=y1;y++) {
        const double f1=((double)z+0.5)*cell,f2=((double)y+0.5)*cell;
        double qe=0,qd=0,qq=0,lo=0,hi=2.0;
        for(unsigned i=0;i<3;i++) {
            const double q=g->base[i]+f1*g->col[0][i]+f2*g->col[1][i]-h->a[i];
            qe+=q*e[i];qd+=q*h->d[i];qq+=q*q;
        }
        /* Within "wide" of the endless axis: a2 x^2 + 2 b x + cc <= 0. A row along the axis: all of it or none. */
        const double b=line?qe-qd*ed/h->dd:qe,cc=(line?qq-qd*qd/h->dd:qq)-wide2;
        if(a2>1e-12*ee) {
            const double disc=b*b-a2*cc+1e-9*(b*b+fabs(a2*cc));
            if(disc<0) continue;
            if(disc==disc) {const double root=sqrt(disc);lo=(-b-root)/a2;hi=(-b+root)/a2;}   /* not a number: the whole row */
        } else if(cc>0) continue;
        /* Between the segment's ends, each moved out: t = (qd + x ed) / dd within -along .. 1 + along. */
        if(line) {
            if(fabs(ed)>1e-12*h->dd) {
                const double x0=(-along*h->dd-qd)/ed,x1=((1.0+along)*h->dd-qd)/ed;
                if((x0<x1?x0:x1)>lo) lo=x0<x1?x0:x1;
                if((x0<x1?x1:x0)<hi) hi=x0<x1?x1:x0;
            } else {const double t=qd/h->dd;if(t<-along || t>1.0+along) continue;}
        }
        uint32_t first,last;
        if(lo>hi || !fsc_span(lo,hi,&first,&last)) continue;
        const unsigned x0=first>>shift,x1=last>>shift;
        c->grid[z][y]|=(x1>=63u?~0ull:(1ull<<(x1+1u))-1ull)&~((1ull<<x0)-1ull);
        c->slab|=1ull<<z;
    }
}
/* The anchor: a candidate with X4's position for it. Every other candidate's position is this one plus the moves of
 * its draws' differences. The per-draw intervals of each capsule follow (the capsule's extent along each draw): for a
 * few capsules they are the first test of each candidate. Many capsules (a tube) are marked in a grid of FSC_GRID^3
 * cells over the draws instead: a candidate in a grid cell that no capsule's mark reaches is certainly outside.
 *   - A small fill: each capsule cut into pieces of about a grid cell (or half its radius) along its axis where that
 *     runs through the cell, each piece's box of draws marked (cheap; loose for capsules that are wide for the cell).
 *   - A fill of FSC_FINE_MIN candidates or more, or one whose boxes cover everything or are too many: row by row
 *     (fsc_rows), exact up to a row's width. Its work is held to a share of what X4 spends on the fill; capsules past
 *     that are marked by their whole box.
 * A grid marked all over leaves nothing to tell apart: no skip for that fill. */
static void fsc_full(fsc_ctx_t *c,volatile LONG64 *why) {
    c->usable=0;c->why=FSC_WHY_FULL;InterlockedIncrement64(&fsc_no_full);InterlockedIncrement64(why);
}
static void fsc_anchor(fsc_ctx_t *c,const float *point,uint64_t state) {
    const unsigned shift=32u-FSC_GRID_BITS;
    uint64_t l=state;
    for(unsigned k=0;k<3;k++) {l=fsc_step(l);c->f0[k]=(double)(uint32_t)l*(1.0/2147483648.0);}
    for(unsigned i=0;i<3;i++) c->point0[i]=point[i];
    for(unsigned n=0;n<c->groups;n++) {
        fsc_group_t *const g=&c->group[n];
        for(unsigned i=0;i<3;i++)
            g->base[i]=g->m[i][0]*c->point0[0]+g->m[i][1]*c->point0[1]+g->m[i][2]*c->point0[2]+g->b[i]-c->f0[0]*g->col[0][i]-c->f0[1]*g->col[1][i]-c->f0[2]*g->col[2][i];
    }
    const int grid=c->shapes>FSC_EXACT;int fine=grid && c->count>=FSC_FINE_MIN;unsigned marks=0;
    if(grid) {memset(c->grid,0,sizeof(c->grid));c->slab=0;}
    c->anchored=1;c->fine=0;
    for(unsigned s=0;s<c->shapes;s++) {
        fsc_shape_t *const h=&c->shape[s];const fsc_group_t *const g=&c->group[h->group];
        double va[3]={0,0,0},vb[3]={0,0,0},reach[3]={0,0,0};int reaches=1,numbers=g->boxed;
        for(unsigned k=0;k<3;k++) {
            h->lo[k]=0;h->hi[k]=0xffffffffu;
            if(!g->boxed) continue;
            for(unsigned i=0;i<3;i++) {va[k]+=g->w[k][i]*(h->a[i]-g->base[i]);vb[k]+=g->w[k][i]*(h->a[i]+h->d[i]-g->base[i]);}
            reach[k]=h->reach*g->wn[k];
            if(!(fabs(va[k])<1e30) || !(fabs(vb[k])<1e30) || !(reach[k]<1e30)) {numbers=0;continue;}
            reaches&=fsc_span((va[k]<vb[k]?va[k]:vb[k])-reach[k],(va[k]<vb[k]?vb[k]:va[k])+reach[k],&h->lo[k],&h->hi[k]);
        }
        if(!grid) {c->lo0[s]=h->lo[0];c->hi0[s]=h->hi[0];continue;}
        if(!numbers) {fsc_full(c,&fsc_full_numbers);return;}   /* no bound for this capsule */
        if(!reaches || fine) continue;
        /* The part of the axis that runs through the cell (each draw within 0..2 and the capsule's reach). */
        double t0=0,t1=1,longest=0,wide=0;int out=0;
        for(unsigned k=0;k<3;k++) {
            const double lo=-reach[k]-1e-3,hi=2.0+reach[k]+1e-3,dk=vb[k]-va[k];
            if(reach[k]>wide) wide=reach[k];
            if(fabs(dk)<1e-12) {out|=va[k]<lo || va[k]>hi;continue;}
            const double x=(lo-va[k])/dk,y=(hi-va[k])/dk;
            if((x<y?x:y)>t0) t0=x<y?x:y;
            if((x<y?y:x)<t1) t1=x<y?y:x;
        }
        if(out || t0>t1) continue;
        for(unsigned k=0;k<3;k++) {const double e=fabs(vb[k]-va[k])*(t1-t0);if(e>longest) longest=e;}
        const double piece=wide*0.5>2.0/FSC_GRID?wide*0.5:2.0/FSC_GRID;
        const unsigned parts=longest/piece<255.0?(unsigned)(longest/piece)+1u:256u;
        for(unsigned i=0;i<parts && !fine;i++) {
            const double ta=t0+(t1-t0)*(double)i/(double)parts,tb=t0+(t1-t0)*(double)(i+1u)/(double)parts;
            uint32_t lo[3],hi[3];int in=1;
            for(unsigned k=0;k<3;k++) {
                const double p=va[k]+(vb[k]-va[k])*ta,q=va[k]+(vb[k]-va[k])*tb;
                in&=fsc_span((p<q?p:q)-reach[k],(p<q?q:p)+reach[k],&lo[k],&hi[k]);
            }
            if(!in) continue;
            if(!fsc_mark(c,lo,hi,&marks) || marks>FSC_MARKS) fine=1;   /* the boxes say nothing: row by row, from the start */
        }
    }
    if(!grid) return;
    if(fine) {
        /* Every capsule's draws are known by now (lo, hi; lo above hi: it does not reach the cell). */
        const uint64_t budget=65536ull+(uint64_t)c->count*c->shapes/16u;uint64_t rows=0,marked=0;
        memset(c->grid,0,sizeof(c->grid));c->slab=0;
        for(unsigned s=0;s<c->shapes;s++) {
            const fsc_shape_t *const h=&c->shape[s];
            if(h->lo[0]>h->hi[0] || h->lo[1]>h->hi[1] || h->lo[2]>h->hi[2]) continue;
            const unsigned z0=h->lo[0]>>shift,z1=h->hi[0]>>shift,y0=h->lo[1]>>shift,y1=h->hi[1]>>shift;
            const uint64_t own=(uint64_t)(z1-z0+1u)*(y1-y0+1u);
            if(rows+own<=budget) {rows+=own;fsc_rows(c,h,&c->group[h->group],z0,z1,y0,y1);continue;}
            const unsigned x0=h->lo[2]>>shift,x1=h->hi[2]>>shift;
            const uint64_t row=(x1>=63u?~0ull:(1ull<<(x1+1u))-1ull)&~((1ull<<x0)-1ull);
            for(unsigned z=z0;z<=z1;z++) {c->slab|=1ull<<z;for(unsigned y=y0;y<=y1;y++) c->grid[z][y]|=row;}
            InterlockedIncrement64(&fsc_fine_boxed);
        }
        for(unsigned z=0;z<FSC_GRID;z++) for(unsigned y=0;y<FSC_GRID;y++) marked+=(uint64_t)__builtin_popcountll(c->grid[z][y]);
        if(marked==(uint64_t)FSC_GRID*FSC_GRID*FSC_GRID) {fsc_full(c,&fsc_full_whole);return;}
        c->fine=1;InterlockedIncrement64(&fsc_fines);InterlockedExchangeAdd64(&fsc_fine_marked,(LONG64)(marked*1000ull/((uint64_t)FSC_GRID*FSC_GRID*FSC_GRID)));
    }
    c->gridded=1;InterlockedIncrement64(&fsc_grids);
}
/* Certainly outside every capsule: by the grid for many capsules; for a few, the draws' intervals first, then the
 * distance to the capsule's axis. */
static inline int fsc_outside(const fsc_ctx_t *c,uint32_t u1,uint32_t u2,uint32_t u3) {
    if(c->gridded) return !((c->grid[u1>>(32u-FSC_GRID_BITS)][u2>>(32u-FSC_GRID_BITS)]>>(u3>>(32u-FSC_GRID_BITS)))&1u);
    for(unsigned s=0;s<c->shapes;s++) {
        const fsc_shape_t *const h=&c->shape[s];const fsc_group_t *const g=&c->group[h->group];
        if(u1<h->lo[0] || u1>h->hi[0] || u2<h->lo[1] || u2>h->hi[1] || u3<h->lo[2] || u3>h->hi[2]) continue;
        const double f1=(double)u1*(1.0/2147483648.0),f2=(double)u2*(1.0/2147483648.0),f3=(double)u3*(1.0/2147483648.0);
        double v[3],vd=0,vv=0;
        for(unsigned i=0;i<3;i++) {
            v[i]=g->base[i]+f1*g->col[0][i]+f2*g->col[1][i]+f3*g->col[2][i]-h->a[i];
            vd+=v[i]*h->d[i];vv+=v[i]*v[i];
        }
        /* The nearest point of the segment a..b: at t = v.d / d.d held to 0..1. */
        double dist2=vv;
        if(h->dd>0 && vd>0) dist2=vd>=h->dd?vv-2.0*vd+h->dd:vv-vd*vd/h->dd;
        if(!(dist2>h->r2)) return 0;   /* in reach of this capsule, or not a number */
    }
    return 1;
}
/* From candidate k with chain state *state: the first later candidate that is not certainly outside (or count). On
 * return *state is the chain state of the candidate before it, as X4's loop holds it there. */
static uint32_t fsc_scan(const fsc_ctx_t *c,uint32_t k,uint32_t count,uint64_t *state) {
    uint64_t s=*state;uint32_t j=k+1u;
    if(c->gridded) {
        const unsigned shift=32u-FSC_GRID_BITS;
        for(;j<count;j++) {
            const uint64_t next=fsc_step(s),l1=fsc_step(next);
            const unsigned z=(uint32_t)l1>>shift;
            if((c->slab>>z)&1u) {
                const uint64_t l2=fsc_step(l1),l3=fsc_step(l2);
                if((c->grid[z][(uint32_t)l2>>shift]>>((uint32_t)l3>>shift))&1u) break;
            }
            s=next;
        }
        *state=s;return j;
    }
    for(;j<count;j++) {
        const uint64_t next=fsc_step(s),l1=fsc_step(next);
        const uint32_t u1=(uint32_t)l1;
        unsigned reach=0;
        for(unsigned i=0;i<c->shapes;i++) reach|=(unsigned)(u1>=c->lo0[i])&(unsigned)(u1<=c->hi0[i]);
        if(reach) {
            const uint64_t l2=fsc_step(l1),l3=fsc_step(l2);
            if(!fsc_outside(c,u1,(uint32_t)l2,(uint32_t)l3)) break;
        }
        s=next;
    }
    *state=s;return j;
}
/* This thread's context (a slot taken at its first fill and kept: no lock in the loop). NULL: more threads fill than
 * there are slots, and this one's fills run as X4 runs them. */
static fsc_ctx_t *fsc_mine(void) {
    const LONG thread=(LONG)GetCurrentThreadId();
    for(unsigned i=0;i<FSC_CTXS;i++) if(fsc_ctxs[i].owner==thread) return &fsc_ctxs[i];
    for(unsigned i=0;i<FSC_CTXS;i++) if(!fsc_ctxs[i].owner && !InterlockedCompareExchange(&fsc_ctxs[i].owner,thread,0)) return &fsc_ctxs[i];
    return NULL;
}
/* n bytes (a multiple of 4) equal, by words: the fill's key at every candidate. */
static inline int fsc_same(const unsigned char *a,const unsigned char *b,unsigned n) {
    uint64_t differ=0;unsigned i=0;
    for(;i+8u<=n;i+=8u) {uint64_t x,y;memcpy(&x,a+i,8);memcpy(&y,b+i,8);differ|=x^y;}
    if(i<n) {uint32_t x,y;memcpy(&x,a+i,4);memcpy(&y,b+i,4);differ|=x^y;}
    return !differ;
}
static void fsc_candidate(fsc_ctx_t *c,const unsigned char *region,const unsigned char *field,const float *point,unsigned char *body,float density) {
    uint32_t k,count;uint64_t s,copy,local;
    memcpy(&k,body+FSC_F_COUNTER,4);memcpy(&count,body+FSC_F_COUNT,4);
    memcpy(&s,body+FSC_F_CHAIN,8);memcpy(&copy,body+FSC_F_COPY,8);memcpy(&local,body+FSC_F_LOCAL,8);
    /* The candidate's own state is the chain state after its three draws, the copy is the chain state, the index is
     * below the count, the field is one of this region: anything else is not the loop this was written for. */
    const uint64_t l1=fsc_step(s),l2=fsc_step(l1),l3=fsc_step(l2);
    if(k>=count || copy!=s || local!=l3 || !field || *(const unsigned char *const *)(field+0x10)!=region) {
        fsc_fail(FSC_FAULT_FRAME,&fsc_bad_frame,k,count);return;
    }
    const int same=c->have && c->body==body && c->region==region && c->field==field && c->count==count && fsc_same(c->frame,body+FSC_F_ROWS,sizeof(c->frame)) &&
        fsc_same(c->origin,body+FSC_F_ORIGIN,sizeof(c->origin)) && fsc_same(c->ext_z,body+FSC_F_EXT_Z,sizeof(c->ext_z));
    if(same && k>c->counter) {
        /* X4's index and chain against the gate's own run of the chain from the candidate last seen (or handed back).
         * Without the arrival's exclusion every candidate comes here, so the index is the next one. */
        if(!c->prefilter && k!=c->counter+1u) {fsc_fail(FSC_FAULT_COUNTER,&fsc_bad_counter,k,count);return;}
        uint64_t e=c->state;
        for(uint32_t i=c->counter;i<k;i++) e=fsc_step(e);
        if(e!=s) {fsc_fail(FSC_FAULT_CHAIN,&fsc_bad_chain,k,count);return;}
    } else {
        c->body=body;c->region=region;c->field=field;c->count=count;memcpy(c->frame,body+FSC_F_ROWS,sizeof(c->frame));
        memcpy(c->origin,body+FSC_F_ORIGIN,sizeof(c->origin));memcpy(c->ext_z,body+FSC_F_EXT_Z,sizeof(c->ext_z));c->have=1;
        fsc_build(c,body,region,field,point);
    }
    c->counter=k;c->state=s;
    if(!c->usable) return;
    const int rejected=!(fabsf(density)>=0.0001f);   /* 0xee9320: comiss |density|, 0.0001; jb next (a NaN goes on too) */
    const int skipping=fsc_mode==FSC_SKIP && c->audited>=FSC_AUDIT;
    if(c->anchored) {
        const int passed=c->predicted && k<c->stop,at_stop=c->predicted && k==c->stop;   /* a candidate the last scan went over; the one it stopped at */
        if(c->predicted && !passed) {
            /* What a hand-back at that scan's end leaves X4 with, against where X4 is: the chain from the handed state,
             * and (without the arrival's exclusion) this very candidate as the next one. */
            uint64_t e=c->stop_state;
            for(uint32_t i=c->stop-1u;i<k;i++) e=fsc_step(e);
            if(e!=s) {fsc_fail(FSC_FAULT_CHAIN,&fsc_bad_chain,k,count);return;}
            if(!c->prefilter && k!=c->stop) {fsc_fail(FSC_FAULT_COUNTER,&fsc_bad_counter,k,count);return;}
            c->predicted=0;
        }
        if(passed && !rejected) {fsc_fail(FSC_FAULT_VERDICT,&fsc_bad_verdict,k,count);return;}
        if(!skipping) {
            const uint32_t u[3]={(uint32_t)l1,(uint32_t)l2,(uint32_t)l3};double moved[3]={0,0,0},worst=0;
            /* The position the gate derives for this candidate against X4's. */
            for(unsigned i=0;i<3;i++) {
                const double f=(double)u[i]*(1.0/2147483648.0)-c->f0[i];
                for(unsigned x=0;x<3;x++) moved[x]+=f*c->step[i][x];
            }
            for(unsigned x=0;x<3;x++) {const double e=fabs(c->point0[x]+moved[x]-(double)point[x]);if(!(e<=worst)) worst=e;}
            if(!(worst<=c->worst)) {   /* the largest so far, in millionths of the margin */
                c->worst=worst;
                const uint64_t ppm=worst==worst && worst<c->eps*1000.0?(uint64_t)(worst/c->eps*1000000.0):1000000000ull;
                if(ppm>c->position_ppm) c->position_ppm=ppm;
                if(!(worst<=c->eps)) {fsc_fail(FSC_FAULT_POSITION,&fsc_bad_position,k,count);return;}
            }
            const int outside=fsc_outside(c,u[0],u[1],u[2]);
            if((outside && !rejected) || (passed && !outside) || (at_stop && outside)) {fsc_fail(FSC_FAULT_VERDICT,&fsc_bad_verdict,k,count);return;}
            ++c->checked;c->would_skip+=(unsigned)outside;
            if(c->gridded) {++c->grid_checked;c->grid_would_skip+=(unsigned)outside;}
            if(c->gridded && c->fine) {++c->fine_checked;c->fine_would_skip+=(unsigned)outside;}
            ++c->audited;
        }
    }
    if(!rejected) return;   /* X4 goes on with this candidate itself */
    ++c->rejected;
    if(!c->anchored) {fsc_anchor(c,point,s);if(!c->usable) return;}   /* a capsule over the whole cell: X4 alone from here */
    if(!c->predicted) {
        uint64_t state=s;
        c->stop=fsc_scan(c,k,count,&state);c->stop_state=state;c->predicted=1;
        ++c->scans;
    }
    if(skipping && c->stop-1u>k) {
        /* The loop's index and chain state as X4 holds them at candidate stop - 1: its tail goes on to candidate stop. */
        const uint32_t last=c->stop-1u;const uint64_t state=c->stop_state,own=fsc_step(fsc_step(fsc_step(state))),n=last-k;
        memcpy(body+FSC_F_COUNTER,&last,4);memcpy(body+FSC_F_CHAIN,&state,8);memcpy(body+FSC_F_COPY,&state,8);memcpy(body+FSC_F_LOCAL,&own,8);
        c->counter=last;c->state=state;
        c->skipped+=n;++c->handed;
        if(n>c->longest) c->longest=n;
    }
}
/* The stub of the call at 0xee92ff (sp: the stub's rsp, the return address on top; field: the loop's r13, the field
 * whose region and offset X4 has just read through it at 0xee92d7: the frame has no slot that still holds it, X4 uses
 * [rbp-0x20] for other values after loading r13 from it): X4's answer for its candidate, then the candidates after it. */
static float fsc_density(void *region,float *point,unsigned char *sp,const unsigned char *field) {
    const fsc_native_fn native=fsc_native_test?fsc_native_test:(fsc_native_fn)(void *)(X4P(RCF_REGION_DENSITY));
    const float density=native(region,point);
    if(fsc_mode==FSC_OFF || fsc_fault || !region || !point || !sp || !field) return density;
    fsc_ctx_t *const c=fsc_mine();
    if(!c) {InterlockedIncrement64(&fsc_contended);return density;}
    unsigned char *const body=sp+8;uint32_t count,k;
    memcpy(&count,body+FSC_F_COUNT,4);memcpy(&k,body+FSC_F_COUNTER,4);
    ++c->calls;
    if(count<FSC_MIN) {++c->small;return density;}
    /* A fill the scan has nothing for (no boundary of ours, another class): its further candidates cost a compare. */
    if(c->have && !c->usable && c->body==body && c->count==count && k>c->counter) {
        c->counter=k;++c->idle;++c->idle_by[c->why];c->idle_out[c->why]+=!(fabsf(density)>=0.0001f);return density;
    }
    fsc_candidate(c,region,field,point,body,density);
    return density;
}
static int fsc_status(char *out,size_t capacity) {
    const LONG fault=fsc_fault;unsigned threads=0;
    for(unsigned i=0;i<FSC_CTXS;i++) threads+=fsc_ctxs[i].owner!=0;
    const unsigned long long failures=(unsigned long long)(fsc_bad_verdict+fsc_bad_chain+fsc_bad_counter+fsc_bad_frame+fsc_bad_position);
    const int n=snprintf(out,capacity,"mode=%s fault=%s fault_at=%llu/%llu failures=%llu calls=%llu small=%llu idle=%llu rejected=%llu scans=%llu skipped=%llu "
        "handed=%llu longest=%llu built=%llu none=class:%llu,negative:%llu,geometry:%llu,field:%llu,many:%llu,full:%llu checked=%llu would_skip=%llu "
        "grid=fills:%llu,checked:%llu,would_skip:%llu "
        "bad=verdict:%llu,chain:%llu,counter:%llu,frame:%llu,position:%llu position_ppm=%llu threads=%u contended=%llu odd=contains:%lx,shape:%lx,group:%lx,piece:%lx,offset:%lx,near:%lx "
        "idle_by=field:%llu/%llu,full:%llu/%llu,other:%llu/%llu full_by=whole:%llu,numbers:%llu "
        "fine=fills:%llu,boxed:%llu,marked:%llu,checked:%llu,would_skip:%llu",
        fsc_mode==FSC_SKIP?"skip":fsc_mode==FSC_CHECK?"check":"off",fault>=0 && fault<FSC_FAULTS?fsc_fault_names[fault]:"?",
        (unsigned long long)fsc_fault_index,(unsigned long long)fsc_fault_count,failures,
        (unsigned long long)FSC_SUM(calls),(unsigned long long)FSC_SUM(small),(unsigned long long)FSC_SUM(idle),(unsigned long long)FSC_SUM(rejected),
        (unsigned long long)FSC_SUM(scans),(unsigned long long)FSC_SUM(skipped),(unsigned long long)FSC_SUM(handed),(unsigned long long)FSC_MAX(longest),
        (unsigned long long)fsc_built,(unsigned long long)fsc_no_class,(unsigned long long)fsc_no_negative,(unsigned long long)fsc_no_geometry,
        (unsigned long long)fsc_no_field,(unsigned long long)fsc_no_many,(unsigned long long)fsc_no_full,
        (unsigned long long)FSC_SUM(checked),(unsigned long long)FSC_SUM(would_skip),
        (unsigned long long)fsc_grids,(unsigned long long)FSC_SUM(grid_checked),(unsigned long long)FSC_SUM(grid_would_skip),(unsigned long long)fsc_bad_verdict,(unsigned long long)fsc_bad_chain,
        (unsigned long long)fsc_bad_counter,(unsigned long long)fsc_bad_frame,(unsigned long long)fsc_bad_position,
        (unsigned long long)FSC_MAX(position_ppm),threads,(unsigned long long)fsc_contended,
        (unsigned long)fsc_odd[FSC_ODD_CONTAINS],(unsigned long)fsc_odd[FSC_ODD_SHAPE],(unsigned long)fsc_odd[FSC_ODD_GROUP],(unsigned long)fsc_odd[FSC_ODD_PIECE],
        (unsigned long)fsc_odd[FSC_ODD_OFFSET],(unsigned long)fsc_odd[FSC_ODD_NEAR],
        (unsigned long long)FSC_SUM(idle_by[FSC_WHY_FIELD]),(unsigned long long)FSC_SUM(idle_out[FSC_WHY_FIELD]),
        (unsigned long long)FSC_SUM(idle_by[FSC_WHY_FULL]),(unsigned long long)FSC_SUM(idle_out[FSC_WHY_FULL]),
        (unsigned long long)FSC_SUM(idle_by[FSC_WHY_OTHER]),(unsigned long long)FSC_SUM(idle_out[FSC_WHY_OTHER]),
        (unsigned long long)fsc_full_whole,(unsigned long long)fsc_full_numbers,
        (unsigned long long)fsc_fines,(unsigned long long)fsc_fine_boxed,(unsigned long long)(fsc_fines?fsc_fine_marked/fsc_fines:0),
        (unsigned long long)FSC_SUM(fine_checked),(unsigned long long)FSC_SUM(fine_would_skip));
    return n>0 && (size_t)n<capacity?n:0;
}
