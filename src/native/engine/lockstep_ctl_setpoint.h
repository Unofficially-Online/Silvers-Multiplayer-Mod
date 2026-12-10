/* The throttle setpoint and a change of input device (native_gate_ctl_setpoint, a session default: true; 'observe' counts
 * and leaves X4's write; Windows gate). Changes the simulation: every player needs it.
 *
 * What X4 does (9.00 and the hotfix, read in the binary, 9 Dec). X4's input object (0x6cf1560) holds "controller active" at
 * +0x8fd0: the pad's poll sets it when the pad is used (0xdb3b0 -> 0xdd620), the mouse's update clears it (0xdc8c0 ->
 * 0xdfcb0 -> 0xdd620); +0x8fd1 and the option gamepadmode (+0x8fd4) beside it. GameClient::Move (0x122b360, VBI slot 3, every
 * frame, on the frame thread, outside every slot scope) calls 0x122dbb0 first (9.00 0x122b38f, hotfix 0x122b4ff). On a change
 * of those (or a request, GameClient +0x3d4) it tells the UI's presenter (calls through GameClient +0x3b8) and, when the
 * controller became active (+0x8fd0 set, +0x8fd1 clear), writes the throttle setpoint 0x2f4b75c = 0 clamped to the bank's
 * limits 0x2f4b768 / 0x2f4b76c. In single player: picking up the pad stops the ship's throttle.
 * In a session that write is simulation state written from one PC's device outside the record. Outside a slot scope the
 * image holds slot 1's flight bank, so on the PC whose player touched the other device slot 1's ship got the setpoint 0 and,
 * through PlayerController vfunc33 (the desired throttle from the setpoint), slowed at the next step on that PC only; every
 * other PC flew it on. The world split. A PC with a pad and a mouse flips at every touch of the other device; every slot's
 * player can do it, and it always hits slot 1's ship (the host's on every PC).
 * Here 0x122dbb0's entry is hooked (its first instruction, mov [rsp+0x18],rbx, copied to a trampoline): while a session is
 * live (stats.active) the setpoint is read before the call and, when the call changed it, put back after it (counted). The
 * function's other writes are this PC's own: the values it last saw (GameClient +0x3d4..+0x3e8), the input contexts of the
 * input object (0x1252850, +0x4c50: the map's context request) and the presenter's calls (UI). Off without a session:
 * single player is X4's.
 * What a player loses: in single player, picking up the pad zeroes the throttle; in a session it does not (the pad's own
 * throttle axis or the stop key do, through the record). The faithful end state is the zeroing as an event of the
 * capturing player's stock record that every client applies at the same step to that player's slot: not written (it needs
 * a record version, its decoders and a slot-k path; noted in RESHAPE/state/controls-3.md).
 * Pinned (both images hold the same bytes there): the entry's first 0x13 bytes, 0x29 bytes from +0x17 (the reads of +0x9053,
 * +0x8fd0, +0x8fd1, +0x8fd4 and GameClient +0x3d4), the clamp's read of 0x2f4b768 at +0x10c and the setpoint's store at
 * +0x114 (their rel32 reach those globals), GameClient::Move's call at 0x122b38f reaching the entry. The test op's setter
 * 0xdd620 is pinned whole.
 * The same byte inside the step. PlayerController's per-step update 0xd95180 (UniverseFrameUpdate, every slot's in its scope)
 * calls 0xd94700, which sets the controller's +0x3d0 from THIS PC's input object: 1 while +0x8fd0 or +0x8fd1 is set (and the
 * settings byte 0x3d19b38, 1 from the static init). The control scheme 0xd8fb60 passes its three rotation requests through
 * 0xd94680 (from 0xd91da0, 0xd91f40, 0xd92110): with +0x3d0 set it replaces a request x by sign(x) * powf(|x| / max, e) * max,
 * e = 0x3d19b34 (1.0, written only by the static init). powf(y, 1) is y, but |x| / max * max is x only up to a rounding: on
 * the PC with the pad active slot k's ship turned by a request one ulp off, and the worlds drifted apart from there (the
 * one-ulp yaw splits of a still ship in the real records fit). While a session is live 0xd94680 returns at once on every PC,
 * as it does in X4 for a mouse or keyboard player (+0x3d0 clear): the request is the recorded one everywhere. Nothing is lost
 * at e = 1 (a pad's response curve, were e ever another value, would have to ride the record). 'observe' runs X4's shaping
 * and counts it. Pinned: 0xd94680's first 0x2c bytes (the test of +0x3d0, both images the same), each of the three calls
 * reaching it with e from 0x3d19b34.
 * Status CTL_SETPOINT mode= installed= intact= why= calls= changed= restored= last=<tick>:<before>/<after> shaped=<requests
 * whose controller had +0x3d0 set: skipped (on) or shaped (observe)> shape_calls= flips=<test op>. */
