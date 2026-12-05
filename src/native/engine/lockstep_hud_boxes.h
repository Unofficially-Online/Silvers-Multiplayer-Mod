/* The HUD's boxes around ships in every drawn frame (native_gate_hud_boxes, a session default with native_gate_player_colours;
 * Windows gate; presentation only, client local).
 *
 * The user (1 Dec, 0.24): "make the ship icons render faster than 30 fps, especially when the ship is moving or rotating",
 * mainly "the square boxes around them". The boxes are the target system's (ui/core/lua/targetsystem.lua, in its own Anark
 * Lua state): its onUpdate runs in VBI slot 6 once a step and places every connected target element at its target's
 * projection (getTargetElementPosition: GetUIElementRectangleScreenPosition for a box, GetUIElementScreenPosition for an
 * icon; updateElementPosition / updateRectangleElements: the Anark elements' position attributes). The midstep frame and the
 * render-only frames run slot 10 only, so between two steps every box stayed where the step put it while the ships it
 * frames, and the camera, moved on in the picture (own_predict_hud only chooses the camera that one placement uses).
 *
 * Here, in every slot 10 call (pres_render_call: inside the presentation scope when there is one, with the drawn poses
 * and the camera in place, right before X4's own slot 10), the gate calls X4LAN_BOXES in the target system's environment:
 * each connected target element on screen goes to its target's projection in that frame and its box corners to that frame's
 * box size (K.hud_boxes_chunk, native_gate_ui_replay_core.lua). The same call measures, for the biggest box on screen (the
 * nearest large ship), the change of its screen motion from one frame to the next: jitter=n/rms/max (screen units), the
 * stutter of a nearby ship against the turning camera (user, 1 Dec: 'close to another ship, when I turn my ship'). Only the position attributes the script itself sets every
 * step; no state, mode, slide, relation or text. Nothing the simulation reads: the projections read the view caches and
 * the camera bank, and the Anark attributes are the HUD's.
 *
 * The target system's Lua: the getElapsedTime hook (lockstep_player_colours.h; the first call of the script's onUpdate)
 * passes its caller here. A caller whose environment is a target system's (config.relationColor is a table) and which has an
 * upvalue named 'private' holding the target element list is the onUpdate: that table goes into the environment as
 * X4LAN_BOX_PRIVATE, the chunk runs there once, and X4LAN_BOXES is kept in the Lua registry. Every later getElapsedTime call
 * of that Lua state notes the step it was seen in.
 * A frame calls it only on the UI thread, while UI reloads are held (lockstep_ui_reload_hold.h) and while the state was seen
 * in this or the last step. A chunk or a call that fails turns the module off for the session (why=chunk / why=call; X4's own
 * placement once a step stays). Status HUD_BOXES; its links=up/down/back count the objects that got a target element, lost
 * theirs, and got it back within 60 calls (a measurement of icons that pop).
 *
 * The state's end. Held reloads are not the only end of that Lua state: X4 makes every Anark Lua state with luaL_newstate
 * and ends it with lua_close (its one call, 13a003f, beside getElapsedTime's module), and leaving the game (the Escape
 * menu's Exit to main menu or Quit: QuitModule / QuitGame, then the menu's cleanup asks Unpause) ends the target system's
 * presentation and its state while frames still run. Live, 3 Dec (0.25.2, a player 2 leaving the game): 'Unpause
 * blocked', then the next frame's hbox_frame called lua_gettop on the closed state's unmapped memory and X4 ended with
 * 0xC0000005 (CRASH_FIRST_CHANCE_OUTSIDE lua51_64.dll+4c3b0 < hbox_frame < pres_render_call, outside any presentation
 * scope: no handler). So the injection also leaves a sentinel in the state's registry (HBOX_SENTINEL): a userdata whose
 * metatable's __gc forgets the state (hbox_L, the reference) when the generation it carries is the current one; lua_close
 * runs every such finalizer before it frees anything, on the thread that closes it (X4's UI thread, the frames' own). A
 * later injection (a new arm in the same state) replaces it, and the old one's __gc, whenever it runs, is not the current
 * generation. The gate is pinned in the process (start_gate), so the finalizer's code outlives every state. Status closed=:
 * how many states ended under the module. Before every call the frame also reads the state's head (read_local): a state
 * gone without its finalizer (never seen) turns the module off (why=gone) instead of a call into freed memory. */
