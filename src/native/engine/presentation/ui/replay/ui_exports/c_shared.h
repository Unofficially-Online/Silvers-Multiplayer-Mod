/* UI exports, C in both builds: the export directory, executable RVAs and one table entry's write (the
 * userdata view, session/userdata.h, uses them too). */

/* ---- The export table ---- */

/* The export directory of `base` (an image in memory): functions, names, ordinals, count; 0 if malformed. */
static int ux_directory(unsigned char *base, size_t size, uint32_t **functions, uint32_t **names,
                        uint16_t **ordinals, uint32_t *count, uint32_t *nfunctions) {
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (size < sizeof(*dos) || dos->e_magic != IMAGE_DOS_SIGNATURE ||
        (uint32_t)dos->e_lfanew > size - sizeof(IMAGE_NT_HEADERS64)) {
        return 0;
    }
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(base + dos->e_lfanew);
    IMAGE_DATA_DIRECTORY d = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!d.VirtualAddress || d.Size < sizeof(IMAGE_EXPORT_DIRECTORY) ||
        d.VirtualAddress > size - sizeof(IMAGE_EXPORT_DIRECTORY)) {
        return 0;
    }
    IMAGE_EXPORT_DIRECTORY *e = (IMAGE_EXPORT_DIRECTORY *)(base + d.VirtualAddress);
    if (e->AddressOfFunctions > size || e->AddressOfNames > size || e->AddressOfNameOrdinals > size ||
        (uint64_t)e->NumberOfFunctions * 4 > size - e->AddressOfFunctions ||
        (uint64_t)e->NumberOfNames * 4 > size - e->AddressOfNames) {
        return 0;
    }
    *functions = (uint32_t *)(base + e->AddressOfFunctions);
    *names = (uint32_t *)(base + e->AddressOfNames);
    *ordinals = (uint16_t *)(base + e->AddressOfNameOrdinals);
    *count = e->NumberOfNames;
    *nfunctions = e->NumberOfFunctions;
    return 1;
}
/* 1 if rva lies in an executable section of base: data exports (variables FFI reads) are never redirected. */
static int ux_code_rva(unsigned char *base, uint32_t rva) {
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if ((sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) && rva >= sec[i].VirtualAddress &&
            rva - sec[i].VirtualAddress < sec[i].Misc.VirtualSize) {
            return 1;
        }
    }
    return 0;
}
static int ux_set_entry(uint32_t *entry, uint32_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(entry, 4, PAGE_READWRITE, &old)) {
        return 0;
    }
    InterlockedExchange((volatile LONG *)entry, (LONG)value);
    VirtualProtect(entry, 4, old, &ignored);
    return 1;
}
