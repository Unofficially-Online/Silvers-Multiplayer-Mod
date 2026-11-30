/* The chat key for the UI (tools/dev/native_gate_chat.lua): X4's UI Lua cannot call user32 (its ffi.C namespace is
 * X4.exe's exports only, live 27 Nov: the chat's GetAsyncKeyState never resolved), so the gate reads the key for it.
 * Read only, operating-system state only: no hook, no engine access, nothing that reaches the simulation.
 *   gate.ui_key(vk)            GetAsyncKeyState(vk) as a number (bit 15 held, bit 0 pressed since the last read), 0
 *                              while another process has the foreground window (two X4 windows on one PC: only the
 *                              one the person types into reacts), nil for a key outside 1..254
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
static int lua_ui_key_map(lua_State *L) {
    double code=p_lua_tonumber(L,1),map=p_lua_tonumber(L,2);
    if(code<0 || code>0xffff || (map!=1 && map!=2)) {p_lua_pushnil(L);return 1;}
    p_lua_pushnumber(L,(double)MapVirtualKeyW((UINT)code,(UINT)map));return 1;
}