#define HBOX_MARKER "X4LAN_HBOX"
#define HBOX_SENTINEL "X4LAN_HBOX_STATE"
#define HBOX_CHUNK_MAX 8192u
#define HBOX_REGISTRY (-10000)            /* LUA_REGISTRYINDEX (Lua 5.1) */
#define HBOX_NOREF (-2)
#define HBOX_TFUNCTION 6
#define HBOX_STATE_HEAD 0x30u             /* LuaJIT's lua_State up to its top (GC64: base +0x20, top +0x28): what gettop reads */
static struct {
    const char *(*getupvalue)(lua_State *,int,int);void (*setfield)(lua_State *,int,const char *);int (*ref)(lua_State *,int);
    double (*tonumber)(lua_State *,int);
    void *(*newuserdata)(lua_State *,size_t);void (*createtable)(lua_State *,int,int);void (*pushcclosure)(lua_State *,int (*)(lua_State *),int);
    int (*setmetatable)(lua_State *,int);void *(*touserdata)(lua_State *,int);int (*cpcall)(lua_State *,int (*)(lua_State *),void *);
} hbox_lua;
static int hbox_armed,hbox_off,hbox_ref=HBOX_NOREF;
static lua_State *hbox_L;
static uint64_t hbox_generation;   /* the sentinel of the current state carries this */
static uint64_t hbox_closed,hbox_gone;
static uint64_t hbox_seen_tick,hbox_injected,hbox_notes,hbox_frames,hbox_calls,hbox_thread,hbox_stale,hbox_unheld,hbox_moved,hbox_moves_big;
static double hbox_sum,hbox_max,hbox_last_max,hbox_jitter_sq,hbox_jitter_max;static uint64_t hbox_jitter_n;
static uint64_t hbox_links_up,hbox_links_down,hbox_links_back;   /* the HUD's target elements by object: got, lost, back soon */
static char hbox_chunk[HBOX_CHUNK_MAX];static size_t hbox_chunk_size;
static const char *hbox_why="-";static char hbox_error[96];
static int hbox_lua_api(void) {
    HMODULE runtime=GetModuleHandleW(L"lua51_64.dll");
    if(hbox_lua.getupvalue) return 1;
    if(!runtime) return 0;
    __typeof__(hbox_lua) api;
#define HBOX_RESOLVE(field,name) api.field=(void*)GetProcAddress(runtime,name);if(!api.field) return 0
    HBOX_RESOLVE(getupvalue,"lua_getupvalue");HBOX_RESOLVE(setfield,"lua_setfield");HBOX_RESOLVE(ref,"luaL_ref");HBOX_RESOLVE(tonumber,"lua_tonumber");
    HBOX_RESOLVE(newuserdata,"lua_newuserdata");HBOX_RESOLVE(createtable,"lua_createtable");HBOX_RESOLVE(pushcclosure,"lua_pushcclosure");
    HBOX_RESOLVE(setmetatable,"lua_setmetatable");HBOX_RESOLVE(touserdata,"lua_touserdata");HBOX_RESOLVE(cpcall,"lua_cpcall");
#undef HBOX_RESOLVE
    hbox_lua=api;return 1;
}
/* The sentinel's __gc: the state it lives in is ending (lua_close) or it was replaced. Only the current one forgets. */
static int hbox_sentinel_gc(lua_State *L) {
    const uint64_t *mark=(const uint64_t*)hbox_lua.touserdata(L,1);
    if(mark && *mark==hbox_generation && hbox_L) {hbox_L=NULL;hbox_ref=HBOX_NOREF;++hbox_closed;}
    return 0;
}
/* Under lua_cpcall (an allocation that fails is an error there, not a jump out of the hook): the userdata with its
 * generation, its metatable with __gc, kept in the registry under HBOX_SENTINEL (a former one there becomes garbage). */
