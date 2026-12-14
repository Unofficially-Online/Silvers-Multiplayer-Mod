/* The policy sees the same caller as the original WINAPI entry. Its contract is shared with the C check. */
typedef BOOL cprot_policy(LPVOID address, SIZE_T size, DWORD protect, PDWORD old, uintptr_t caller);
#ifdef X4MP_RUST_CODE_PROTECT
static cprot_policy cprot_apply;
#else
extern cprot_policy cprot_apply;
#endif

/* Called before the unit replaces VirtualProtect. Preserve a test's underlying function. */
static BOOL cprot_passthrough(LPVOID address, SIZE_T size, DWORD protect, PDWORD old) {
    return (VirtualProtect)(address, size, protect, old);
}

static int cprot_query(uintptr_t page, DWORD *protect, uintptr_t *end) {
    MEMORY_BASIC_INFORMATION m;
    if (VirtualQuery((const void *)page, &m, sizeof(m)) != sizeof(m) || m.State != MEM_COMMIT) {
        return 0;
    }
    *protect = m.Protect;
    *end = (uintptr_t)m.BaseAddress + m.RegionSize;
    return 1;
}

static uintptr_t cprot_module(uintptr_t address, char *path, DWORD *length) {
    HMODULE module = NULL;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)(void *)address, &module) ||
        !module) {
        return 0;
    }
    *length = GetModuleFileNameA(module, path, MAX_PATH);
    return (uintptr_t)module;
}
