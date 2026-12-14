/* UI lazy, kept C part of install.h (the Rust build includes it too): the Lua runtime's range. */
/* Where lua51_64.dll lies: a call with it on the stack comes from the UI. */
static int ul_lua_module(void) {
    HMODULE lua = GetModuleHandleW(L"lua51_64.dll");
    if (!lua) {
        return 0;
    }
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    if (!read_local(lua, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        !read_local((unsigned char *)lua + dos.e_lfanew, &nt, sizeof(nt))) {
        return 0;
    }
    ul_lua_base = (uintptr_t)lua;
    ul_lua_end = ul_lua_base + nt.OptionalHeader.SizeOfImage;
    return 1;
}
