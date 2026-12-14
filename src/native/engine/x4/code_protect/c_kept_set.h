static BOOL cprot_set(uintptr_t page, DWORD protect) {
    DWORD ignored;
    return (VirtualProtect)((void *)page, 1, protect, &ignored);
}
