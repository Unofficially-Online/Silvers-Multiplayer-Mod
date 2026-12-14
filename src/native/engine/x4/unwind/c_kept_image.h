static void unwind_x4_prepare(void) {
    if (InterlockedCompareExchange(&unwind_x4_state, 3, 0) != 0) {
        return;
    }
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    unsigned count = 0;
    const unsigned char *base = image;
    const RUNTIME_FUNCTION *t = NULL;
    if (base && read_local(base, &dos, sizeof(dos)) && dos.e_magic == IMAGE_DOS_SIGNATURE &&
        read_local(base + dos.e_lfanew, &nt, sizeof(nt)) && nt.Signature == IMAGE_NT_SIGNATURE &&
        (t = unwind_image_table(base, &count)) != NULL && count) {
        unwind_x4_table = t;
        unwind_x4_count = count;
        unwind_x4_base = (DWORD64)(uintptr_t)base;
        unwind_x4_span = nt.OptionalHeader.SizeOfImage;
        MemoryBarrier();
        InterlockedExchange(&unwind_x4_state, 1);
    } else {
        InterlockedExchange(&unwind_x4_state, 2);
    }
}
