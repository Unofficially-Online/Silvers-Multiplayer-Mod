/* The chat key for the UI (tools/dev/native_gate_chat.lua): X4's UI Lua cannot call user32 (its ffi.C namespace is
 * X4.exe's exports only, live 27 Nov: the chat's GetAsyncKeyState never resolved), so the gate reads the key for it.
 * Read only, operating-system state only: no hook, no engine access, nothing that reaches the simulation.
 *   gate.ui_key(vk)            GetAsyncKeyState(vk) as a number (bit 15 held, bit 0 pressed since the last read), 0
 *                              while another process has the foreground window (two X4 windows on one PC: only the
 *                              one the person types into reacts), nil for a key outside 1..254
 *   gate.ui_foreground()       1 while this process has the foreground window, else 0
 *   gate.ui_key_map(code, map) MapVirtualKeyW(code, map): 1 a scan code to its virtual key on this keyboard layout
 *                              (the '/' key at scan code 0x35 on any layout), 2 a virtual key to its character */
typedef SHORT (WINAPI *ui_key_fn)(int);
static ui_key_fn ui_key_override;      /* tests only: replaces GetAsyncKeyState */
static int ui_key_foreground_override; /* tests only: 1 ours, -1 another process's */
static int ui_key_foreground(void) {
    if(ui_key_foreground_override) return ui_key_foreground_override>0;
    HWND window=GetForegroundWindow();DWORD pid=0;
    return window && GetWindowThreadProcessId(window,&pid) && pid==GetCurrentProcessId();
}
/* The key's state for the UI, or -1 for a virtual key outside 1..254. */
static int ui_key_state(int vk) {
    if(vk<1 || vk>254) return -1;
    if(!ui_key_foreground()) return 0;
    return (int)(unsigned short)(ui_key_override?ui_key_override:GetAsyncKeyState)(vk);
}
static int lua_ui_key(lua_State *L) {
    int state=ui_key_state((int)p_lua_tonumber(L,1));
    if(state<0) p_lua_pushnil(L);else p_lua_pushnumber(L,(double)state);
    return 1;
}
/* The cursor's capture for a window that came back to the front (7 Dec hand test: Alt+Tab while the controls came back).
 * X4 sets its cursor mode (hidden, held in the window and its centre for mouse steering, or free) at every input context
 * change, the tail of the context callbacks 0x1252320 / 0x1251fe0, which leaves the cursor free and unclipped while the
 * window is not active; at its own activation (OnAppActivate 0xeb0f0) it sets the mode again only under a flag
 * (0x6cf3071). A context change made while the person was in another window (the controls given back at a load, an
 * undock or a sit-down that ended meanwhile, a menu that closed) so left the mouse dead in flight until the next change.
 * Here, on X4's UI thread (the chat polls gate.ui_foreground), the first poll that finds the window in front again after
 * one that did not runs X4's own refresh of that mode, 0xddb60 (the same evaluation as the callbacks' tail): this client's
 * input object and cursor only, nothing of the simulation. focus_refreshes= counts them. */
static int ui_focus_was=-1;
static volatile LONG64 ui_focus_refreshes;
static void (*ui_focus_reset_test)(void);   /* tests: in place of X4's refresh */
static void ui_focus_note(int front) {
    if(front && !ui_focus_was) {
        if(ui_focus_reset_test) {ui_focus_reset_test();InterlockedIncrement64(&ui_focus_refreshes);}
        else {
            unsigned char *input=NULL;
            if(pnat_base && pnat_fn.steer_reset && read_local(X4B(pnat_base,PNAT_INPUT),(void*)&input,8) && input) {
                pnat_fn.steer_reset((void*)input,0);InterlockedIncrement64(&ui_focus_refreshes);
            }
        }
    }
    ui_focus_was=front?1:0;
}
/* gate.ui_foreground(): 1 while this X4's window is the foreground window (the chat's notice when it is not: 7 Dec
 * hand test, a load that ended with another window in front). */
static int lua_ui_foreground(lua_State *L) {
    const int front=ui_key_foreground();
    ui_focus_note(front);
    p_lua_pushnumber(L,front?1.0:0.0);return 1;
}
static int lua_ui_key_map(lua_State *L) {
    double code=p_lua_tonumber(L,1),map=p_lua_tonumber(L,2);
    if(code<0 || code>0xffff || (map!=1 && map!=2)) {p_lua_pushnil(L);return 1;}
    p_lua_pushnumber(L,(double)MapVirtualKeyW((UINT)code,(UINT)map));return 1;
}
