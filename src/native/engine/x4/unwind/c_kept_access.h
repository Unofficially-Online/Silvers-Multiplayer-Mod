/* The original Windows calls and lock scope, also present when a mixed build uses C for this module. */
static unsigned char *unwind_row_buffer(int audit) {
    static unsigned char entry_row[1024], audit_row[1024];
    return audit ? audit_row : entry_row;
}
static int unwind_headers_match(const unsigned char *base) {
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    if (read_local(base, &dos, sizeof(dos)) && dos.e_magic == IMAGE_DOS_SIGNATURE) {
        if (!read_local(base + dos.e_lfanew, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE ||
            nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
            nt.OptionalHeader.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_EXCEPTION) {
            return 0;
        }
        const IMAGE_DATA_DIRECTORY *d = &nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
        if (d->VirtualAddress != unwind_pdata_rva_now() || d->Size != unwind_pdata_size_now()) {
            return 0;
        }
    }
    return 1;
}
static int unwind_has_dos(const unsigned char *base) {
    IMAGE_DOS_HEADER dos;
    return read_local(base, &dos, sizeof(dos)) && dos.e_magic == IMAGE_DOS_SIGNATURE;
}
static unwind_entry_t *unwind_publish(const unsigned char *base, const char *name, const unsigned char *begin,
                                      unsigned size, uint32_t site, const unwind_op_t *ops, unsigned count,
                                      const unsigned char *info, unsigned info_size, uint32_t root,
                                      int table) {
#include "x4/unwind/c_kept_publish.h"
}
static int unwind_region_at(size_t p, size_t *base, size_t *size, DWORD *state, DWORD *kind, DWORD *protect) {
    MEMORY_BASIC_INFORMATION m;
    if (!VirtualQuery((const void *)p, &m, sizeof(m))) {
        return 0;
    }
    *base = (size_t)m.BaseAddress;
    *size = m.RegionSize;
    *state = m.State;
    *kind = m.Type;
    *protect = m.Protect;
    return 1;
}
static void unwind_save_region(unsigned i, size_t base, size_t size, DWORD protect) {
    unwind_audit_regions[i].base = (const unsigned char *)base;
    unwind_audit_regions[i].size = size;
    unwind_audit_regions[i].protect = protect;
    unwind_audit_count++;
}
static int64_t unwind_counter(void) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return now.QuadPart;
}
static int64_t unwind_frequency(void) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return f.QuadPart;
}
