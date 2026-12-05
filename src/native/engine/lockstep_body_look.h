/* gate.body_look(runtime) (diagnostic, read only, outside the digest; 3 Dec, the gates agent's round trip through the
 * Asteroid Belt's jump gate: player 1 teleported back from Getsu Fune flies through the gate's plane with no jump).
 * An object's physics bodies as X4 keeps them, one part per record: its two XPhys records +0x260 (0) and +0x268 (1), and for
 * a U::TriggerObject (a gate, an accelerator) its trigger record +0x410 (t: made by 0x64fd10 from TriggerObject slot 904,
 * in the scene slot 943 answered then, at the object's transform relative to that scene's anchor at that time). Each part:
 * the scene (A, B, C.. the view scenes' own, U the universe's, ? another), the scene's anchor zone (k<portable key>, or
 * r<runtime>) and whether it is in the object's cluster (same/other), the Jolt body's motion type (+0x78: 0 static,
 * 1 kinematic, 2 dynamic) and position (+0x00, its centre of mass), the position a body made now would have (the object
 * relative to the anchor: X4's GetTransformRelativeTo 0x3db8a0 at the calling thread's game time, as 0x64fd10 and
 * Destructible slot 904 take it), and the distance between the two. A body whose distance is far beyond its shape's
 * centre of mass sits in another frame than its scene's anchor: the anchor moved into another cluster without a rebase
 * (0x97e4c1: X4 rebases a scene's bodies at an anchor move only inside one cluster) while the body lived on.
 * "none" for a record that is not there; nil without the object. Calls nothing but 0x3db8a0 (its head pinned as
 * lockstep_ship_bodies.h pins it; "want=none" when it is not X4's or the thread has no game time). */
