static DWORD64 *unwind_fast_at(CONTEXT *c, unsigned i) {
    switch (i) {
        case 0:
            return &c->Rbx;
        case 1:
            return &c->Rbp;
        case 2:
            return &c->Rsi;
        case 3:
            return &c->Rdi;
        case 4:
            return &c->R12;
        case 5:
            return &c->R13;
        case 6:
            return &c->R14;
        default:
            return &c->R15;
    }
}
static void unwind_own_prepare(void) {
    if (InterlockedCompareExchange(&unwind_own_state, 3, 0) != 0) {
        return;
    }
    MEMORY_BASIC_INFORMATION m;
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    if (VirtualQuery((const void *)(uintptr_t)unwind_own_prepare, &m, sizeof(m)) && m.AllocationBase &&
        read_local(m.AllocationBase, &dos, sizeof(dos)) && dos.e_magic == IMAGE_DOS_SIGNATURE &&
        read_local((const unsigned char *)m.AllocationBase + dos.e_lfanew, &nt, sizeof(nt)) &&
        nt.Signature == IMAGE_NT_SIGNATURE) {
        unwind_own_base = (DWORD64)(uintptr_t)m.AllocationBase;
        unwind_own_span = nt.OptionalHeader.SizeOfImage;
        MemoryBarrier();
        InterlockedExchange(&unwind_own_state, 1);
    } else {
        InterlockedExchange(&unwind_own_state, 2);
    }
}
