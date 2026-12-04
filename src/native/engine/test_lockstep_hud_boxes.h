/* The HUD's boxes in every drawn frame (lockstep_hud_boxes.h): finding the target system's onUpdate and its private table
 * from the getElapsedTime caller, the chunk run once in its environment, the registry reference, the frame's call and its
 * conditions (thread, reload hold, staleness), the failures that turn it off. A stand-in Lua state; the chunk's own work is
 * tested under LuaJIT (tests/test_native_gate_ui_replay.py, test_the_boxes_chunk_...). */
enum {THB_NIL,THB_NUM,THB_TABLE,THB_FUNC,THB_STR};
typedef struct thb_table thb_table;
typedef struct {int kind;thb_table *table;double num;const char *text;int tag;} thb_value;
struct thb_table {const char *keys[8];thb_value values[8];unsigned n;};
static struct {
    thb_value stack[32];int top;thb_table *env;const char *upnames[4];thb_value upvalues[4];unsigned ups;
    int load_fails,chunk_fails,call_fails,refs;double results[9];unsigned loads,chunk_runs,calls;
} thb;
static thb_value *thb_at(int index) {int at=index<0?thb.top+1+index:index;assert(at>=1 && at<=thb.top);return &thb.stack[at-1];}
static void thb_push(thb_value v) {assert(thb.top<32);thb.stack[thb.top++]=v;}
static thb_value thb_get(thb_table *t,const char *key) {
    for(unsigned i=0;t && i<t->n;i++) if(!strcmp(t->keys[i],key)) return t->values[i];
    thb_value nil={THB_NIL,NULL,0,NULL,0};return nil;
}
static void thb_put(thb_table *t,const char *key,thb_value v) {
    for(unsigned i=0;i<t->n;i++) if(!strcmp(t->keys[i],key)) {t->values[i]=v;return;}
    assert(t->n<8);t->keys[t->n]=key;t->values[t->n++]=v;
}
static int thb_gettop(lua_State *L) {(void)L;return thb.top;}
static void thb_settop(lua_State *L,int top) {(void)L;assert(top>=0 && top<=thb.top);thb.top=top;}
static int thb_getstack(lua_State *L,int level,pcol_debug *ar) {(void)L;assert(level==1 && ar);return 1;}
static int thb_getinfo(lua_State *L,const char *what,pcol_debug *ar) {(void)L;(void)ar;assert(!strcmp(what,"f"));thb_value f={THB_FUNC,NULL,0,NULL,1};thb_push(f);return 1;}
static void thb_getfenv(lua_State *L,int index) {(void)L;assert(thb_at(index)->kind==THB_FUNC);thb_value e={thb.env?THB_TABLE:THB_NIL,thb.env,0,NULL,0};thb_push(e);}
static int thb_setfenv(lua_State *L,int index) {(void)L;assert(index==-2 && thb_at(-1)->table==thb.env && thb_at(-2)->kind==THB_FUNC);thb.top--;return 1;}
static void thb_getfield(lua_State *L,int index,const char *key) {(void)L;thb_value t=*thb_at(index);assert(t.kind==THB_TABLE);thb_push(thb_get(t.table,key));}
static int thb_type(lua_State *L,int index) {(void)L;static const int types[]={0,3,5,6,4};return types[thb_at(index)->kind];}
static void thb_pushvalue(lua_State *L,int index) {(void)L;thb_push(*thb_at(index));}
static thb_value thb_boxes_fn={THB_FUNC,NULL,0,NULL,2};
static void thb_rawgeti(lua_State *L,int index,int n) {(void)L;assert(index==HBOX_REGISTRY && n==7);thb_push(thb_boxes_fn);}
static int thb_loadbuffer(lua_State *L,const char *chunk,size_t size,const char *name) {
    (void)L;assert(!strcmp(name,"=x4lan_hud_boxes") && size==strlen(chunk));++thb.loads;
    thb_value v={thb.load_fails?THB_STR:THB_FUNC,NULL,0,thb.load_fails?"syntax":NULL,3};thb_push(v);return thb.load_fails?3:0;
}
static int thb_pcall(lua_State *L,int args,int results,int handler) {
    (void)L;assert(!args && !handler && thb_at(-1)->kind==THB_FUNC);const int tag=thb_at(-1)->tag;thb.top--;
    if(tag==3) {   /* the chunk: X4LAN_BOXES and the marker into its environment */
        assert(!results);++thb.chunk_runs;
        if(thb.chunk_fails) {thb_value e={THB_STR,NULL,0,"x4lan_hud_boxes:2: attempt to index a nil value",0};thb_push(e);return 2;}
        thb_put(thb.env,"X4LAN_BOXES",thb_boxes_fn);thb_value one={THB_NUM,NULL,1,NULL,0};thb_put(thb.env,HBOX_MARKER,one);return 0;
    }
    assert(tag==2 && results==9);++thb.calls;
    if(thb.call_fails) {thb_value e={THB_STR,NULL,0,"x4lan_hud_boxes:9: bad argument",0};thb_push(e);return 2;}
    for(unsigned i=0;i<9;i++) {thb_value v={THB_NUM,NULL,thb.results[i],NULL,0};thb_push(v);}
    return 0;
}
static const char *thb_tolstring(lua_State *L,int index,size_t *n) {(void)L;const char *t=thb_at(index)->text;if(n) *n=t?strlen(t):0;return t;}
static const char *thb_getupvalue(lua_State *L,int index,int n) {
    (void)L;assert(thb_at(index)->kind==THB_FUNC && n>=1);
    if((unsigned)n>thb.ups) return NULL;
    thb_push(thb.upvalues[n-1]);return thb.upnames[n-1];
}
static void thb_setfield(lua_State *L,int index,const char *key) {(void)L;thb_value t=*thb_at(index);assert(t.kind==THB_TABLE);thb_put(t.table,key,*thb_at(-1));thb.top--;}
static int thb_ref(lua_State *L,int t) {(void)L;assert(t==HBOX_REGISTRY && thb_at(-1)->tag==2);thb.top--;++thb.refs;return 7;}
static double thb_tonumber(lua_State *L,int index) {(void)L;return thb_at(index)->num;}
static void test_hud_boxes(void) {
    const __typeof__(pcol_lua) saved_pcol=pcol_lua;const int saved_armed=pcol_armed,saved_installed=pcol_elapsed_installed,saved_uirh=uirh_patched;
    const DWORD saved_ui=ui_thread;const uint64_t saved_issued=stats.issued;
    pcol_lua.gettop=thb_gettop;pcol_lua.settop=thb_settop;pcol_lua.getstack=thb_getstack;pcol_lua.getinfo=thb_getinfo;pcol_lua.getfenv=thb_getfenv;
    pcol_lua.setfenv=thb_setfenv;pcol_lua.getfield=thb_getfield;pcol_lua.type=thb_type;pcol_lua.pushvalue=thb_pushvalue;pcol_lua.rawgeti=thb_rawgeti;
    pcol_lua.loadbuffer=thb_loadbuffer;pcol_lua.pcall=thb_pcall;pcol_lua.tolstring=thb_tolstring;
    hbox_lua.getupvalue=thb_getupvalue;hbox_lua.setfield=thb_setfield;hbox_lua.ref=thb_ref;hbox_lua.tonumber=thb_tonumber;
    static const char chunk[]="X4LAN_BOXES=function() return 0,0,0 end X4LAN_HBOX=1";
    const char *why;
    /* Refused without the colours' getElapsedTime hook, without the marker in the chunk. */
    pcol_armed=0;pcol_elapsed_installed=0;assert(!hbox_arm(chunk,strlen(chunk),&why) && !strcmp(why,"needs_player_colours"));
    pcol_armed=1;pcol_elapsed_installed=1;assert(!hbox_arm("return 1",8,&why) && !strcmp(why,"chunk"));
    assert(hbox_arm(chunk,strlen(chunk),&why) && hbox_armed);
    /* The target system's environment (config.relationColor), its onUpdate's upvalues: config, private with its list. */
    static thb_table env,config,colours,priv,list,other_env;
    memset(&thb,0,sizeof(thb));memset(&env,0,sizeof(env));memset(&config,0,sizeof(config));memset(&colours,0,sizeof(colours));
    memset(&priv,0,sizeof(priv));memset(&list,0,sizeof(list));memset(&other_env,0,sizeof(other_env));
    thb_value t={THB_TABLE,NULL,0,NULL,0};
    t.table=&colours;thb_put(&config,"relationColor",t);t.table=&config;thb_put(&env,"config",t);t.table=&list;thb_put(&priv,"targetElements",t);
    lua_State *L=(lua_State*)(void*)&thb;ui_thread=GetCurrentThreadId();uirh_patched=1;stats.issued=100;
    /* Another script's call (no relationColor): nothing. */
    thb.env=&other_env;hbox_note(L);assert(!hbox_injected && !thb.loads && thb.top==0);
    /* The target system, but a caller without 'private' (another of its functions): nothing. */
    thb.env=&env;thb.ups=1;thb.upnames[0]="config";thb.upvalues[0].kind=THB_TABLE;thb.upvalues[0].table=&config;
    hbox_note(L);assert(!hbox_injected && !thb.loads && thb.top==0);
    /* Its onUpdate: private into the environment, the chunk run there once, X4LAN_BOXES in the registry. */
    thb.ups=2;thb.upnames[1]="private";thb.upvalues[1].kind=THB_TABLE;thb.upvalues[1].table=&priv;
    hbox_note(L);
    assert(hbox_injected==1 && thb.loads==1 && thb.chunk_runs==1 && thb.refs==1 && hbox_ref==7 && hbox_L==L && thb.top==0);
    assert(thb_get(&env,"X4LAN_BOX_PRIVATE").table==&priv && hbox_seen_tick==100);
    stats.issued=101;hbox_note(L);assert(hbox_injected==1 && thb.loads==1 && hbox_seen_tick==101);   /* later calls: seen */
    /* Frames: called with the drawn state in place; the stats noted. */
    thb.results[0]=3;thb.results[1]=45;thb.results[2]=30;thb.results[3]=1;thb.results[4]=4;thb.results[5]=2;
    thb.results[6]=5;thb.results[7]=2;thb.results[8]=1;
    hbox_frame();assert(hbox_calls==1 && thb.calls==1 && hbox_moved==3 && hbox_max==30 && hbox_moves_big==1 && thb.top==0);
    stats.issued=102;hbox_frame();assert(hbox_calls==2);                                  /* seen in the last step: still live */
    stats.issued=103;hbox_frame();assert(hbox_calls==2 && hbox_stale==1);                 /* not seen for two steps: not called */
    stats.issued=101;uirh_patched=0;hbox_frame();assert(hbox_calls==2 && hbox_unheld==1); /* reloads not held: never */
    uirh_patched=1;ui_thread=GetCurrentThreadId()+1;hbox_frame();assert(hbox_calls==2 && hbox_thread==1);
    ui_thread=GetCurrentThreadId();
    /* A failing call turns it off for the session (the step's placement stays X4's). */
    thb.call_fails=1;hbox_frame();assert(hbox_off && !strcmp(hbox_why,"call") && strstr(hbox_error,"bad argument") && thb.top==0);
    thb.call_fails=0;hbox_frame();assert(hbox_calls==2 && thb.calls==3);
    char out[512];assert(hbox_status(out,sizeof(out))>0 && strstr(out,"off=1 why=call") && strstr(out," moved=6 ") && strstr(out," jitter=2/2/2") &&
           strstr(out," links=10/4/2"));
    /* A chunk that fails: off at once, nothing kept. */
    hbox_restore();assert(hbox_arm(chunk,strlen(chunk),&why));memset(&env,0,sizeof(env));t.table=&config;thb_put(&env,"config",t);
    thb.chunk_fails=1;hbox_note(L);assert(hbox_off && !strcmp(hbox_why,"chunk") && hbox_ref==HBOX_NOREF && thb.top==0);
    hbox_restore();assert(!hbox_armed && hbox_ref==HBOX_NOREF);
    memset(&hbox_lua,0,sizeof(hbox_lua));pcol_lua=saved_pcol;pcol_armed=saved_armed;pcol_elapsed_installed=saved_installed;uirh_patched=saved_uirh;
    ui_thread=saved_ui;stats.issued=saved_issued;
    hbox_injected=hbox_notes=hbox_frames=hbox_calls=hbox_thread=hbox_stale=hbox_unheld=hbox_moved=hbox_moves_big=hbox_jitter_n=hbox_links_up=hbox_links_down=hbox_links_back=0;hbox_sum=hbox_max=hbox_last_max=hbox_jitter_sq=hbox_jitter_max=0;
    hbox_off=0;hbox_why="-";hbox_error[0]=0;
    puts("hud boxes target system find/inject once/registry/frame conditions/failures tests PASS");
}
