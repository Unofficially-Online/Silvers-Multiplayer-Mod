/* native_gate_ik_diag (diagnostic, read only, outside the digest): the skeleton IK joints of a fixture ship and of its
 * weapons, as IKJOINT rows in one text on both gates (linux/gate_ik_diag.h).
 *
 * Why: the battle's tick-28 split against Linux is a bullet hit (W36k against lx51a: the second impulse of the tick,
 * from the bullet hit path near 0xd5360e, has another point and direction). A bullet leaves along its gun's frame, and a
 * fighter's gun frame comes through the weapon's skeleton (frame slot 0x1ec8 = 0x81c960 -> 0xe22b70 -> 0xe20370), whose
 * gimbal joints move toward the aim target at a limited rate (0xe1f840). If those joints part between the platforms,
 * these rows show when.
 *
 * gate.ik_joints(runtime): the object's joints through the hot join's walk (lockstep_join_world.h join_ikv_walk: +0x208
 * -> +0x48, groups at +0x10, 0x680-byte joints, each checked against the vbtable 0x2c450c0), per joint
 * "group,index,value,time,rate,target" (the +0x08 float, the +0x10 double, the +0x18 and +0x1c floats, as hex words),
 * space separated; "" without a skeleton; "refused why=W seen=S" when the walk refuses the skeleton; nil without the
 * object. The probe turns each joint into "IKJOINT id=<actor> obj=<ship|w<slot>> tick=<t> group=<g> index=<i>
 * value=<hex> time=<hex> rate=<hex> target=<hex>". */
#define IKD_TEXT 65536u
static char ikd_text[IKD_TEXT];
static size_t ikd_used;
static int ikd_failed;
static void ikd_visit(void *ctx,uint16_t group,uint16_t joint,unsigned char *at) {
    (void)ctx;uint32_t value=0,rate=0,target=0;uint64_t time=0;
    if(ikd_failed) return;
    if(!join_read(at+0x08,&value,4) || !join_read(at+0x10,&time,8) || !join_read(at+0x18,&rate,4) || !join_read(at+0x1c,&target,4)) {ikd_failed=1;return;}
    const int n=snprintf(ikd_text+ikd_used,IKD_TEXT-ikd_used,"%s%u,%u,%08x,%016llx,%08x,%08x",ikd_used?" ":"",(unsigned)group,(unsigned)joint,
        value,(unsigned long long)time,rate,target);
    if(n<0 || (size_t)n>=IKD_TEXT-ikd_used) {ikd_failed=1;return;}
    ikd_used+=(size_t)n;
}
/* 1 walked (ikd_text holds the joints), 0 no skeleton, -1 refused (join_ikv_why/seen), -2 a joint unreadable or the text full. */
static int ikd_joints(unsigned char *object) {
    ikd_used=0;ikd_failed=0;ikd_text[0]=0;
    const int walked=join_ikv_walk(object,ikd_visit,NULL);
    if(walked<0) return -1;
    return ikd_failed?-2:walked;
}
static int lua_ik_joints(lua_State *L) {
    const double number=p_lua_tonumber(L,1);
    if(!accept_ui() || !isfinite(number) || number<1 || number>2199023255551.0 || floor(number)!=number) {p_lua_pushnil(L);return 1;}
    unsigned char *object=join_object((uint64_t)number);
    if(!object) {p_lua_pushnil(L);return 1;}
    const int walked=ikd_joints(object);char out[96];
    if(walked==-1) {const int n=snprintf(out,sizeof(out),"refused why=%u seen=%llx",join_ikv_why,(unsigned long long)join_ikv_seen);p_lua_pushlstring(L,out,(size_t)n);}
    else if(walked==-2) p_lua_pushlstring(L,"failed",6);
    else p_lua_pushlstring(L,ikd_text,ikd_used);
    return 1;
}
/* native_gate_object_watch (diagnostic, read only, outside the digest): an object's words in one text, for OBJECT_WATCH rows of
 * the probe at the trace ticks. gate.object_words(runtime, offset, count[, via]): `count` (1..64) 8-byte words from object+offset;
 * `via` (a text of up to four hex offsets, "6b0,8,0") first follows pointers: the word at +6b0, in what it points to the word at
 * +8, and so on; a leading 'r' ("r6b0,8") writes every word in hex (a vector's begin and end). Otherwise each word is written so
 * that two clients' rows compare: "k<key>" when it points to a component with a portable
 * key (its own ID at +8 resolves), "p" when it points elsewhere into readable memory (an address, other on every client), else its
 * value in hex. nil without the object or when a pointer on the way is unreadable or null.
 * Made for the observe battle of 26 Nov (one destroyer turret shot on one client only): the turret's own state, its controller's
 * (+0x318), its skeleton's joints, the ship's turret manager (+0x6b0) and its target lists. */