#define CTLS_ENTRY 0x122dbb0u
#define CTLS_CALLER 0x122b38fu        /* GameClient::Move's call of it (the only caller) */
#define CTLS_HEAD 5u                  /* mov [rsp+0x18],rbx */
#define CTLS_PIN_A 0x13u              /* entry .. the opcode of mov rax,[rip+d] (the input object) */
#define CTLS_PIN_B_AT 0x17u
#define CTLS_PIN_B 0x29u              /* xor ebx,ebx .. the reads of the input object and GameClient +0x3d4 */
#define CTLS_CLAMP_AT 0x10cu          /* maxss xmm0,[rip+d]: the bank's lower limit */
#define CTLS_STORE_AT 0x114u          /* movss [rip+d],xmm0: the setpoint */
#define CTLS_SETPOINT 0x2f4b75cu      /* the throttle setpoint (slot 1's bank outside a scope) */
#define CTLS_MIN 0x2f4b768u
#define CTLS_INPUT 0x6cf1560u         /* X4's input object */
#define CTLS_ACTIVE 0x8fd0u           /* its controller active byte */
#define CTLS_SETTER 0xdd620u          /* (input, value): sets +0x8fd0 and tells its listeners (the map's), X4's own pad poll and mouse update */
#define CTLS_SETTER_SIZE 0x53u
#define CTLS_STUB 0x00u
#define CTLS_TRAMPOLINE 0x20u
#define CTLS_SHAPE 0xd94680u          /* the request shaping (controller, &request, max, e) */
#define CTLS_SHAPE_PIN 0x2cu          /* push rdi .. its test of +0x3d0 .. the sign call's opcode */
#define CTLS_SHAPE_HEAD 6u            /* push rdi; sub rsp,0x40 */
#define CTLS_SHAPE_FLAG 0x3d0u        /* PlayerController: this PC's controller active, as 0xd94700 copied it */
#define CTLS_EXPONENT 0x3d19b34u
#define CTLS_SHAPE_STUB 0x40u
#define CTLS_SHAPE_TRAMPOLINE 0x60u
static const unsigned ctls_shape_calls_at[3]={0xd91e19u,0xd91fbdu,0xd9218du};   /* call 0xd94680 in 0xd91da0, 0xd91f40, 0xd92110 */
static const unsigned char ctls_shape_pin[CTLS_SHAPE_PIN]={
    0x40,0x57,0x48,0x83,0xec,0x40,0x80,0xb9,0xd0,0x03,0x00,0x00,0x00,0x48,0x8b,0xfa,0x0f,0x29,0x74,0x24,0x30,0x0f,0x28,0xf2,
    0x0f,0x29,0x7c,0x24,0x20,0x0f,0x28,0xfb,0x74,0x4e,0xf3,0x0f,0x10,0x02,0x48,0x89,0x5c,0x24,0x50,0xe8};
static const unsigned char ctls_pin_a[CTLS_PIN_A]={
    0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x05};
static const unsigned char ctls_pin_b[CTLS_PIN_B]={
    0x33,0xdb,0x48,0x8b,0xf9,0x44,0x0f,0xb6,0xb8,0x53,0x90,0x00,0x00,0x44,0x0f,0xb6,0xb0,0xd0,0x8f,0x00,0x00,0x0f,0xb6,0xa8,
    0xd1,0x8f,0x00,0x00,0x8b,0xb0,0xd4,0x8f,0x00,0x00,0x8b,0x81,0xd4,0x03,0x00,0x00,0x90};
