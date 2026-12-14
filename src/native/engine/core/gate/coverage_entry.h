/* Gate, part: function coverage, the Windows side: a foreign entry (X4.exe on disk against memory),
 * before diagnostics/census/coverage.h. */
/* int3 marks taken by a first vectored handler; the list is coverage.txt next to this DLL (image RVAs).
 * The marked pages are writable while the window lasts. */
static int cov_page_open(uintptr_t address);
/* An entry is foreign when its first 16 bytes differ from X4.exe on disk: some hook patched it.
 * The file is opened once, on the MoveWorker at the window's first tick. */
#ifndef X4MP_RUST_GATE /* this part's C; Rust: src/native/rust/engine (entries_compare) */
static int win_cov_entry_foreign(uintptr_t address) {
    if (cov_file == INVALID_HANDLE_VALUE) {
        WCHAR path[32768];
        DWORD n = GetModuleFileNameW(NULL, path, 32768);
        if (!n || n >= 32768) {
            return 1;
        }
        cov_file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, NULL);
        if (cov_file == INVALID_HANDLE_VALUE) {
            return 1;
        }
    }
    const IMAGE_NT_HEADERS64 *nt =
            (const IMAGE_NT_HEADERS64 *)(X4P(((const IMAGE_DOS_HEADER *)image)->e_lfanew));
    const IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    const uint32_t rva = (uint32_t)(address - (uintptr_t)image);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if (rva < sec[i].VirtualAddress || rva + 16u > sec[i].VirtualAddress + sec[i].SizeOfRawData) {
            continue;
        }
        OVERLAPPED at;
        memset(&at, 0, sizeof(at));
        at.Offset = rva - sec[i].VirtualAddress + sec[i].PointerToRawData;
        unsigned char disk[16];
        DWORD got = 0;
        if (!ReadFile(cov_file, disk, sizeof(disk), &got, &at) || got != sizeof(disk)) {
            return 1;
        }
        return memcmp(disk, (const void *)address, sizeof(disk)) != 0;
    }
    return 1;
}
#endif
#define COV_ENTRY_FOREIGN(address) win_cov_entry_foreign(address)
