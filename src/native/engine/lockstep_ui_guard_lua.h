/* Lua surface of the UI guard (lockstep_ui_guard.h, native_gate_ui_guard; tools/dev/native_gate_ui_replay_core.lua). */
/* gate.ui_guard_pins(): 1, or 0 and the first entry whose bytes differ from the pinned build. The probe asks where the
 * other pins are checked, before modules patch X4; gate.ui_guard answers from the cached check. */
static int lua_ui_guard_pins(lua_State *L) {
    char why[32];
    int ok=accept_ui() && uiguard_pins();
    p_lua_pushnumber(L,ok);
    if(ok) return 1;
    snprintf(why,sizeof(why),"pins_ui_guard:%x",pin_failed_rva);p_lua_pushlstring(L,why,strlen(why));return 2;
}
/* gate.ui_guard(groups): bit mask of the groups (lockstep_ui_guard.h order, all = 16383). After gate.ui_replay, before
 * the first admitted tick. 1 and the number of entries, or 0 and the reason. */
static int lua_ui_guard(lua_State *L) {
    double groups=p_lua_tonumber(L,1);
    uiguard_refuse("arguments");
    uiguard_lua_string=(const char *(*)(void*,int,size_t*))p_lua_tolstring;   /* the rows' arguments (UIGUARD_ARGS_*) */
    int ok=isfinite(groups) && floor(groups)==groups && groups>=1 && groups<=UIGUARD_ALL_GROUPS && accept_ui() && uiguard_arm((unsigned)groups);
    p_lua_pushnumber(L,ok);
    if(ok) {unsigned n=0;for(unsigned i=0;i<uiguard_count;i++) n+=uiguard_selected(&uiguard_tab[i]);p_lua_pushnumber(L,n);return 2;}
    p_lua_pushlstring(L,uiguard_arm_why,strlen(uiguard_arm_why));return 2;
}
/* gate.ui_compslot(): the interact menu's PerformCompSlotPlayerAction captured and replayed by the action's class
 * (lockstep_ui_compslot.h). After gate.ui_guard, before the first admitted tick. 1, or 0 and the reason. */
static int lua_ui_compslot(lua_State *L) {
    uirep_refuse("arguments");
    uics_lua_number=(double(*)(void*,int))p_lua_tonumber;   /* PerformAction's arguments (the instant action's claim) */
    uics_parts_wanted=p_lua_tonumber(L,1)==1.0;              /* gate.ui_compslot(1): the parts too (native_gate_ui_compslot_parts) */
    const int ok=accept_ui() && !stats.issued && uics_arm();
    p_lua_pushnumber(L,ok);
    if(ok) return 1;
    p_lua_pushlstring(L,uirep_arm_why,strlen(uirep_arm_why));return 2;
}
/* A walking guest pressed UNDOCK but could not go straight to the slot's ship. */
static int lua_ui_compslot_picker(lua_State *L) {
    p_lua_pushnumber(L,accept_ui() && ptele_picker_take());return 1;
}
/* A current local camera pick that would pass the pilot chair click's own checks. */
static int lua_ui_compslot_seat_hint(lua_State *L) {
    p_lua_pushnumber(L,accept_ui() && uics_seat_hint_take());return 1;
}
/* gate.ui_compslot_talk(): the person this client's player clicked on foot since the last call (its runtime ID in decimal),
 * nil none (lockstep_ui_compslot.h, talk). */
static int lua_ui_compslot_talk(lua_State *L) {
    char text[24];const uint64_t person=accept_ui() && uics_armed?uics_talk_take():0;
    if(!person) {p_lua_pushnil(L);return 1;}
    const int n=snprintf(text,sizeof(text),"%llu",(unsigned long long)person);
    p_lua_pushlstring(L,text,(size_t)n);return 1;
}
/* Test only, read only (lockstep_ui_compslot.h, parts; the elevator tests). The UI messages X4 holds (ad6ec0's table: eight
 * banks of 32768, three to a block of 0x20 bytes: three pointers, the generations, the bits in use): an ID is the index plus
 * one with its generation from bit 18. */
#define UICS_MESSAGE_TABLE 0x6cf2768u      /* image: the table (its +0x58: the banks) */
#define UICS_MESSAGE_BANKS 0x58u
static const char *uics_message_part(uint32_t id,uint64_t *component,unsigned char **record,uint32_t *klass,char *name) {
    uics_message_details details;unsigned char *message=NULL,*container=NULL,*action=NULL;int fault=0,kind=-1;
    if(!uics_message_fn || !uics_details_fn) return "unpinned";
    memset(&details,0,sizeof(details));
    __try {message=uics_message_fn(id);if(message) (void)uics_details_fn(&details,id);}
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {fault=1;}
    if(fault || !message || !details.component) return "message";
    if(!read_local(message+UICS_MESSAGE_CONTAINER,&container,8) || !container || (kind=uics_container_kind(container))<0) return "container";
    action=uics_action(container,0,kind);*klass=uics_action_class(action);*component=details.component;
    if(!uics_name(details.connection,name)) name[0]=0;
    if(!action || !read_local(action+UICS_TRIGGER_RECORD,record,8)) *record=NULL;
    return NULL;
}
/* gate.ui_compslot_parts(component): the messages of the parts of that component: 'id:connection:class ...' (a part's class:
 * TriggerPartAction, OpenDoorAction), '' none, nil not readable. */
