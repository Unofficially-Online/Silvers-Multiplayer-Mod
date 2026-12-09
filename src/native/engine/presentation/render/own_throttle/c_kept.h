/* Own throttle, part (kept in C: X4's Lua API by name): GetPlayerSpeed's entry; the hook, its page,
 * install. */

/* ---- GetPlayerSpeed's entry: the HUD's own call ---- */

/* LuaJIT calls it as a lua_CFunction on the UI thread; it pushes eight answers (or none without a ship). */
static int othr_speed_hook(lua_State *L) {
    const int n = othr_speed_original(L);
    ++othr_hook_calls;
    if (n != 8 || !othr_lua_gettop || !othr_lua_toboolean || !othr_lua_replace || !othr_lua_pushboolean) {
        ++othr_hook_short;
        return n;
    }
    if (GetCurrentThreadId() != ui_thread) {
        ++othr_hook_thread;
        return n;
    }
    const int top = othr_lua_gettop(L);
    if (top < 8) {
        ++othr_hook_short;
        return n;
    }
    const int at = top - 7; /* actual, targeted, m/s, boosting, travel, then three of match speed */
    double in[5], out[5];
    in[0] = p_lua_tonumber(L, at);
    in[1] = p_lua_tonumber(L, at + 1);
    in[2] = p_lua_tonumber(L, at + 2);
    in[3] = othr_lua_toboolean(L, at + 3) != 0;
    in[4] = othr_lua_toboolean(L, at + 4) != 0;
    if (!othr_speed(in, out)) {
        return n;
    }
    for (int i = 0; i < 3; i++) {
        if (out[i] != in[i]) {
            p_lua_pushnumber(L, out[i]);
            othr_lua_replace(L, at + i);
        }
    }
    for (int i = 3; i < 5; i++) {
        if (out[i] != in[i]) {
            othr_lua_pushboolean(L, out[i] != 0.0);
            othr_lua_replace(L, at + i);
        }
    }
    return n;
}
/* A page within a rel32's reach of GetPlayerSpeed's entry. */
static unsigned char *othr_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4B(pnat_base, OTHR_SPEED_RVA)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), OTHR_PAGE,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            const intptr_t a = (intptr_t)p - (intptr_t)(X4B(pnat_base, OTHR_SPEED_RVA));
            if (a > INT32_MIN + 0x10000 && a < INT32_MAX - 0x10000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
/* The page: the trampoline (the prologue, then back to the entry's seventh byte) and at OTHR_STUB the jump
 * the entry takes. */
static void othr_write_page(unsigned char *p) {
    memset(p, 0xcc, 0x40);
    memcpy(p, othr_speed_bytes, OTHR_SPEED_PROLOGUE);
    pview_abs_jump(p + OTHR_SPEED_PROLOGUE, X4B(pnat_base, OTHR_SPEED_RVA) + OTHR_SPEED_PROLOGUE);
    pview_abs_jump(p + OTHR_STUB, (void *)othr_speed_hook);
}
/* Installed at the arm (UI thread: nothing else runs GetPlayerSpeed), the session's end takes it out. */
static int othr_hook_install(const char **why) {
    *why = "-";
    if (othr_hooked) {
        return 1;
    }
    if (!othr_lua_gettop) {
        HMODULE runtime = GetModuleHandleW(L"lua51_64.dll");
        if (runtime) {
            othr_lua_gettop = (void *)GetProcAddress(runtime, "lua_gettop");
            othr_lua_toboolean = (void *)GetProcAddress(runtime, "lua_toboolean");
            othr_lua_replace = (void *)GetProcAddress(runtime, "lua_replace");
            othr_lua_pushboolean = (void *)GetProcAddress(runtime, "lua_pushboolean");
        }
    }
    if (!othr_lua_gettop || !othr_lua_toboolean || !othr_lua_replace || !othr_lua_pushboolean) {
        *why = "lua_api";
        return 0;
    }
    if (!othr_pins() || memcmp(X4B(pnat_base, OTHR_SPEED_RVA), othr_speed_bytes, OTHR_SPEED_PROLOGUE)) {
        *why = "entry";
        return 0;
    }
    if (!othr_page && !(othr_page = othr_alloc_page())) {
        *why = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(othr_page, OTHR_PAGE, PAGE_READWRITE, &old)) {
        *why = "page";
        return 0;
    }
    othr_write_page(othr_page);
    if (!VirtualProtect(othr_page, OTHR_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        *why = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), othr_page, OTHR_PAGE);
    othr_speed_original = (int (*)(lua_State *))othr_page;
    const int32_t rel =
            (int32_t)((intptr_t)(othr_page + OTHR_STUB) - (intptr_t)(X4B(pnat_base, OTHR_SPEED_RVA) + 5));
    othr_patched[0] = 0xe9;
    memcpy(othr_patched + 1, &rel, 4);
    if (!pview_cas(OTHR_SPEED_RVA, othr_speed_bytes, othr_patched, 5)) {
        *why = "patch";
        return 0;
    }
    othr_hooked = 1;
    othr_hook_restored = 0;
    return 1;
}
/* X4's entry back, by compare-and-swap. */
static void othr_hook_uninstall(void) {
    if (!othr_hooked) {
        return;
    }
    if (pview_cas(OTHR_SPEED_RVA, othr_patched, othr_speed_bytes, 5)) {
        othr_hooked = 0;
        othr_hook_restored = 1;
    } else {
        othr_hook_restored = !memcmp(X4B(pnat_base, OTHR_SPEED_RVA), othr_speed_bytes,
                                     5); /* someone else's bytes: leave them */
    }
}
