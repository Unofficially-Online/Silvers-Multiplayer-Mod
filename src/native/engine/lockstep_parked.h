/* A parked host draws nothing (native_gate_parked, one client's own choice; default off).
 * A PC that only hosts keeps an X4 nobody looks at. That X4 must simulate every step like the others, but its
 * pictures are for no one: this module makes FrameTick leave out the draw and the present of the steps.
 *
 * X4 9.00, FrameTick 0xfa2d70, after the step's simulation (the MoveWorker's frame) has ended:
 *   0xfa339e  cmp byte [frame+0x1e4],0 / je   the render flag (1 from the constructor 0xf9e1c3, read here only):
 *             FlushDynamicMeshUploads 0x1034530, the render list buffer's clear 0xf46e20 and the buffer flip
 *   0xfa33dc  the destroy queue and the release, always
 *   0xfa3446  cmp byte [frame+0x1e4],0
 *   0xfa344d  je 0xfa346e (74 1f)             flag 1: 0xfa23a0 (begin), 0xf9ff40(frame,1) (the draw: every render pass
 *                                             recorded and submitted), 0xfa2ba0(frame,al,0) (present, X4's frame limit)
 *   0xfa346e                                  flag 0: 0x104d460([[0x6cf2a80]+0x2520]) and 0xfa4030(frame), X4's own
 *                                             frame end without a picture
 * The flag itself must stay 1: with 0 the render list buffer the MoveWorker's slot 10 fills is never cleared and
 * grows without bound. So the first test stays as it is (uploads, clear, flip: the lists live one step as always)
 * and only the second one changes: 'je' becomes 'jmp' (74 -> EB) for a step without a picture, X4's own path.
 * Nothing of the simulation reads the draw: the gate's render-only frames already draw a different number of
 * frames on every client. The MoveWorker's render preparation (slot 10) still runs; it is the camera's work the
 * other clients do as well (its RNG and ID draws are split off, lockstep_render_rng.h).
 *
 * gate.parked(N): N = 0 no picture at all; N >= 1 one step of every N is drawn (30: one frame a second, the window
 * shows that the session lives). The byte is switched on the main thread before the step's FrameTick and is X4's
 * own again at the gate's stop. Not with the extra frames (native_gate_render_fps, native_gate_render_midstep):
 * the probe leaves them out on a parked client, and the gate stops (245, why=extra_frames) when it finds both.
 * The site lies inside the midstep module's pin of this code, so its bytes are the same on both builds at the
 * same distance from the pin's start. */
#define PARK_PIN 0xfa3384u          /* FrameTick: publish, flip, destroy queue, release, draw, present */
#define PARK_PIN_SIZE 0x105u
#define PARK_PIN_SHA "825536b77cc392d6778abbf78535dbb8802b35cbd6a94e0c8920e9241dd0a40f"
#define PARK_BRANCH 0xc9u           /* 0xfa344d - PARK_PIN */
#define PARK_STRIDE_MAX 3600u
#define PARK_STOP_REASON 245u
static int park_armed,park_pins_checked;
static unsigned park_stride;
static volatile LONG park_patched;
static volatile LONG64 park_failures;
static uint64_t park_skipped,park_drawn;
static const char *park_why="-",*park_stage="off";
static unsigned char *park_site(void) {return (unsigned char*)(X4P(PARK_PIN))+PARK_BRANCH;}
static int park_overlaps(const void *source,size_t bytes) {
    if(!InterlockedCompareExchange(&park_patched,0,0) || !image) return 0;
    const unsigned char *s=source,*p=park_site();
    return p>=s && p<s+bytes;
}
static void park_unpatch_copy(const void *source,void *copy,size_t bytes) {
    if(!park_overlaps(source,bytes)) return;
    unsigned char *c=(unsigned char*)copy+(park_site()-(const unsigned char*)source);
    if(*c==0xebu) *c=0x74u;
}
static int park_swap(unsigned char expected,unsigned char value) {
    unsigned char *p=park_site();DWORD old,ignored;
    if(!VirtualProtect(p,1,PAGE_EXECUTE_READWRITE,&old)) return 0;
    unsigned char actual=__sync_val_compare_and_swap(p,expected,value);
    VirtualProtect(p,1,old,&ignored);FlushInstructionCache(GetCurrentProcess(),p,1);
    return actual==expected;
}
static int park_fail(const char *why) {park_why=why;park_stage="failed";InterlockedIncrement64(&park_failures);return 0;}
static int park_configure(double stride,int started) {
    if(!isfinite(stride) || floor(stride)!=stride || stride<0 || stride>(double)PARK_STRIDE_MAX) return 0;
    if(started) return park_armed && park_stride==(unsigned)stride;
    park_stride=(unsigned)stride;park_armed=1;park_stage="armed";park_why="-";
    park_skipped=park_drawn=0;InterlockedExchange64(&park_failures,0);
    return 1;
}
/* Whether the step of this tick shows a picture. */
static int park_draws(unsigned stride,uint64_t tick) {return stride && tick%stride==0;}
/* Before a step's FrameTick, on the main thread: the branch for this step. extra: the gate's extra frames are on. */
static int park_step(uint64_t tick,int extra) {
    if(!park_armed) return 1;
    if(InterlockedCompareExchange64(&park_failures,0,0)) return 0;
    if(extra) return park_fail("extra_frames");
    if(!park_pins_checked) park_pins_checked=hash_ok(X4P(PARK_PIN),PARK_PIN_SIZE,PARK_PIN_SHA)?1:-1;
    if(park_pins_checked!=1) return park_fail("pins");
    const unsigned char now=*(volatile unsigned char*)park_site();
    if(park_draws(park_stride,tick)) {
        if(InterlockedCompareExchange(&park_patched,0,0)) {
            if(!park_swap(0xebu,0x74u)) return park_fail("site_lost");
            InterlockedExchange(&park_patched,0);
        } else if(now!=0x74u) return park_fail("site_foreign");
        ++park_drawn;
    } else {
        if(!InterlockedCompareExchange(&park_patched,0,0)) {
            /* The flag first: a view of the pin taken between the two shows X4's byte either way. */
            InterlockedExchange(&park_patched,1);
            if(!park_swap(0x74u,0xebu)) {InterlockedExchange(&park_patched,0);return park_fail("site_foreign");}
        } else if(now!=0xebu) return park_fail("site_lost");
        ++park_skipped;
    }
    park_stage="active";
    return 1;
}
static int park_check(void) {return !park_armed || !InterlockedCompareExchange64(&park_failures,0,0);}
/* At the gate's stop: X4's byte back (a byte somebody else changed stays), and the client draws every frame again. */
static int park_restore(void) {
    int ok=1;
    if(InterlockedCompareExchange(&park_patched,0,0)) {
        if(park_swap(0xebu,0x74u)) InterlockedExchange(&park_patched,0);
        else {ok=0;park_stage="restore_failed";}
    }
    if(ok && park_armed) park_stage=InterlockedCompareExchange64(&park_failures,0,0)?"failed":"restored";
    park_armed=0;
    return ok;
}
static int park_status(char *out,size_t capacity) {
    int n=snprintf(out,capacity,"stage=%s stride=%u patched=%ld skipped=%llu drawn=%llu failures=%lld why=%s",
        park_stage,park_stride,(long)InterlockedCompareExchange(&park_patched,0,0),(unsigned long long)park_skipped,
        (unsigned long long)park_drawn,(long long)InterlockedCompareExchange64(&park_failures,0,0),park_why);
    return n>0 && (size_t)n<capacity?n:0;
}