static int lua_ui_compslot_parts(lua_State *L) {
    const double want=p_lua_tonumber(L,1);char text[600];int n=0;unsigned char *table=NULL;
    if(!accept_ui() || !uics_armed || !pnat_base || !isfinite(want) || want<1 || want>=9007199254740992.0 ||
       !read_local(X4B(pnat_base,UICS_MESSAGE_TABLE),&table,8) || !table) {p_lua_pushnil(L);return 1;}
    text[0]=0;
    for(unsigned bank=0;bank<8;bank++) {
        unsigned char *blocks=NULL;
        if(!read_local(table+UICS_MESSAGE_BANKS+bank*8u,&blocks,8) || !blocks) continue;
        for(unsigned i=0;i<32768u;i++) {
            const unsigned j=i%3u;uint32_t used=0,generation=0;unsigned char *block=blocks+(i/3u)*0x20u;
            if(!read_local(block+0x1c,&used,4) || !((used>>(j*4u+16u))&1u) || !read_local(block+0x18+(j>>1)*4u,&generation,4)) continue;
            const uint32_t id=((bank<<15|i)+1u)|(((generation>>((j&1u)*16u))&0x1fffu)<<18);
            uint64_t component=0;unsigned char *record=NULL;uint32_t klass=0;char name[UICS_NAME_MAX+1];
            if(uics_message_part(id,&component,&record,&klass,name) || component!=(uint64_t)want || !uics_is_part(klass)) continue;
            const int m=snprintf(text+n,sizeof(text)-(size_t)n,"%s%u:%s:%x",n?" ":"",id,name,klass);
            if(m<=0 || (size_t)(n+m)>=sizeof(text)) {i=32768u;bank=8;break;}
            n+=m;
        }
    }
    p_lua_pushlstring(L,text,(size_t)n);return 1;
}
/* gate.ui_compslot_part(message ID) or (component, connection name): its part's class (the latter: always the trigger's) and the state of every player's entry of the part:
 * 'class=<RVA> p1=<state> s2=<state> ...' (- none), nil not readable. */
static int lua_ui_compslot_part(lua_State *L) {
    const double id=p_lua_tonumber(L,1);char text[160],name[UICS_NAME_MAX+1];int n=0;
    uint64_t component=0;unsigned char *record=NULL;uint32_t klass=0;const char *connection=p_lua_tolstring(L,2,NULL);
    if(connection && accept_ui() && uics_armed && isfinite(id) && id>=1 && id<9007199254740992.0) {
        /* (component, connection): the part's record by its name, as the apply finds it (the simulation's, every client) */
        component=(uint64_t)id;record=uics_part_record(uirep_component(component),connection);klass=record?UICS_CLASS_TRIGGER:0;
        if(!record) {p_lua_pushnil(L);return 1;}
    } else if(!accept_ui() || !uics_armed || !isfinite(id) || id<1 || id>=4294967296.0 || uics_message_part((uint32_t)id,&component,&record,&klass,name)) {p_lua_pushnil(L);return 1;}
    n=snprintf(text,sizeof(text),"class=%x",klass);
    unsigned char *const at=uirep_component(component);
    if(uics_is_part(klass) && record && at)
        for(unsigned k=1;k<=PILOT_SLOTS && n>0 && (size_t)n<sizeof(text);k++) {
            unsigned char *const player=uics_slot_player(k),*const entry=player?uics_part_entry(player,at,record):NULL;
            if(k>1 && !player) continue;
            n+=entry?snprintf(text+n,sizeof(text)-(size_t)n," %s%u=%d",k==1?"p":"s",k,uics_entry_int(entry,UICS_ENTRY_STATE)):
                     snprintf(text+n,sizeof(text)-(size_t)n," %s%u=-",k==1?"p":"s",k);
        }
    if(n<=0 || (size_t)n>=sizeof(text)) n=(int)strlen(text);
    p_lua_pushlstring(L,text,(size_t)n);return 1;
}
/* gate.ui_reload_hold(): X4's UI reloads wait for the session's end (lockstep_ui_reload_hold.h). After gate.pilot_stock,
 * before the first admitted tick. 1, or 0 and the reason. */
static int lua_ui_reload_hold(lua_State *L) {
    const int ok=accept_ui() && uirh_arm();
    p_lua_pushnumber(L,ok);
    if(ok) return 1;
    p_lua_pushlstring(L,uirh_why,strlen(uirh_why));return 2;
}
static int lua_ui_guard_status(lua_State *L) {
    static char out[4096];int n=accept_ui() && uiguard_armed?uiguard_status(out,sizeof(out)):0;
    if(n) p_lua_pushlstring(L,out,(size_t)n);else p_lua_pushnil(L);return 1;
}
/* gate.ui_guard_refusals(): "tick:name:group,..." since the last call, nil when none. */
static int lua_ui_guard_refusals(lua_State *L) {
    char out[4096];int n=accept_ui() && uiguard_armed?uiguard_refusals_text(out,sizeof(out)):0;
    if(n) p_lua_pushlstring(L,out,(size_t)n);else p_lua_pushnil(L);return 1;
}