static const unsigned char ctls_clamp_op[4]={0xf3,0x0f,0x5f,0x05};   /* maxss xmm0,[rip+d] */
static const unsigned char ctls_store_op[4]={0xf3,0x0f,0x11,0x05};   /* movss [rip+d],xmm0 */
static const unsigned char ctls_setter_bytes[CTLS_SETTER_SIZE]={
    0x40,0x57,0x48,0x83,0xec,0x20,0x0f,0xb6,0xfa,0x38,0x91,0xd0,0x8f,0x00,0x00,0x74,0x3c,0x48,0x89,0x5c,0x24,0x30,0x88,0x91,
    0xd0,0x8f,0x00,0x00,0x48,0x8b,0x99,0xb8,0x8f,0x00,0x00,0x48,0x89,0x74,0x24,0x38,0x48,0x8b,0xb1,0xc0,0x8f,0x00,0x00,0x48,
    0x3b,0xde,0x74,0x0f,0x40,0x0f,0xb6,0xcf,0xff,0x13,0x48,0x83,0xc3,0x08,0x48,0x3b,0xde,0x75,0xf1,0x48,0x8b,0x5c,0x24,0x30,
    0x48,0x8b,0x74,0x24,0x38,0x48,0x83,0xc4,0x20,0x5f,0xc3};
