/* Gate, part: function coverage, the Windows side: the image's .text, the marked pages, the vectored
 * handler, coverage.txt. */
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (entries_compare, pages_protect) */
static int cov_in_text(uintptr_t address) {
    if (cov_text_image != image) {
        const IMAGE_NT_HEADERS64 *nt =
                (const IMAGE_NT_HEADERS64 *)(X4P(((const IMAGE_DOS_HEADER *)image)->e_lfanew));
        const IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
        cov_text_lo = cov_text_hi = 0;
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++) {
            if (!memcmp(sec[i].Name, ".text", 6)) {
                cov_text_lo = (uintptr_t)image + sec[i].VirtualAddress;
                cov_text_hi = cov_text_lo + sec[i].Misc.VirtualSize;
                break;
            }
        }
        cov_text_image = image;
    }
    return address >= cov_text_lo && address < cov_text_hi;
}
static void cov_flush(uintptr_t address) {
    FlushInstructionCache(GetCurrentProcess(), (void *)address, 1);
}
static int cov_page_open(uintptr_t address) {
    const uintptr_t page = address & ~(uintptr_t)0xfff;
    DWORD old;
    for (unsigned i = 0; i < cov_page_count; i++) {
        if (cov_pages[i] == page) {
            return 1;
        }
    }
    if (cov_page_count >= COV_PAGES || !VirtualProtect((void *)page, 0x1000, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    cov_pages[cov_page_count] = page;
    cov_page_old[cov_page_count] = old;
    cov_page_count++;
    return 1;
}
static int cov_pages_close(void) {
    int ok = 1;
    DWORD ignored;
    for (unsigned i = 0; i < cov_page_count; i++) {
        if (!VirtualProtect((void *)cov_pages[i], 0x1000, cov_page_old[i], &ignored)) {
            ok = 0;
        }
    }
    cov_page_count = 0;
    return ok;
}
#endif
/* The handler stays C in both builds: it sets the thread's Rip. */
static LONG CALLBACK cov_vectored(PEXCEPTION_POINTERS e) {
    if (e->ExceptionRecord->ExceptionCode == EXCEPTION_BREAKPOINT) {
        const uintptr_t address = (uintptr_t)e->ExceptionRecord->ExceptionAddress;
        if (cov_trap(address)) {
            e->ContextRecord->Rip = address;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
static int cov_install_handler(void) {
    if (!cov_veh) {
        cov_veh = AddVectoredExceptionHandler(1, cov_vectored);
    }
    return cov_veh != NULL;
}
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (list_load) */
/* coverage.txt next to this DLL. */
static int cov_load(void) {
    HMODULE module = NULL;
    WCHAR path[MAX_PATH + 16];
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)(void *)cov_load, &module)) {
        return 0;
    }
    DWORD n = GetModuleFileNameW(module, path, MAX_PATH);
    if (!n || n >= MAX_PATH) {
        return 0;
    }
    while (n && path[n - 1] != (WCHAR)0x5c && path[n - 1] != L'/') {
        n--; /* 0x5c: backslash */
    }
    static const WCHAR name[] = L"coverage.txt";
    memcpy(path + n, name, sizeof(name));
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                           NULL);
    if (f == INVALID_HANDLE_VALUE) {
        return 0;
    }
    static char text[COV_MAX * 20];
    DWORD got = 0;
    BOOL ok = ReadFile(f, text, sizeof(text), &got, NULL);
    LARGE_INTEGER size;
    BOOL sized = GetFileSizeEx(f, &size);
    CloseHandle(f);
    return ok && sized && size.QuadPart == (LONGLONG)got && cov_load_text(text, got);
}
#endif