#define BLOOK_TRIGGER 0x410u      /* U::TriggerObject: the trigger's XPhys record (0x64fc90) */
#define BLOOK_GTR 0x3db8a0u
#define BLOOK_TEXT 1024u
typedef void (*blook_gtr_fn)(void *component,float *inout,double time,void *space,unsigned char flag);
/* The record at object+offset and its Jolt body (lockstep_join_body.h join_body_locate's checks). */
static int blook_locate(unsigned char *object,unsigned offset,unsigned char **record,unsigned char **scene,unsigned char **body) {
    unsigned char *r,*xbody,*s,*system,*iface,*manager,*bodies,*b;void *owner,*userdata;uint32_t id,actual;uint64_t count;
    if(!join_read(object+offset,&r,8) || !r) return 0;
    if(!join_read(r,&owner,8) || owner!=(void*)object || !join_read(r+0x10,&xbody,8) || !xbody || !join_read(xbody+8,&id,4) ||
       id==0xffffffffu || !join_read(r+0x18,&s,8) || !s || !join_read(s+0x20,&system,8) || !system ||
       !join_read(system+0x1b8,&iface,8) || !iface || !join_read(iface+8,&manager,8) || !manager || !join_read(manager,&count,8) ||
       (id&0x7fffffu)>=count || count>0x800000u || !join_read(manager+0x10,&bodies,8) || !bodies ||
       !join_read(bodies+(id&0x7fffffu)*8u,&b,8) || !b || ((uintptr_t)b&1u) || !join_read(b+0x70,&actual,4) || actual!=id ||
       !join_read(b+0x50,&userdata,8) || userdata!=(void*)r) return 0;
    *record=r;*scene=s;*body=b;return 1;
}
static char blook_scene_name(const void *scene) {
    static const struct {unsigned rva;char name;} known[3]={{0x38f0748u,'A'},{0x38f0740u,'B'},{0x38f0738u,'U'}};
    void *p=NULL;
    for(unsigned i=0;i<3;i++) if(read_local(X4P(known[i].rva),&p,8) && p && p==scene) return known[i].name;
    for(unsigned i=0;i<VSC_EXTRA;i++) if(vsc_extra[i] && vsc_extra[i]==scene) return (char)('C'+i);
    return '?';
}
/* The calling thread's game time (TLS+0x300), as X4's own callers of 0x3db8a0 read it; 0 when X4 has not set the thread up. */
static int blook_now(double *now) {
    void **tls=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    unsigned char *block=tls?(unsigned char*)tls[0]:NULL;
    return block && block[0x10] && read_local(block+0x300,now,8);
}
static int blook_part(unsigned char *object,unsigned offset,const char *tag,char *out,size_t capacity) {
    unsigned char *record=NULL,*scene=NULL,*body=NULL,*anchor=NULL,motion=0xff;float pos[3]={0,0,0};
    if(!blook_locate(object,offset,&record,&scene,&body)) return snprintf(out,capacity,"%s:none",tag);
    if(!join_read(body,pos,12) || !join_read(body+0x78,&motion,1)) return snprintf(out,capacity,"%s:unreadable",tag);
    char where[48]="none";
    if(join_read(scene+0x40,&anchor,8) && anchor) {
        uint64_t runtime=0;unsigned klass=WORLD_KEY_NONE;const uint64_t key=join_read(anchor+8,&runtime,8)&&runtime?world_identity_key(runtime,&klass):0;
        const void *cluster=rc_ancestor(object,0xf);
        snprintf(where,sizeof(where),"%c%016llx/%s",key?'k':'r',(unsigned long long)(key?key:runtime),
                 cluster && rc_ancestor(anchor,0xf)==cluster?"same":"other");
    }
    int n=snprintf(out,capacity,"%s:%c@%s m=%u pos=%.1f,%.1f,%.1f",tag,blook_scene_name(scene),where,(unsigned)motion,pos[0],pos[1],pos[2]);
    if(n<0 || (size_t)n>=capacity) return n;
    _Alignas(16) float posrot[16]={0,0,0,0, 1,0,0,0, 0,1,0,0, 0,0,1,0};double now=0;
    if(!anchor || !blook_now(&now) || !hash_ok(X4P(BLOOK_GTR),0x40,SBODY_GTR_SHA)) return n+snprintf(out+n,capacity-(size_t)n," want=none");
    int ok=1;
    __try {((blook_gtr_fn)(void*)X4P(BLOOK_GTR))(object,posrot,now,anchor,0);}
    __except(EXCEPTION_EXECUTE_HANDLER) {ok=0;}
    if(!ok) return n+snprintf(out+n,capacity-(size_t)n," want=fault");
    const float dx=pos[0]-posrot[0],dy=pos[1]-posrot[1],dz=pos[2]-posrot[2];
    return n+snprintf(out+n,capacity-(size_t)n," want=%.1f,%.1f,%.1f d=%.1f",posrot[0],posrot[1],posrot[2],sqrtf(dx*dx+dy*dy+dz*dz));
}
/* The parts of one object: 0, 1 and, when its trigger record is one (its owner is the object), t. */
static int blook_text(unsigned char *object,char *out,size_t capacity) {
    static const struct {unsigned offset;const char *tag;} parts[3]={{0x260u,"0"},{0x268u,"1"},{BLOOK_TRIGGER,"t"}};
    size_t used=0;
    for(unsigned i=0;i<3;i++) {
        char one[300];
        const int n=blook_part(object,parts[i].offset,parts[i].tag,one,sizeof(one));
        if(n<0 || (size_t)n>=sizeof(one)) return 0;
        if(i==2 && !strcmp(one,"t:none")) break;
        const int m=snprintf(out+used,capacity-used,"%s%s",used?" ":"",one);
        if(m<0 || (size_t)m>=capacity-used) return 0;
        used+=(size_t)m;
    }
    return 1;
}
static int lua_body_look(lua_State *L) {
    const double runtime=p_lua_tonumber(L,1);char out[BLOOK_TEXT];
    if(!accept_ui() || !isfinite(runtime) || runtime<1 || runtime>2199023255551.0 || floor(runtime)!=runtime) {p_lua_pushnil(L);return 1;}
    unsigned char *object=join_object((uint64_t)runtime);
    if(!object || !blook_text(object,out,sizeof(out))) {p_lua_pushnil(L);return 1;}
    /* The object's attention (+0x1ec; physical from 5) and which record words are set (0, 1, +0x410), whatever their chain:
     * a part "none" with its word set is a record whose body the scene does not hold. */
    {
        uint32_t level=0;void *words[3]={NULL,NULL,NULL};const size_t used=strlen(out);
        read_local(object+0x1ec,&level,4);read_local(object+0x260,&words[0],8);read_local(object+0x268,&words[1],8);read_local(object+BLOOK_TRIGGER,&words[2],8);
        snprintf(out+used,sizeof(out)-used," att=%u rec=%d%d%d",(unsigned)level,words[0]!=NULL,words[1]!=NULL,words[2]!=NULL);
    }
    p_lua_pushlstring(L,out,strlen(out));return 1;
}