#define OWATCH_TEXT 2048u
#define OWATCH_VIA 4u
static int owatch_word(uint64_t word,char *out,size_t capacity) {
    uint64_t id=0,probe=0;unsigned klass=WORLD_KEY_NONE;
    if(word>=0x10000u && word<0x800000000000ull && join_read((const void*)(uintptr_t)word,&probe,8)) {
        const uint64_t key=join_read((const void*)(uintptr_t)(word+8),&id,8) && id?world_identity_key(id,&klass):0;
        return key?snprintf(out,capacity,"k%016llx",(unsigned long long)key):snprintf(out,capacity,"p");
    }
    return snprintf(out,capacity,"%llx",(unsigned long long)word);
}
/* The via text: up to OWATCH_VIA hex offsets (each <= 0x10000) separated by commas; -1 on anything else. */
static int owatch_via(const char *text,unsigned via[OWATCH_VIA]) {
    unsigned n=0;
    if(!text || !*text) return 0;
    for(const char *at=text;;) {
        unsigned value=0,digits=0;
        for(;;at++) {
            const char c=*at;const int d=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;
            if(d<0) break;
            value=value*16u+(unsigned)d;if(++digits>5 || value>0x10000u) return -1;
        }
        if(!digits || n>=OWATCH_VIA) return -1;
        via[n++]=value;
        if(!*at) return (int)n;
        if(*at!=',') return -1;
        at++;
    }
}
static int owatch_words(unsigned char *object,unsigned offset,unsigned count,const unsigned *via,unsigned vias,int raw,char *out,size_t capacity) {
    unsigned char *base=object;size_t used=0;
    if(!object || !count || count>64u || offset>0x10000u || vias>OWATCH_VIA || capacity<2) return 0;
    for(unsigned i=0;i<vias;i++) if(via[i]>0x10000u || !join_read(base+via[i],&base,8) || !base) return 0;
    out[0]=0;
    for(unsigned i=0;i<count;i++) {
        uint64_t word=0;char one[24];
        if(!join_read(base+offset+8u*i,&word,8)) {snprintf(one,sizeof(one),"?");}
        else if((raw?snprintf(one,sizeof(one),"%llx",(unsigned long long)word):owatch_word(word,one,sizeof(one)))<=0) return 0;
        const int n=snprintf(out+used,capacity-used,"%s%s",i?",":"",one);
        if(n<0 || (size_t)n>=capacity-used) return 0;
        used+=(size_t)n;
    }
    return 1;
}
static int lua_object_words(lua_State *L) {
    const double runtime=p_lua_tonumber(L,1),offset=p_lua_tonumber(L,2),count=p_lua_tonumber(L,3);
    const char *via_text=p_lua_tolstring(L,4,NULL);unsigned via[OWATCH_VIA];char out[OWATCH_TEXT];
    const int raw=via_text && via_text[0]=='r',vias=owatch_via(raw?via_text+1:via_text,via);
    if(!accept_ui() || !isfinite(runtime) || runtime<1 || runtime>2199023255551.0 || floor(runtime)!=runtime || !isfinite(offset) ||
       offset<0 || !isfinite(count) || count<1 || vias<0) {p_lua_pushnil(L);return 1;}
    unsigned char *object=join_object((uint64_t)runtime);
    if(!object || !owatch_words(object,(unsigned)offset,(unsigned)count,via,(unsigned)vias,raw,out,sizeof(out))) {p_lua_pushnil(L);return 1;}
    p_lua_pushlstring(L,out,strlen(out));return 1;
}
/* native_gate_weapon_check (diagnostic, outside the digest; it calls two of X4's getters): gate.weapon_check(weapon, target) on the
 * probe's frame: the weapon's launch frame as X4's frame slot 0x1ec8 (0x81c960 -> 0xe22b70) computes it for launch point 0
 * (0x5bebc0) -- the frame the turret's target pick reads -- as 16 hex floats, and the pick's arc check (slot 0x1e38, 0x80bf20,
 * with the identity the pick passes, 0x3922360) for that target: "frame=<16 words> arc=<0|1>". Only a U::Weapon or U::Turret
 * whose two slots lie in the image; a fault inside either call answers "fault". nil without either object. Made for the observe
 * battle of 26 Nov: the destroyer's turret 0xa317a took a target on client 1 only, with equal joints at rest. */