static int hbox_sentinel_make(lua_State *L) {
    const uint64_t *generation=(const uint64_t*)hbox_lua.touserdata(L,1);
    uint64_t *mark=(uint64_t*)hbox_lua.newuserdata(L,sizeof(uint64_t));   /* 2 */
    *mark=generation?*generation:0;
    hbox_lua.createtable(L,0,1);                                           /* 3: its metatable */
    hbox_lua.pushcclosure(L,hbox_sentinel_gc,0);
    hbox_lua.setfield(L,3,"__gc");
    hbox_lua.setmetatable(L,2);
    hbox_lua.setfield(L,HBOX_REGISTRY,HBOX_SENTINEL);                    /* pops the userdata */
    return 0;
}
static void hbox_fail(const char *why,lua_State *L) {
    size_t n=0;const char *text=pcol_lua.tolstring?pcol_lua.tolstring(L,-1,&n):NULL;
    snprintf(hbox_error,sizeof(hbox_error),"%.*s",(int)(n<80?n:80),text?text:"?");
    hbox_off=1;hbox_why=why;
}
/* The getElapsedTime hook's caller (UI thread). Every value it pushes is gone at its return. */
static void hbox_note(lua_State *L) {
    if(!hbox_armed || hbox_off || !L || !pcol_lua.gettop || !hbox_lua.getupvalue) return;
    ++hbox_notes;
    if(L==hbox_L && hbox_ref!=HBOX_NOREF) {hbox_seen_tick=stats.issued;return;}
    pcol_debug ar;const int top=pcol_lua.gettop(L);
    memset(&ar,0,sizeof(ar));
    if(!pcol_lua.getstack(L,1,&ar) || !pcol_lua.getinfo(L,"f",&ar)) {pcol_lua.settop(L,top);return;}   /* top+1: the caller */
    pcol_lua.getfenv(L,top+1);                                                                         /* top+2: its environment */
    int target=0;
    if(pcol_lua.type(L,top+2)==PCOL_LUA_TTABLE) {
        pcol_lua.getfield(L,top+2,"config");
        if(pcol_lua.type(L,-1)==PCOL_LUA_TTABLE) {pcol_lua.getfield(L,-1,"relationColor");target=pcol_lua.type(L,-1)==PCOL_LUA_TTABLE;}
    }
    pcol_lua.settop(L,top+2);
    if(!target) {pcol_lua.settop(L,top);return;}
    /* the caller's upvalue 'private' with its target element list (the onUpdate; other callers have none) */
    int found=0;
    for(int i=1;i<=255 && !found;i++) {
        const char *name=hbox_lua.getupvalue(L,top+1,i);
        if(!name) break;
        if(!strcmp(name,"private") && pcol_lua.type(L,-1)==PCOL_LUA_TTABLE) {
            pcol_lua.getfield(L,-1,"targetElements");
            found=pcol_lua.type(L,-1)==PCOL_LUA_TTABLE;
            pcol_lua.settop(L,top+3);   /* top+3: private */
        }
        if(!found) pcol_lua.settop(L,top+2);
    }
    if(!found) {pcol_lua.settop(L,top);return;}
    hbox_lua.setfield(L,top+2,"X4LAN_BOX_PRIVATE");   /* pops private */
    if(pcol_lua.loadbuffer(L,hbox_chunk,hbox_chunk_size,"=x4lan_hud_boxes")) {hbox_fail("chunk",L);pcol_lua.settop(L,top);return;}
    pcol_lua.pushvalue(L,top+2);pcol_lua.setfenv(L,-2);
    if(pcol_lua.pcall(L,0,0,0)) {hbox_fail("chunk",L);pcol_lua.settop(L,top);return;}
    pcol_lua.getfield(L,top+2,HBOX_MARKER);
    const int marked=pcol_lua.type(L,-1)==PCOL_LUA_TNUMBER;
    pcol_lua.settop(L,top+2);
    pcol_lua.getfield(L,top+2,"X4LAN_BOXES");
    if(!marked || pcol_lua.type(L,-1)!=HBOX_TFUNCTION) {hbox_off=1;hbox_why="marker";pcol_lua.settop(L,top);return;}
    hbox_ref=hbox_lua.ref(L,HBOX_REGISTRY);           /* pops the function */
    pcol_lua.settop(L,top);
    if(hbox_ref<0) {hbox_ref=HBOX_NOREF;hbox_off=1;hbox_why="ref";return;}
    /* the state's end forgets it (above); without the sentinel the state is never kept */
    uint64_t generation=hbox_generation+1;
    if(hbox_lua.cpcall(L,hbox_sentinel_make,&generation)) {hbox_fail("sentinel",L);hbox_ref=HBOX_NOREF;pcol_lua.settop(L,top);return;}
    pcol_lua.settop(L,top);
    hbox_generation=generation;
    hbox_L=L;hbox_seen_tick=stats.issued;++hbox_injected;hbox_why="-";
}
static int hbox_ui_held(void) {return uirh_patched;}   /* lockstep_ui_reload_hold.h: no reload of the UI now */
/* One slot 10 call (pres_render_call, before X4's own): every box to this frame's projection. */
static void hbox_frame(void) {
    if(!hbox_armed || hbox_off || hbox_ref==HBOX_NOREF || !hbox_L) return;
    ++hbox_frames;
    if(GetCurrentThreadId()!=ui_thread) {++hbox_thread;return;}
    if(!hbox_ui_held()) {++hbox_unheld;return;}
    if(stats.issued>hbox_seen_tick+1) {++hbox_stale;return;}
    lua_State *L=hbox_L;unsigned char head[HBOX_STATE_HEAD];
    if(!read_local(L,head,sizeof(head))) {++hbox_gone;hbox_L=NULL;hbox_ref=HBOX_NOREF;hbox_off=1;hbox_why="gone";return;}
    const int top=pcol_lua.gettop(L);
    pcol_lua.rawgeti(L,HBOX_REGISTRY,hbox_ref);
    if(pcol_lua.pcall(L,0,9,0)) {hbox_fail("call",L);pcol_lua.settop(L,top);return;}
    const double n=hbox_lua.tonumber(L,-9),sum=hbox_lua.tonumber(L,-8),max=hbox_lua.tonumber(L,-7);
    const double jn=hbox_lua.tonumber(L,-6),jsq=hbox_lua.tonumber(L,-5),jmax=hbox_lua.tonumber(L,-4);
    const double up=hbox_lua.tonumber(L,-3),down=hbox_lua.tonumber(L,-2),back=hbox_lua.tonumber(L,-1);
    if(isfinite(up) && up>0) hbox_links_up+=(uint64_t)up;
    if(isfinite(down) && down>0) hbox_links_down+=(uint64_t)down;
    if(isfinite(back) && back>0) hbox_links_back+=(uint64_t)back;
    pcol_lua.settop(L,top);
    ++hbox_calls;
    if(isfinite(n) && n>0) hbox_moved+=(uint64_t)n;
    if(isfinite(sum) && sum>0) hbox_sum+=sum;
    if(isfinite(max)) {hbox_last_max=max;if(max>hbox_max) hbox_max=max;if(max>10.0) ++hbox_moves_big;}
    if(isfinite(jn) && jn>0 && isfinite(jsq)) {hbox_jitter_n+=(uint64_t)jn;hbox_jitter_sq+=jsq;if(isfinite(jmax) && jmax>hbox_jitter_max) hbox_jitter_max=jmax;}
}
/* gate.hud_boxes(1, chunk): after gate.player_colours (its getElapsedTime hook); 1, or 0 and why. */
static int hbox_arm(const char *chunk,size_t size,const char **why) {
    *why="-";
    if(hbox_armed) return 1;
    if(!pcol_armed || !pcol_elapsed_installed) {*why="needs_player_colours";return 0;}
    if(!chunk || !size || size>=HBOX_CHUNK_MAX || !strstr(chunk,HBOX_MARKER)) {*why="chunk";return 0;}
    if(!pcol_lua_api() || !hbox_lua_api()) {*why="lua_api";return 0;}
    memcpy(hbox_chunk,chunk,size);hbox_chunk[size]=0;hbox_chunk_size=size;
    hbox_off=0;hbox_ref=HBOX_NOREF;hbox_L=NULL;hbox_why="-";hbox_armed=1;return 1;
}
static void hbox_restore(void) {hbox_armed=0;hbox_ref=HBOX_NOREF;hbox_L=NULL;}
static int hbox_status(char *out,size_t cap) {
    return snprintf(out,cap,"armed=%d off=%d why=%s error=%s injected=%llu closed=%llu gone=%llu notes=%llu seen=%llu frames=%llu calls=%llu thread=%llu stale=%llu "
        "unheld=%llu moved=%llu move_mean=%.3g move_max=%.3g move_last_max=%.3g big=%llu jitter=%llu/%.3g/%.3g links=%llu/%llu/%llu",hbox_armed,hbox_off,hbox_why,hbox_error[0]?hbox_error:"-",
        (unsigned long long)hbox_injected,(unsigned long long)hbox_closed,(unsigned long long)hbox_gone,(unsigned long long)hbox_notes,(unsigned long long)hbox_seen_tick,(unsigned long long)hbox_frames,
        (unsigned long long)hbox_calls,(unsigned long long)hbox_thread,(unsigned long long)hbox_stale,(unsigned long long)hbox_unheld,
        (unsigned long long)hbox_moved,hbox_moved?hbox_sum/(double)hbox_moved:0.0,hbox_max,hbox_last_max,(unsigned long long)hbox_moves_big,
        (unsigned long long)hbox_jitter_n,hbox_jitter_n?sqrt(hbox_jitter_sq/(double)hbox_jitter_n):0.0,hbox_jitter_max,
        (unsigned long long)hbox_links_up,(unsigned long long)hbox_links_down,(unsigned long long)hbox_links_back);
}
static int lua_hud_boxes(lua_State *L) {
    size_t size=0;const char *chunk=p_lua_tolstring(L,2,&size),*why="ui";
    const int ok=p_lua_tonumber(L,1)==1.0 && accept_ui() && hbox_arm(chunk,size,&why);
    p_lua_pushnumber(L,ok);
    if(ok) return 1;
    p_lua_pushlstring(L,why,strlen(why));return 2;
}
static int lua_hud_boxes_status(lua_State *L) {char out[512];int n=hbox_status(out,sizeof(out));p_lua_pushlstring(L,out,(size_t)(n>0?n:0));return 1;}