enum {CTLS_OFF,CTLS_ON,CTLS_OBSERVE};
typedef void (*ctls_fn)(void *client);
typedef void (*ctls_shape_fn)(void *controller,float *request,float max,float exponent);
static int ctls_mode,ctls_installed,ctls_shape_installed;
static unsigned char ctls_shape_patched[5];
static volatile LONG64 ctls_shaped,ctls_shape_calls;
static ctls_shape_fn ctls_shape_original_test;   /* tests: in place of the trampoline */
static const char *ctls_why="off";
static unsigned char *ctls_page;
static unsigned char ctls_patched[5];
static volatile LONG64 ctls_calls,ctls_changed,ctls_restored,ctls_flips;
static uint64_t ctls_last_tick;
static float ctls_last_before,ctls_last_after;
static ctls_fn ctls_original_test;     /* tests: in place of the trampoline */
static float *ctls_setpoint_test;      /* tests: in place of the image's setpoint */
static int view_cas_bytes(unsigned rva,const unsigned char *expected,const unsigned char *value,unsigned n);   /* lockstep_view_points.h */
static float *ctls_setpoint(void) {return ctls_setpoint_test?ctls_setpoint_test:(float *)(void *)X4P(CTLS_SETPOINT);}
/* Around X4's call: the setpoint as it was before it, while a session is live ('observe': counted, X4's value kept). */
static void ctls_dispatch(void *client) {
    const ctls_fn original=ctls_original_test?ctls_original_test:(ctls_fn)(void *)(ctls_page+CTLS_TRAMPOLINE);
    if(ctls_mode==CTLS_OFF || !stats.active) {original(client);return;}
    float *setpoint=ctls_setpoint();const float before=*setpoint;
    InterlockedIncrement64(&ctls_calls);
    original(client);
    const float after=*setpoint;
    if(!memcmp(&before,&after,sizeof(float))) return;   /* bitwise: -0 against 0 is a change of the simulation's bytes */
    InterlockedIncrement64(&ctls_changed);
    ctls_last_tick=stats.issued;ctls_last_before=before;ctls_last_after=after;
    if(ctls_mode!=CTLS_ON) return;
    *setpoint=before;InterlockedIncrement64(&ctls_restored);
}
__attribute__((noinline)) static void ctls_entry(void *client) {ctls_dispatch(client);}
/* Around X4's shaping of a rotation request (simulation, every slot): none while a session is live ('observe': X4's, counted). */
static void ctls_shape_dispatch(void *controller,float *request,float max,float exponent) {
    const ctls_shape_fn original=ctls_shape_original_test?ctls_shape_original_test:(ctls_shape_fn)(void *)(ctls_page+CTLS_SHAPE_TRAMPOLINE);
    if(ctls_mode==CTLS_OFF || !stats.active) {original(controller,request,max,exponent);return;}
    InterlockedIncrement64(&ctls_shape_calls);
    if(controller && ((unsigned char *)controller)[CTLS_SHAPE_FLAG]) InterlockedIncrement64(&ctls_shaped);
    if(ctls_mode==CTLS_OBSERVE) original(controller,request,max,exponent);
}
__attribute__((noinline)) static void ctls_shape_entry(void *controller,float *request,float max,float exponent) {
    ctls_shape_dispatch(controller,request,max,exponent);
}
static int ctls_rel_reaches(unsigned at,unsigned length,unsigned target) {   /* the rel32 ending an instruction at `at` */
    int32_t rel=0;memcpy(&rel,X4P(at+length-4u),4);return X4REL(at+length,rel)==target;
}
static int ctls_pins(void) {
    if(!image || memcmp(X4P(CTLS_ENTRY),ctls_pin_a,CTLS_PIN_A) || memcmp(X4P(CTLS_ENTRY)+CTLS_PIN_B_AT,ctls_pin_b,CTLS_PIN_B)) return 0;
    if(memcmp(X4P(CTLS_ENTRY+CTLS_CLAMP_AT),ctls_clamp_op,4) || !ctls_rel_reaches(CTLS_ENTRY+CTLS_CLAMP_AT,8,CTLS_MIN)) return 0;
    if(memcmp(X4P(CTLS_ENTRY+CTLS_STORE_AT),ctls_store_op,4) || !ctls_rel_reaches(CTLS_ENTRY+CTLS_STORE_AT,8,CTLS_SETPOINT)) return 0;
    if(X4P(CTLS_CALLER)[0]!=0xe8 || !ctls_rel_reaches(CTLS_CALLER,5,CTLS_ENTRY)) return 0;
    if(memcmp(X4P(CTLS_SHAPE),ctls_shape_pin,CTLS_SHAPE_PIN)) return 0;
    for(unsigned i=0;i<3;i++) {   /* movss xmm3,[rip+d] (e) and the call, with mov rcx,rbx and cvtpd2ps between */
        const unsigned call=ctls_shape_calls_at[i];
        if(X4P(call)[0]!=0xe8 || !ctls_rel_reaches(call,5,CTLS_SHAPE)) return 0;
        if(memcmp(X4P(call-15u),"\xf3\x0f\x10\x1d",4) || !ctls_rel_reaches(call-15u,8,CTLS_EXPONENT)) return 0;
    }
    return 1;
}
static int ctls_setter_pin(void) {return image && !memcmp(X4P(CTLS_SETTER),ctls_setter_bytes,CTLS_SETTER_SIZE);}
static unsigned char *ctls_alloc_page(void) {
    uintptr_t at=(uintptr_t)(X4P(CTLS_ENTRY))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            uintptr_t candidate=sign<0?at-distance:at+distance;
            unsigned char *p=VirtualAlloc((void*)candidate,0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            intptr_t d=(intptr_t)p-(intptr_t)(X4P(CTLS_ENTRY)),e=(intptr_t)p-(intptr_t)(X4P(CTLS_SHAPE));
            if(d>INT32_MIN/2 && d<INT32_MAX/2 && e>INT32_MIN/2 && e<INT32_MAX/2) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
static void ctls_abs_jump(unsigned char *p,const void *target) {p[0]=0x48;p[1]=0xb8;memcpy(p+2,&target,8);p[10]=0xff;p[11]=0xe0;}
/* gate.ctl_setpoint(mode): 1 on, 2 observe, 0 off. Before the first tick, on the frame thread (GameClient::Move runs on it,
 * so it is not inside the entry while the five bytes change; the entry is one 16-byte block: one exchange). 1: as asked. */
static int ctls_arm(int mode) {
    if(mode==CTLS_OFF) {
        if(ctls_shape_installed && view_cas_bytes(CTLS_SHAPE,ctls_shape_patched,ctls_shape_pin,5)) ctls_shape_installed=0;
        if(ctls_installed && view_cas_bytes(CTLS_ENTRY,ctls_patched,ctls_pin_a,5)) ctls_installed=0;
        if(ctls_installed || ctls_shape_installed) {ctls_why="restore";return 0;}
        ctls_why="off";ctls_mode=CTLS_OFF;return 1;
    }
    ctls_mode=mode==CTLS_OBSERVE?CTLS_OBSERVE:CTLS_ON;
    if(ctls_installed) return 1;
    if(!ctls_pins()) {ctls_why="pins";ctls_mode=CTLS_OFF;return 0;}
    if(!ctls_page && !(ctls_page=ctls_alloc_page())) {ctls_why="page";ctls_mode=CTLS_OFF;return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(ctls_page,0x1000,PAGE_READWRITE,&old)) {ctls_why="page";ctls_mode=CTLS_OFF;return 0;}
    memset(ctls_page,0xcc,0x1000);
    ctls_abs_jump(ctls_page+CTLS_STUB,(const void *)ctls_entry);
    memcpy(ctls_page+CTLS_TRAMPOLINE,ctls_pin_a,CTLS_HEAD);
    ctls_abs_jump(ctls_page+CTLS_TRAMPOLINE+CTLS_HEAD,X4P(CTLS_ENTRY)+CTLS_HEAD);
    ctls_abs_jump(ctls_page+CTLS_SHAPE_STUB,(const void *)ctls_shape_entry);
    memcpy(ctls_page+CTLS_SHAPE_TRAMPOLINE,ctls_shape_pin,CTLS_SHAPE_HEAD);
    ctls_abs_jump(ctls_page+CTLS_SHAPE_TRAMPOLINE+CTLS_SHAPE_HEAD,X4P(CTLS_SHAPE)+CTLS_SHAPE_HEAD);
    if(!VirtualProtect(ctls_page,0x1000,PAGE_EXECUTE_READ,&ignored)) {ctls_why="page";ctls_mode=CTLS_OFF;return 0;}
    FlushInstructionCache(GetCurrentProcess(),ctls_page,0x1000);
    const int32_t rel=(int32_t)((intptr_t)(ctls_page+CTLS_STUB)-(intptr_t)(X4P(CTLS_ENTRY)+5));
    ctls_patched[0]=0xe9;memcpy(ctls_patched+1,&rel,4);
    const int32_t shape_rel=(int32_t)((intptr_t)(ctls_page+CTLS_SHAPE_STUB)-(intptr_t)(X4P(CTLS_SHAPE)+5));
    ctls_shape_patched[0]=0xe9;memcpy(ctls_shape_patched+1,&shape_rel,4);
    /* the shaping first (the simulation's thread may be in it: one 16-byte block, one exchange), then the setpoint's */
    if(!view_cas_bytes(CTLS_SHAPE,ctls_shape_pin,ctls_shape_patched,5)) {ctls_why="shape_entry";ctls_mode=CTLS_OFF;return 0;}
    ctls_shape_installed=1;
    if(!view_cas_bytes(CTLS_ENTRY,ctls_pin_a,ctls_patched,5)) {
        if(view_cas_bytes(CTLS_SHAPE,ctls_shape_patched,ctls_shape_pin,5)) ctls_shape_installed=0;
        ctls_why="entry";ctls_mode=CTLS_OFF;return 0;
    }
    ctls_installed=1;ctls_why="-";return 1;
}
/* 1 while the entry is ours (or the hook is off). */
static int ctls_intact(void) {
    return (!ctls_installed || !memcmp(X4P(CTLS_ENTRY),ctls_patched,5)) && (!ctls_shape_installed || !memcmp(X4P(CTLS_SHAPE),ctls_shape_patched,5));
}
/* Test only (gate.pilot_ctl_flip(value)): X4's own setter of controller active on this client, as its pad poll (1) or mouse
 * update (0) calls it; no value: the other one. The new value, -1 when refused. */
static void (*ctls_setter_test)(void *input,unsigned char value);
static unsigned char *ctls_input_test;
static int ctls_flip(int value) {
    unsigned char *input=ctls_input_test;
    if(!input && !(image && read_local(X4P(CTLS_INPUT),&input,8) && input)) return -1;
    if(!ctls_setter_test && !ctls_setter_pin()) return -1;
    unsigned char now=0;if(!read_local(input+CTLS_ACTIVE,&now,1)) return -1;
    const unsigned char want=value<0?(unsigned char)!now:(unsigned char)(value!=0);
    (ctls_setter_test?ctls_setter_test:(void (*)(void *,unsigned char))(void *)X4P(CTLS_SETTER))(input,want);
    InterlockedIncrement64(&ctls_flips);
    return input[CTLS_ACTIVE];
}
static int ctls_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"mode=%s installed=%d intact=%d why=%s calls=%lld changed=%lld restored=%lld last=%llu:%.6f/%.6f shaped=%lld shape_calls=%lld flips=%lld",
        ctls_mode==CTLS_ON?"on":ctls_mode==CTLS_OBSERVE?"observe":"off",ctls_installed,ctls_intact(),ctls_why,(long long)ctls_calls,
        (long long)ctls_changed,(long long)ctls_restored,(unsigned long long)ctls_last_tick,ctls_last_before,ctls_last_after,
        (long long)ctls_shaped,(long long)ctls_shape_calls,(long long)ctls_flips);
    return n>0 && (size_t)n<capacity?n:0;
}