#define WCHK_FRAME_SLOT 0x1ec8u
#define WCHK_ARC_SLOT 0x1e38u
#define WCHK_LAUNCH_POINT 0x5bebc0u
#define WCHK_IDENTITY 0x3922360u
#define WCHK_WEAPON_VT 0x2b68278u
#define WCHK_TURRET_VT 0x2b6e910u
typedef void *(*wchk_frame_fn)(void *,void *,void *);
typedef unsigned char (*wchk_arc_fn)(void *,void *,const void *,const void *);
typedef void *(*wchk_launch_fn)(void *,unsigned);
static int wchk_call(unsigned char *weapon,unsigned char *target,float frame[32],unsigned char *arc) {
    uintptr_t vt=0,f=0,a=0;
    if(!join_read(weapon,&vt,8) || (vt!=(uintptr_t)(image+WCHK_WEAPON_VT) && vt!=(uintptr_t)(image+WCHK_TURRET_VT)) ||
       !join_read((void*)(vt+WCHK_FRAME_SLOT),&f,8) || !join_read((void*)(vt+WCHK_ARC_SLOT),&a,8) ||
       f<(uintptr_t)image || f>=(uintptr_t)(image+0x6fa9000) || a<(uintptr_t)image || a>=(uintptr_t)(image+0x6fa9000)) return 0;
    int ok=1;
    __try {
        void *point=((wchk_launch_fn)(void*)(image+WCHK_LAUNCH_POINT))(weapon,0);
        ((wchk_frame_fn)(void*)f)(weapon,frame,point);
        *arc=((wchk_arc_fn)(void*)a)(weapon,target,image+WCHK_IDENTITY,image+WCHK_IDENTITY);
    } __except(EXCEPTION_EXECUTE_HANDLER) {ok=-1;}
    return ok;
}
static int lua_weapon_check(lua_State *L) {
    const double w=p_lua_tonumber(L,1),t=p_lua_tonumber(L,2);
    if(!accept_ui() || !isfinite(w) || !isfinite(t) || w<1 || t<1 || w>2199023255551.0 || t>2199023255551.0) {p_lua_pushnil(L);return 1;}
    unsigned char *weapon=join_object((uint64_t)w),*target=join_object((uint64_t)t);
    if(!weapon || !target) {p_lua_pushnil(L);return 1;}
    __attribute__((aligned(16))) float frame[32];unsigned char arc=0;char out[256];size_t used=0;
    memset(frame,0,sizeof(frame));
    const int ok=wchk_call(weapon,target,frame,&arc);
    if(ok<=0) {const char *why=ok<0?"fault":"refused";p_lua_pushlstring(L,why,strlen(why));return 1;}
    used+=(size_t)snprintf(out,sizeof(out),"frame=");
    for(unsigned i=0;i<16;i++) {uint32_t bits;memcpy(&bits,&frame[i],4);used+=(size_t)snprintf(out+used,sizeof(out)-used,"%s%08x",i?",":"",bits);}
    used+=(size_t)snprintf(out+used,sizeof(out)-used," arc=%u",(unsigned)arc);
    p_lua_pushlstring(L,out,used);return 1;
}
