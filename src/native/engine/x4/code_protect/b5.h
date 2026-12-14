/* Bind the unit's original protection routine before the macro redirects subsequent calls. */
typedef BOOL(WINAPI *cprot_protect_fn)(LPVOID, SIZE_T, DWORD, PDWORD);
void x4b5_enter(SRWLOCK *lock, volatile DWORD *owner, unsigned *depth);
void x4b5_leave(SRWLOCK *lock, volatile DWORD *owner, unsigned *depth);
BOOL x4b5_passthrough(cprot_protect_fn apply, LPVOID address, SIZE_T size, DWORD protect, PDWORD old);
BOOL x4b5_set(cprot_protect_fn apply, uintptr_t page, DWORD protect);
int cprot_query(uintptr_t page, DWORD *protect, uintptr_t *end);
uintptr_t cprot_module(uintptr_t address, char *path, DWORD *length);
BOOL WINAPI code_protect(LPVOID address, SIZE_T size, DWORD protect, PDWORD old);

static void cprot_enter(void) {
    x4b5_enter(&cprot_lock, &cprot_owner, &cprot_depth);
}
static void cprot_leave(void) {
    x4b5_leave(&cprot_lock, &cprot_owner, &cprot_depth);
}
static BOOL cprot_passthrough(LPVOID address, SIZE_T size, DWORD protect, PDWORD old) {
    return x4b5_passthrough((VirtualProtect), address, size, protect, old);
}
static BOOL cprot_set(uintptr_t page, DWORD protect) {
    return x4b5_set((VirtualProtect), page, protect);
}
