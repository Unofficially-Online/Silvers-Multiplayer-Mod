/* Read only, presentation scope, client local (the differential render test 'render_parity',
 * tools/dev/render_parity.py): X4 9.00's own render and effect statistics, gate.render_stats(first, count).
 *
 * X4 keeps a block of 32-bit event counters it only ever increments (inc dword [rip+x], one site per counter; the
 * block is zeroed once at its start by 0xfa7f90: mov r8d,0x290 / lea rcx,[0x6adfc6c] / memset). Nothing of the
 * simulation reads them, and this module never writes them, patches nothing and installs nothing: a call copies
 * words of the block. The counters this test reads (block from 0x6adfc68, 75 words; word i = 0x6adfc68 + 4 i), by
 * the function that increments them:
 *   0x6adfc68         0x1009b30
 *   0x6adfc6c         the render queue's level-of-detail pick 0x74ff70 (every entry: an object asked for its LOD,
 *                     each client's own camera; docs/LAUNCHER.md "Detail settings")
 *   0x6adfc70         U::Positional::vfunc693 0x751770, the draw entry of every positional object
 *   0x6adfc74..c80    0x751a10 (four branches)
 *   0x6adfc84..cbc    the render queue's node functions 0x74db30..0x74fdba (0x74dd4f, 0x74e452, 0x74ec2f, 0x74f484)
 *   0x6adfcc0, cc4    U::BodyClass::QueueRenderObjects 0x382a70 (render objects of bodies queued)
 *   0x6adfcc8..cec    0xf9d100, 0xf6b8c0, 0x74af30, 0xf8df30, 0xf8e0f0, 0xfb3840
 *   0x6adfcf0         0x74ff70 (a later branch of the LOD pick)
 *   0x6adfcf4..d18    0xfb3840, 0xfb4240
 *   0x6adfd28, d2c    EffectObject creations tried and culled by the camera distance (0xd717a0; lockstep_region_camera.h)
 *   0x6adfd30..d50    the scene's per rendered zone helper 0x77b890 (lockstep_render_rng.h) and Scene::vfunc915
 *   0x6adfd54..d60    the field render pass 0xeeb650 (each node of an active field against the view,
 *                     lockstep_region_camera.h 'fields')
 *   0x6adfd80, d84    SpawnEffect 0xd73e00 and EffectObject creation 0xd717a0
 *   0x6adfd88..d90    0xfffba0, U::UniverseMapBehavior::vfunc11 0xdb8580
 * The answer: the words first..first+count-1 as lower-case hex without leading zeros, separated by commas; nil when
 * the pins of this build do not hold (another X4 build: nothing is read), outside the UI thread, or out of range.
 * The same counters on two clients of one session differ by what each client's own camera draws: that difference is
 * what the test compares (a client's view of a spot against another client's view of the same spot).
 * Live (2 Dec, run A of render_parity): X4 clears the block every frame by a path this module does not know (no
 * rip-relative store or memset to it but the start's); at the UI thread's moment, where the probe asks, nearly every
 * reading was 0 (REGION_CAMERA's effects= of the same words too), while read from outside the process at random
 * moments the words held a frame in progress (LOD picks 192, draws 342, ...). So the test samples them from outside
 * (tools/dev/render_stats_sampler.py, the same addresses); this answer stays as the moment's values. */
#define RSTATS_BLOCK 0x6adfc68u     /* first word read */
#define RSTATS_WORDS 75u            /* through 0x6adfd90 */
#define RSTATS_INIT 0xfa81e8u       /* mov r8d,0x290 ; lea rcx,[rip+0x5b37a77] (= 0x6adfc6c): the block's zeroing */
#define RSTATS_LOD_INC 0x74ffe9u    /* inc dword [rip+0x638fc7d] (= 0x6adfc6c) in the LOD pick */
#define RSTATS_EFFECT_INC 0xd7241fu /* inc dword [rip+0x5d6d903] (= 0x6adfd28) in EffectObject creation */
static const unsigned char rstats_init_pin[13]={0x41,0xb8,0x90,0x02,0x00,0x00,0x48,0x8d,0x0d,0x77,0x7a,0xb3,0x05};
static const unsigned char rstats_inc_pin[2]={0xff,0x05};
static int rstats_target(const unsigned char *base,unsigned site,unsigned length) {
    int32_t rel;memcpy(&rel,X4B(base,site)+length-4u,4);return (int)X4REL(site+length,rel);
}
/* The pins of X4 9.00: the block's zeroing and two of its counters' increments name the addresses this module reads. */
static int rstats_pins(const unsigned char *base) {
    if(!base) return 0;
    if(memcmp(X4B(base,RSTATS_INIT),X4EXPECT(RSTATS_INIT,rstats_init_pin,sizeof(rstats_init_pin)),sizeof(rstats_init_pin))) return 0;
    if(memcmp(X4B(base,RSTATS_LOD_INC),rstats_inc_pin,2) || memcmp(X4B(base,RSTATS_EFFECT_INC),rstats_inc_pin,2)) return 0;
    return rstats_target(base,RSTATS_INIT+6u,7u)==(int)(RSTATS_BLOCK+4u) && rstats_target(base,RSTATS_LOD_INC,6u)==(int)(RSTATS_BLOCK+4u) &&
           rstats_target(base,RSTATS_EFFECT_INC,6u)==(int)(RSTATS_BLOCK+0xc0u);
}
/* words as "a,1f,0,..." (hex, no leading zeros); 0 when out is too small. */
static int rstats_format(const uint32_t *words,unsigned count,char *out,size_t capacity) {
    static const char digits[]="0123456789abcdef";
    size_t used=0;
    if(!capacity) return 0;
    for(unsigned i=0;i<count;i++) {
        char one[9];unsigned n=0;uint32_t v=words[i];
        do {one[n++]=digits[v&15u];v>>=4;} while(v);
        if(used+(i?1u:0u)+n+1u>capacity) return 0;
        if(i) out[used++]=',';
        while(n) out[used++]=one[--n];
    }
    out[used]=0;
    return (int)used;
}
static int rstats_pinned=-1;   /* -1 not checked yet, 0 refused, 1 this build */
static int lua_render_stats(lua_State *L) {
    const double first=p_lua_tonumber(L,1),count=p_lua_tonumber(L,2);
    uint32_t words[RSTATS_WORDS];char out[RSTATS_WORDS*9u+1u];
    if(!accept_ui() || !isfinite(first) || !isfinite(count) || first<0 || count<1 || floor(first)!=first || floor(count)!=count ||
       first+count>RSTATS_WORDS) {p_lua_pushnil(L);return 1;}
    if(rstats_pinned<0) rstats_pinned=rstats_pins(image);
    if(rstats_pinned!=1 || !read_local(X4P(RSTATS_BLOCK)+4u*(unsigned)first,words,4u*(size_t)count) ||
       !rstats_format(words,(unsigned)count,out,sizeof(out))) {p_lua_pushnil(L);return 1;}
    p_lua_pushlstring(L,out,strlen(out));return 1;
}
