/* Batch R4 against the C modules' own code (x4/src/selftest/regions.rs): CodeRegion::near_in finds the
 * region uiguard_alloc's search finds (ui_guard/c_kept.h: anchor, order, reach test) and its size is the
 * allocation's; CodeRegion::above finds the page udv_alloc_page's search finds (session/userdata.h); the
 * write session is uiguard_region_write's (read-write, the fill, the body, execute-read even after a refused
 * body, the flush); ExportTable answers as ux_directory and its entries as udv_find_entries reads them,
 * ExportEntry::set as ux_set_entry (ui_exports/c_shared.h); CBlock lives on the heap C's malloc, realloc and
 * free use. */
#include <malloc.h>

unsigned char *x4_test_region_near(unsigned char *base, uint32_t rva900, size_t size, size_t span,
                                   uint32_t lo, uint32_t hi, uint32_t refuse, uint32_t *shown,
                                   size_t *size_out);
unsigned char *x4_test_region_above(unsigned char *base, size_t image_size, size_t size);
int x4_test_region_write(unsigned char *region, unsigned char fill, int op, size_t offset,
                         const unsigned char *bytes, size_t length, const void *target,
                         const unsigned char *resume, int *wrote);
int x4_test_region_holds(unsigned char *region, size_t offset, const unsigned char *bytes, size_t length,
                         size_t jump_at, const void *target);
int x4_test_exports(unsigned char *base, size_t size, const char *name, uint32_t *counts, uint32_t **entries,
                    int *named, size_t capacity);
int x4_test_export_set(uint32_t *entry, uint32_t value, uint32_t *before);
void *x4_test_c_block(int op, void *block, size_t count, const unsigned char *text, size_t *room);
int64_t x4_test_c_text_length(char *text);

/* uiguard_alloc's search and reach test (ui_guard/c_kept.h); the size and the entry RVAs as arguments. */
static unsigned char *test_xr_c_near(unsigned char *base, uint32_t rva900, size_t size, uint32_t lo,
                                     uint32_t hi) {
    uintptr_t at = (uintptr_t)(X4B(base, rva900)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), size,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t a = (intptr_t)p - (intptr_t)(X4B(base, lo)),
                     b = (intptr_t)(p + size) - (intptr_t)(X4B(base, hi));
            if (a > INT32_MIN + 0x10000 && a < INT32_MAX - 0x10000 && b > INT32_MIN + 0x10000 &&
                b < INT32_MAX - 0x10000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
/* udv_alloc_page's search (session/userdata.h). */
static unsigned char *test_xr_c_above(unsigned char *base, size_t size) {
    uintptr_t start = ((uintptr_t)base + size + 0xffffu) & ~(uintptr_t)0xffff;
    for (uintptr_t at = start; at + 0x1000u - (uintptr_t)base < 0xffff0000u; at += 0x10000u) {
        unsigned char *p = VirtualAlloc((void *)at, 0x1000u, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (p) {
            return p;
        }
    }
    return NULL;
}
static DWORD test_xr_protection(const void *p) {
    MEMORY_BASIC_INFORMATION info;
    assert(VirtualQuery(p, &info, sizeof(info)) == sizeof(info));
    return info.Protect;
}
static int test_xr_answer(void) {
    return 0x5eed;
}

/* The searches near and above `stand_in` against C's. */
static void test_xr_search(unsigned char *stand_in) {
    uint32_t shown = 0;
    size_t size = 0;
    /* near: the same first region as C's search; its size the allocation's (0x1100 asked: two pages) */
    unsigned char *rust =
            x4_test_region_near(stand_in, 0x800000, 0x1100, 0x70000000, 0x1000, 0x700000, 0, &shown, &size);
    assert(rust && shown >= 1 && size == 0x2000);
    assert(VirtualFree(rust, 0, MEM_RELEASE));
    unsigned char *c = test_xr_c_near(stand_in, 0x800000, 0x1100, 0x1000, 0x700000);
    assert(c == rust);
    assert(VirtualFree(c, 0, MEM_RELEASE));
    /* two acceptable regions refused, the third taken; a short span with every candidate refused: none */
    unsigned char *third =
            x4_test_region_near(stand_in, 0x800000, 0x1100, 0x70000000, 0x1000, 0x700000, 2, &shown, &size);
    assert(third && third != rust && shown >= 3 && size == 0x2000);
    assert(VirtualFree(third, 0, MEM_RELEASE));
    assert(x4_test_region_near(stand_in, 0x800000, 0x1000, 0x30000, 0x1000, 0x700000, UINT32_MAX, &shown,
                               &size) == NULL &&
           shown <= 4 && size == 0);
    /* above: the same page as C's search; none when no page can end below 4 GiB - 64 KiB of the base */
    unsigned char *above = x4_test_region_above(stand_in, 0x800000, 0x1000);
    assert(above && above >= stand_in + 0x800000 && (uintptr_t)above % 0x10000 == 0);
    assert(VirtualFree(above, 0, MEM_RELEASE));
    unsigned char *c_above = test_xr_c_above(stand_in, 0x800000);
    assert(c_above == above);
    assert(VirtualFree(c_above, 0, MEM_RELEASE));
    assert(x4_test_region_above(stand_in, 0xffff0000u, 0x1000) == NULL);
    assert(test_xr_c_above(stand_in, 0xffff0000u) == NULL);
}
/* The write session on a region of ours near `stand_in`. */
static void test_xr_session(unsigned char *stand_in) {
    uint32_t shown = 0;
    size_t size = 0;
    unsigned char *region =
            x4_test_region_near(stand_in, 0x800000, 0x1100, 0x70000000, 0x1000, 0x700000, 0, &shown, &size);
    assert(region && size == 0x2000);
    int wrote = -1;
    assert(x4_test_region_write(region, 0xcc, 0, 0, NULL, 0, NULL, NULL, &wrote) == 1 && wrote == 0);
    assert(test_xr_protection(region) == PAGE_EXECUTE_READ &&
           test_xr_protection(region + 0x1fff) == PAGE_EXECUTE_READ);
    for (size_t i = 0; i < 0x2000; i++) {
        assert(region[i] == 0xcc);
    }
    /* bytes, a jump to our code, a trampoline back: as memcpy + pview_abs_jump write them */
    static const unsigned char moved[3] = {0x48, 0x89, 0xc8};
    unsigned char *const resume = stand_in + 0x1234;
    assert(x4_test_region_write(region, 0xcc, 1, 0x40, moved, 3, (const void *)test_xr_answer, resume,
                                &wrote) == 1 &&
           wrote == 1);
    unsigned char want[3 + 14 + 3 + 14];
    memcpy(want, moved, 3);
    pview_abs_jump(want + 3, (const void *)test_xr_answer);
    memcpy(want + 17, moved, 3);
    pview_abs_jump(want + 20, resume);
    assert(!memcmp(region + 0x40, want, sizeof(want)) && region[0x3f] == 0xcc &&
           region[0x40 + sizeof(want)] == 0xcc && test_xr_protection(region) == PAGE_EXECUTE_READ);
    assert(x4_test_region_holds(region, 0x40, moved, 3, 0x43, (const void *)test_xr_answer) == 7);
    assert(x4_test_region_holds(region, 0x41, moved, 3, 0x40, (const void *)test_xr_answer) == 4);
    assert((x4_test_region_holds(region, 0x1fff, moved, 3, 0x43, NULL) & 3) == 0);
    /* the region runs: its first bytes jump to our function */
    assert(x4_test_region_write(region, 0xcc, 1, 0, NULL, 0, (const void *)test_xr_answer, resume, &wrote) ==
           1);
    assert(((int (*)(void))(void *)region)() == 0x5eed);
    /* a refused body: false, the fill done, the region executable again (C's order); a write past the
     * region refused, nothing written there */
    assert(x4_test_region_write(region, 0x90, 2, 0, NULL, 0, NULL, NULL, &wrote) == 0);
    assert(region[0] == 0x90 && region[0x1fff] == 0x90 && test_xr_protection(region) == PAGE_EXECUTE_READ);
    assert(x4_test_region_write(region, 0xcc, 3, 0x1ffe, moved, 3, NULL, NULL, &wrote) == 0 && wrote == 0);
    assert(region[0x1ffe] == 0xcc && region[0x1fff] == 0xcc &&
           test_xr_protection(region) == PAGE_EXECUTE_READ);
    assert(x4_test_region_write(region, 0xcc, 3, 0x1ffd, moved, 3, NULL, NULL, &wrote) == 1 && wrote == 1);
    assert(!memcmp(region + 0x1ffd, moved, 3));
    assert(VirtualFree(region, 0, MEM_RELEASE));
}
static void test_xr_regions(void) {
    unsigned char *const stand_in = VirtualAlloc(NULL, 0x800000, MEM_RESERVE, PAGE_NOACCESS);
    assert(stand_in);
    test_xr_search(stand_in);
    test_xr_session(stand_in);
    assert(VirtualFree(stand_in, 0, MEM_RELEASE));
}

/* A small image with an export table: 4 functions, 3 names (GetUserData, GetUserDataSigned, SetUserData). */
#define TEST_XR_IMAGE 0x3000u
static void test_xr_image(unsigned char *img) {
    memset(img, 0, TEST_XR_IMAGE);
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)img;
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x80;
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(img + 0x80);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64;
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    nt->OptionalHeader.NumberOfRvaAndSizes = 16;
    nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress = 0x1000;
    nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].Size = 0x500;
    IMAGE_EXPORT_DIRECTORY *e = (IMAGE_EXPORT_DIRECTORY *)(img + 0x1000);
    e->NumberOfFunctions = 4;
    e->NumberOfNames = 3;
    e->AddressOfFunctions = 0x1100;
    e->AddressOfNames = 0x1200;
    e->AddressOfNameOrdinals = 0x1300;
    uint32_t *functions = (uint32_t *)(img + 0x1100), *names = (uint32_t *)(img + 0x1200);
    uint16_t *ordinals = (uint16_t *)(img + 0x1300);
    for (unsigned i = 0; i < 4; i++) {
        functions[i] = 0x2000 + 0x10 * i;
    }
    names[0] = 0x1400;
    names[1] = 0x1410;
    names[2] = 0x1430;
    memcpy(img + 0x1400, "GetUserData", 12);
    memcpy(img + 0x1410, "GetUserDataSigned", 18);
    memcpy(img + 0x1430, "SetUserData", 12);
    ordinals[0] = 2;
    ordinals[1] = 0;
    ordinals[2] = 3;
}
/* Rust's ExportTable against ux_directory (and udv_find_entries' entry reads) on `img` of `size` bytes. */
static int test_xr_same_table(unsigned char *img, size_t size) {
    uint32_t *functions, *names, count = 0, nfunctions = 0, counts[2] = {0, 0};
    uint16_t *ordinals;
    uint32_t *entries[3] = {NULL, NULL, NULL};
    int named[3] = {-1, -1, -1};
    const int c = ux_directory(img, size, &functions, &names, &ordinals, &count, &nfunctions);
    const int rust = x4_test_exports(img, size, "GetUserDataSigned", counts, entries, named, 3);
    assert(rust == c);
    if (!c) {
        return 0;
    }
    assert(counts[0] == count && counts[1] == nfunctions);
    for (uint32_t i = 0; i < 3 && i < count; i++) {
        const int fits = names[i] < size && ordinals[i] < nfunctions;
        assert(entries[i] == (fits ? &functions[ordinals[i]] : NULL));
        assert(named[i] == (names[i] < size && !strcmp((const char *)img + names[i], "GetUserDataSigned")));
    }
    return 1;
}

/* Every refusal of ux_directory, each on a fresh image: the number of images. */
static unsigned test_xr_damaged(unsigned char *img) {
    unsigned cases = 0;
    for (int damage = 0; damage < 11; damage++) {
        test_xr_image(img);
        IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(img + 0x80);
        IMAGE_DATA_DIRECTORY *d = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
        IMAGE_EXPORT_DIRECTORY *e = (IMAGE_EXPORT_DIRECTORY *)(img + 0x1000);
        size_t size = TEST_XR_IMAGE;
        switch (damage) {
            case 0:
                ((IMAGE_DOS_HEADER *)img)->e_magic = 0x584d;
                break;
            case 1:
                ((IMAGE_DOS_HEADER *)img)->e_lfanew = (LONG)(TEST_XR_IMAGE - sizeof(IMAGE_NT_HEADERS64) + 1);
                break;
            case 2:
                d->VirtualAddress = 0;
                break;
            case 3:
                d->Size = sizeof(IMAGE_EXPORT_DIRECTORY) - 1;
                break;
            case 4:
                size = 0x1000 + sizeof(IMAGE_EXPORT_DIRECTORY) - 1;
                break;
            case 5:
                e->AddressOfFunctions = TEST_XR_IMAGE + 1;
                break;
            case 6:
                e->AddressOfNameOrdinals = TEST_XR_IMAGE + 1;
                break;
            case 7:
                e->NumberOfFunctions = (TEST_XR_IMAGE - 0x1100) / 4 + 1;
                break;
            case 8:
                e->NumberOfNames = 0x40000001u;
                break;
            case 9:
                size = 63;
                break;
            default:
                size = 100;
                break; /* e_lfanew passes by size_t's wrap (C's check), the directory does not */
        }
        assert(test_xr_same_table(img, size) == 0);
        cases++;
    }
    return cases;
}

static void test_xr_exports(void) {
    unsigned char *img = VirtualAlloc(NULL, TEST_XR_IMAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(img);
    test_xr_image(img);
    assert(test_xr_same_table(img, TEST_XR_IMAGE) == 1);
    unsigned cases = 1 + test_xr_damaged(img);
    /* a name past the image and an ordinal past the functions: those names lead to no entry */
    test_xr_image(img);
    ((uint32_t *)(img + 0x1200))[1] = TEST_XR_IMAGE;
    ((uint16_t *)(img + 0x1300))[2] = 4;
    assert(test_xr_same_table(img, TEST_XR_IMAGE) == 1);
    cases++;
    /* ux_set_entry and ExportEntry::set on a read-only table: swapped, the protection back */
    test_xr_image(img);
    DWORD old;
    assert(VirtualProtect(img, TEST_XR_IMAGE, PAGE_READONLY, &old));
    uint32_t *functions = (uint32_t *)(img + 0x1100), before = 0;
    assert(x4_test_export_set(&functions[2], 0x2abc, &before) == 1 && before == 0x2020 &&
           functions[2] == 0x2abc && test_xr_protection(&functions[2]) == PAGE_READONLY);
    assert(ux_set_entry(&functions[3], 0x2def) == 1 && functions[3] == 0x2def &&
           test_xr_protection(&functions[3]) == PAGE_READONLY);
    assert(x4_test_export_set(&functions[2], 0x2020, NULL) == 1 && functions[2] == 0x2020);
    assert(x4_test_export_set(NULL, 1, NULL) == -1);
    unsigned char *gone = VirtualAlloc(NULL, 4096, MEM_RESERVE, PAGE_NOACCESS);
    assert(gone && x4_test_export_set((uint32_t *)(gone + 8), 1, NULL) == 0 &&
           ux_set_entry((uint32_t *)(gone + 8), 1) == 0);
    assert(VirtualFree(gone, 0, MEM_RELEASE));
    assert(VirtualFree(img, 0, MEM_RELEASE));
    printf("x4 near: ExportTable answers as ux_directory on %u images (11 refusals, a name and an ordinal "
           "past their tables), ExportEntry::set as ux_set_entry (read-only table, unmapped) PASS\n",
           cases);
}

static void test_xr_c_heap(void) {
    size_t room = 0;
    uint64_t *block = x4_test_c_block(0, NULL, 5, NULL, &room);
    assert(block && room >= 5 && room == _msize(block) / 8);
    for (unsigned i = 0; i < 5; i++) {
        assert(block[i] == i);
    }
    block[4] = 99;
    uint64_t *grown = x4_test_c_block(1, block, 1000, NULL, &room);
    assert(grown && room >= 1000 && grown[0] == 0 && grown[3] == 3 && grown[4] == 99);
    assert(x4_test_c_block(1, grown, SIZE_MAX / 8 + 1, NULL, &room) == NULL && room == 0);
    assert(grown[4] == 99);
    free(grown); /* C's free takes a block Rust made: one heap */
    void *c_block = malloc(64);
    assert(c_block && x4_test_c_block(2, c_block, 0, NULL, &room) == NULL);
    char *text = x4_test_c_block(3, NULL, 3, (const unsigned char *)"abc\0def", &room);
    assert(text && !strcmp(text, "abc") && room == _msize(text) && room >= 4);
    assert(x4_test_c_text_length(text) == 3);
    free(text);
    char *empty = x4_test_c_block(3, NULL, 0, (const unsigned char *)"", &room);
    assert(empty && empty[0] == 0 && x4_test_c_text_length(empty) == 0);
    free(empty);
    char *c_text = malloc(6);
    assert(c_text);
    memcpy(c_text, "hello", 6);
    assert(x4_test_c_text_length(c_text) == 5 && x4_test_c_text_length(NULL) == -1);
    free(c_text);
}

void *x4_test_module_handle(const uint16_t *name, size_t length, int terminated);
int x4_test_write_executable(unsigned char *page, uint32_t offset, const void *target, int refuse);

const void *x4_test_router_aim(uint64_t controller, const void *ours, const void *original);
int64_t x4_test_router_hits(void);
typedef int64_t (*test_xr_six_fn)(void *, int64_t, int64_t, int64_t, int64_t, int64_t);
__attribute__((noinline)) static int64_t test_xr_ours(void *self, int64_t a, int64_t b, int64_t c, int64_t d,
                                                      int64_t e) {
    return (int64_t)(uintptr_t)self + a + 10 * b + 100 * c + 1000 * d + 10000 * e;
}
__attribute__((noinline)) static int64_t test_xr_original(void *self, int64_t a, int64_t b, int64_t c,
                                                          int64_t d, int64_t e) {
    return -test_xr_ours(self, a, b, c, d, e) - 7;
}
/* x4::vtable_router! = pilot_native's naked routers: the controller to ours (counted), any other object to
 * X4's, every register and stack argument passed on. */
static void test_xr_router(void) {
    static int controller, other;
    test_xr_six_fn volatile router = (test_xr_six_fn)x4_test_router_aim(
            (uint64_t)(uintptr_t)&controller, (const void *)test_xr_ours, (const void *)test_xr_original);
    assert(router(&controller, 1, 2, 3, 4, 5) == test_xr_ours(&controller, 1, 2, 3, 4, 5) &&
           x4_test_router_hits() == 1);
    assert(router(&other, 6, 7, 8, 9, 10) == test_xr_original(&other, 6, 7, 8, 9, 10) &&
           x4_test_router_hits() == 1);
    assert(router(&controller, -1, 0, 0, 0, 3) == test_xr_ours(&controller, -1, 0, 0, 0, 3) &&
           x4_test_router_hits() == 2);
}

/* Batch R5: os::module_handle = GetModuleHandleW; CodePage::write_executable = pilot_aim_present's session
 * (VirtualProtect read-write-execute, the stub, execute-read, flush); the vtable router. */
static void test_xr_r5(void) {
    test_xr_router();
    static const uint16_t kernel[] = {'k', 'e', 'r', 'n', 'e', 'l', '3', '2', '.', 'd', 'l', 'l'};
    static const uint16_t missing[] = {'n', 'o', 'n', 'e', '.', 'd', 'l', 'l'};
    assert(x4_test_module_handle(kernel, 12, 1) == (void *)GetModuleHandleW(L"kernel32.dll") &&
           x4_test_module_handle(kernel, 12, 1) != NULL);
    assert(x4_test_module_handle(kernel, 12, 0) == NULL && x4_test_module_handle(missing, 8, 1) == NULL);
    unsigned char *page = VirtualAlloc(NULL, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READ);
    assert(page);
    assert(x4_test_write_executable(page, 0x20, (const void *)test_xr_answer, 0) == 1);
    unsigned char want[14];
    pview_abs_jump(want, (const void *)test_xr_answer);
    assert(!memcmp(page + 0x20, want, 14) && test_xr_protection(page) == PAGE_EXECUTE_READ);
    assert(((int (*)(void))(void *)(page + 0x20))() == 0x5eed);
    /* a refused body: false, the page left read-write-execute as C leaves it */
    assert(x4_test_write_executable(page, 0x20, NULL, 1) == 0 &&
           test_xr_protection(page) == PAGE_EXECUTE_READWRITE);
    assert(x4_test_write_executable(page, 4090, (const void *)test_xr_answer, 0) == 0);
    assert(VirtualFree(page, 0, MEM_RELEASE));
    printf("x4 near: R5 os::module_handle as GetModuleHandleW, CodePage::write_executable as "
           "pilot_aim_present's session (read-write-execute, execute-read, flush; a refused body), "
           "vtable_router! as pilot_native's routers PASS\n");
}

/* Batch R6: return-address entries of four register arguments (x4::return_address_hook! N = 4 and
 * c_api's #[return_address]) answer what C's __builtin_return_address(0) gives at the same call, and a
 * stack walk from inside the body passes through the entry's frame; thread::scoped = deflate's pool;
 * HeapReAlloc; a CRITICAL_SECTION initialized on our memory. */
uintptr_t x4_test_return_entry4(uint32_t a, uint32_t b, uint32_t c, uint32_t d);
int x4_test_return_walked(void);
uintptr_t x4test6_ra_one(uint32_t x);
uintptr_t x4test6_ra_four(uint32_t a, uint32_t b, uint32_t c, uint32_t d);
uint64_t x4_test_scoped(uint32_t helpers, uint32_t count, uint32_t *threads);
int x4_test_heap_realloc(size_t bytes);
int x4_test_lock_initialize(void *section);
typedef uintptr_t (*test_xr_four_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
__attribute__((noinline)) static uintptr_t test_xr_c_return4(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return (uintptr_t)__builtin_return_address(0) ^ a ^ ((uintptr_t)b << 8) ^ ((uintptr_t)c << 16) ^
           ((uintptr_t)d << 24);
}
/* One call instruction for all: the C reference and the Rust entries see the same return address. */
__attribute__((noinline)) static uintptr_t test_xr_call_four(test_xr_four_fn volatile *f) {
    const uintptr_t answer = (*f)(0x11, 0x22, 0x33, 0x44);
    __asm__ volatile("" ::: "memory");
    return answer;
}
static void test_xr_r6(void) {
    test_xr_four_fn volatile four = test_xr_c_return4;
    const uintptr_t c = test_xr_call_four(&four);
    four = x4_test_return_entry4;
    assert(test_xr_call_four(&four) == c && x4_test_return_walked() == 1);
    four = x4test6_ra_four;
    assert(test_xr_call_four(&four) == c);
    test_xc_one_fn volatile one = test_xc_c_return;
    const uintptr_t c1 = test_xc_call_one(&one, 0x5a5a);
    one = x4test6_ra_one;
    assert(test_xc_call_one(&one, 0x5a5a) == c1);
    /* the pool: 3 helpers + the caller take 40 numbers once each (sum 1..40 = 820), beside's 7 answered */
    uint32_t threads = 0;
    assert(x4_test_scoped(3, 40, &threads) == 820 + 7000000ull && threads >= 1 && threads <= 4);
    assert(x4_test_scoped(0, 5, &threads) == 15 + 7000000ull && threads == 1);
    assert(x4_test_scoped(2, 0, &threads) == 7000000ull && threads == 0);
    assert(x4_test_heap_realloc(1 << 20) == 1 && x4_test_heap_realloc(8) == 1);
    assert(x4_test_heap_realloc((size_t)1 << 62) == -2); /* refused: the old block is still the caller's */
    _Alignas(16) static unsigned char section[sizeof(CRITICAL_SECTION)];
    assert(x4_test_lock_initialize(section) == 1);
    EnterCriticalSection((CRITICAL_SECTION *)section); /* C uses it as its own */
    LeaveCriticalSection((CRITICAL_SECTION *)section);
    DeleteCriticalSection((CRITICAL_SECTION *)section);
    printf("x4 near: R6 return-address entries of four arguments (own frame, unwound through) and c_api "
           "#[return_address], thread::scoped as deflate's pool, heap_realloc, X4Lock::initialize PASS\n");
}

/* Batch R7: x4::rbx_entry! = region_camera's rc_ev_entry shape (stack arguments copied down, the caller's
 * rbx handed in by address and loaded back). The helper calls an entry with 1..4 in registers, 5..7 on the
 * stack and rbx = rbx_in, and stores rbx after the call; its return label lets the body's stack walk look
 * for it. */
void x4_test_rbx_expect(uintptr_t caller_return);
void x4_test_rbx_entry0(void);
void x4_test_rbx_entry1(void);
void x4_test_rbx_entry2(void);
void x4_test_rbx_entry3(void);
uint64_t test_xr_rbx_call(void (*entry)(void), uint64_t rbx_in, uint64_t *rbx_out);
extern char test_xr_rbx_return[];
__asm__(".text\n.p2align 4\ntest_xr_rbx_call:\n"
        " pushq %rbx\n pushq %rsi\n subq $0x48,%rsp\n"
        " movq %r8,%rsi\n movq %rdx,%rbx\n movq %rcx,%rax\n"
        " movq $5,0x20(%rsp)\n movq $6,0x28(%rsp)\n movq $7,0x30(%rsp)\n"
        " movl $1,%ecx\n movl $2,%edx\n movl $3,%r8d\n movl $4,%r9d\n"
        " callq *%rax\n"
        "test_xr_rbx_return:\n"
        " movq %rbx,(%rsi)\n addq $0x48,%rsp\n popq %rsi\n popq %rbx\n retq\n");
static void test_xr_r7(void) {
    uint64_t rbx = 0;
    x4_test_rbx_expect((uintptr_t)test_xr_rbx_return);
    assert(test_xr_rbx_call(x4_test_rbx_entry2, 100, &rbx) == 1 + 4 + 9 + 16 + 25 + 36 + 100000ull);
    assert(rbx == (100 ^ 0x5a5a) && x4_test_return_walked() == 1);
    assert(test_xr_rbx_call(x4_test_rbx_entry0, 3, &rbx) == 1 + 4 + 9 + 16 + 3000ull && rbx == 5);
    assert(test_xr_rbx_call(x4_test_rbx_entry1, 4, &rbx) == 1 + 4 + 9 + 16 + 25 + 4000ull && rbx == 9);
    assert(test_xr_rbx_call(x4_test_rbx_entry3, 6, &rbx) == 1 + 4 + 9 + 16 + 25 + 36 + 49 + 6000ull &&
           rbx == 7);
    printf("x4 near: R7 rbx_entry! as region_camera's rc_ev_entry (0-3 stack arguments copied down, the "
           "caller's rbx in and out, own frame unwound through) PASS\n");
}

/* Batch R9: return_address_hook! of 5..8 arguments (nav_search's search: four registers, then a float, a
 * pointer, a byte and a double on the stack): each entry answers what C's __builtin_return_address(0)
 * gives at the same call instruction, and a stack walk from inside the 8-argument body passes through the
 * frame. */
uint64_t x4_test_return_entry5(uint64_t a, uint64_t b, uint64_t c, uint64_t d, float e);
uint64_t x4_test_return_entry6(uint64_t a, uint64_t b, uint64_t c, uint64_t d, float e, uint64_t f);
uint64_t x4_test_return_entry7(uint64_t a, uint64_t b, uint64_t c, uint64_t d, float e, uint64_t f,
                               uint8_t g);
uint64_t x4_test_return_entry8(uint64_t a, uint64_t b, uint64_t c, uint64_t d, float e, uint64_t f, uint8_t g,
                               double h);
int x4_test_return_walked8(void);
typedef uint64_t (*test_xr_8_fn)(uint64_t, uint64_t, uint64_t, uint64_t, float, uint64_t, uint8_t, double);
static uint64_t test_xr_bits(float e, double h, int with_h) {
    uint32_t eb;
    uint64_t hb;
    memcpy(&eb, &e, 4);
    memcpy(&hb, &h, 8);
    return ((uint64_t)eb << 16) ^ (with_h ? (hb << 28 | hb >> 36) : 0);
}
__attribute__((noinline)) static uint64_t test_xr_c_return8(uint64_t a, uint64_t b, uint64_t c, uint64_t d,
                                                            float e, uint64_t f, uint8_t g, double h) {
    return (uint64_t)(uintptr_t)__builtin_return_address(0) ^ a ^ (b << 4) ^ (c << 8) ^ (d << 12) ^
           test_xr_bits(e, h, 1) ^ (f << 20) ^ ((uint64_t)g << 24);
}
/* One call instruction for all eight-argument functions; the shorter entries are called through the same
 * pointer type (the extra stack arguments are the caller's and are ignored, as the x64 convention allows). */
__attribute__((noinline)) static uint64_t test_xr_call_8(test_xr_8_fn volatile *f) {
    const uint64_t answer = (*f)(0x11, 0x22, 0x33, 0x44, 2.5f, 0x1234567, 0xa5, -1.0e100);
    __asm__ volatile("" ::: "memory");
    return answer;
}
static void test_xr_r9(void) {
    test_xr_8_fn volatile f = test_xr_c_return8;
    const uint64_t c8 = test_xr_call_8(&f);
    f = (test_xr_8_fn)(void *)x4_test_return_entry8;
    assert(test_xr_call_8(&f) == c8 && x4_test_return_walked8() == 1);
    const uint64_t x8 = test_xr_bits(2.5f, -1.0e100, 1) ^ test_xr_bits(2.5f, 0, 0);
    const uint64_t c7 = c8 ^ x8; /* without the double */
    f = (test_xr_8_fn)(void *)x4_test_return_entry7;
    assert(test_xr_call_8(&f) == c7);
    f = (test_xr_8_fn)(void *)x4_test_return_entry6;
    assert(test_xr_call_8(&f) == (c7 ^ ((uint64_t)0xa5 << 24)));
    f = (test_xr_8_fn)(void *)x4_test_return_entry5;
    assert(test_xr_call_8(&f) == (c7 ^ ((uint64_t)0xa5 << 24) ^ ((uint64_t)0x1234567 << 20)));
    printf("x4 near: R9 return-address entries of 5..8 arguments (a float, a pointer, a byte, a double on "
           "the stack copied to the body; the return address as C's at the same call; frame unwound through) "
           "PASS\n");
}

/* Batch R17: return_address_hook! of 9 and 10 arguments (creation_trace_forward's InitializeShip, Generate):
 * a word and a 32-bit word more on the stack; the 10-argument body walks the stack through the frame. */
uint64_t x4_test_return_entry9(uint64_t a, uint64_t b, uint64_t c, uint64_t d, float e, uint64_t f, uint8_t g,
                               double h, uint64_t i);
uint64_t x4_test_return_entry10(uint64_t a, uint64_t b, uint64_t c, uint64_t d, float e, uint64_t f,
                                uint8_t g, double h, uint64_t i, uint32_t j);
int x4_test_return_walked10(void);
typedef uint64_t (*test_xr_10_fn)(uint64_t, uint64_t, uint64_t, uint64_t, float, uint64_t, uint8_t, double,
                                  uint64_t, uint32_t);
__attribute__((noinline)) static uint64_t test_xr_c_return10(uint64_t a, uint64_t b, uint64_t c, uint64_t d,
                                                             float e, uint64_t f, uint8_t g, double h,
                                                             uint64_t i, uint32_t j) {
    return (uint64_t)(uintptr_t)__builtin_return_address(0) ^ a ^ (b << 4) ^ (c << 8) ^ (d << 12) ^
           test_xr_bits(e, h, 1) ^ (f << 20) ^ ((uint64_t)g << 24) ^ (i << 36 | i >> 28) ^
           ((uint64_t)j << 40);
}
__attribute__((noinline)) static uint64_t test_xr_call_10(test_xr_10_fn volatile *f) {
    const uint64_t answer =
            (*f)(0x11, 0x22, 0x33, 0x44, 2.5f, 0x1234567, 0xa5, -1.0e100, 0x0123456789abcdefull, 0xfedcba98u);
    __asm__ volatile("" ::: "memory");
    return answer;
}
static void test_xr_r17(void) {
    test_xr_10_fn volatile f = test_xr_c_return10;
    const uint64_t c10 = test_xr_call_10(&f);
    f = (test_xr_10_fn)(void *)x4_test_return_entry10;
    assert(test_xr_call_10(&f) == c10 && x4_test_return_walked10() == 1);
    f = (test_xr_10_fn)(void *)x4_test_return_entry9;
    assert(test_xr_call_10(&f) == (c10 ^ ((uint64_t)0xfedcba98u << 40)));
    printf("x4 near: R17 return-address entries of 9 and 10 arguments (a word and a 32-bit word more on the "
           "stack; the return address as C's at the same call; frame unwound through) PASS\n");
}

/* Batch R19: texture_find's page (code first page + read-write data pages) and its checked switch write. */
int x4_test_r19(unsigned char *region, unsigned char *back, unsigned char *code, const unsigned char *bytes,
                uint64_t *out);
static void test_xr_r19(void) {
    unsigned char *region = VirtualAlloc(NULL, 8 * 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    unsigned char *code = VirtualAlloc(NULL, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READ);
    static const unsigned char swap[5] = {0xe9, 1, 2, 3, 4};
    uint64_t out[3] = {0};
    assert(region && code && x4_test_r19(region, region + 0x1234, code, swap, out) == 1);
    /* the gate's code_protect may keep a page it has seen run code writable (RWX), as it does for the C */
    MEMORY_BASIC_INFORMATION first, data;
    assert(VirtualQuery(region, &first, sizeof(first)) &&
           (first.Protect == PAGE_EXECUTE_READ || first.Protect == PAGE_EXECUTE_READWRITE) &&
           VirtualQuery(region + 4096, &data, sizeof(data)) && data.Protect == PAGE_READWRITE);
    assert(out[0] == 8 * 4096 && out[1] == (uint64_t)(uintptr_t)(region + 0x1234) && out[2] == 1);
    assert(((int (*)(void))(void *)region)() == 0x19 && region[6] == 0xcc && region[0xff] == 0xcc &&
           region[0x100] == 0 && region[0x1000] == 0xff && region[0x4fff] == 0xff && region[0x5000] == 0);
    MEMORY_BASIC_INFORMATION back;
    assert(!memcmp(code, swap, 5) && VirtualQuery(code, &back, sizeof(back)) &&
           (back.Protect == PAGE_EXECUTE_READ || back.Protect == PAGE_EXECUTE_READWRITE));
    assert(VirtualFree(region, 0, MEM_RELEASE) && VirtualFree(code, 0, MEM_RELEASE));
    printf("x4 near: R19 texture_find's page (first page code by its own session, the data pages read-write: "
           "fill, words, the size across both) and the checked write of a site (protection back, flush) "
           "PASS\n");
}

/* Batch R21: register_note! (warp_rng's naked wr_construct): rdi and r12 at X4's call stored into a state's
 * words, then a jump to the one-argument return-address entry (its answer as when called directly). */
void x4_test_noted_entry(void);
void x4_test_noted_words(uint64_t *out);
/* Calls `entry` with rcx = x and the given rdi / r12 (rsp 16-aligned, shadow space); *back = the return
 * address. */
__attribute__((noinline)) static uint64_t test_xr_call_noted(void (*entry)(void), uint64_t x, uint64_t rdi,
                                                             uint64_t r12, uint64_t *back) {
    uint64_t answer, at, cx = x, di = rdi;
    register uint64_t twelve __asm__("r12") = r12;
    __asm__ volatile("mov %%rsp, %%rbx\n\tand $-16, %%rsp\n\tsub $0x20, %%rsp\n\tlea 1f(%%rip), %%rsi\n\t"
                     "call *%[f]\n1:\n\tmov %%rbx, %%rsp"
                     : "=a"(answer), "=&S"(at), "+c"(cx), "+D"(di), "+r"(twelve)
                     : [f] "r"(entry)
                     : "rbx", "rdx", "r8", "r9", "r10", "r11", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5",
                       "memory", "cc");
    (void)cx, (void)di, (void)twelve; /* read back by nobody: the call changed them */
    *back = at;
    return answer;
}
static void test_xr_r21(void) {
    uint64_t back = 0, words[3] = {1, 1, 1};
    const uint64_t rdi = 0x1122334455667788ull, r12 = 0x99aabbccddeeff00ull;
    const uint64_t answer = test_xr_call_noted(x4_test_noted_entry, 0x5a5a, rdi, r12, &back);
    x4_test_noted_words(words);
    assert(back && answer == (back ^ 0x5a5a) && words[0] == 0 && words[1] == rdi && words[2] == r12);
    assert(test_xr_call_noted(x4_test_noted_entry, 7, 3, 4, &back) == (back ^ 7));
    x4_test_noted_words(words);
    assert(words[0] == 0 && words[1] == 3 && words[2] == 4);
    printf("x4 near: R21 register_note! (rdi and r12 of the call into a state's words, then the "
           "return-address entry with the arguments and return address as the call left them) PASS\n");
}

/* Batch R23: the Rust core's pages and C-heap blocks go through mem_count's counting wrappers, as every C
 * module's: memory_status's virtual / regions / heap blocks move by them and come back when freed. */
unsigned char *x4_test_r23_pages(size_t bytes);
int x4_test_r23_release(unsigned char *pages);
static void test_xr_r23(void) {
    const LONG64 live0 = memc_virtual_live, regions0 = memc_virtual_regions, blocks0 = memc_heap_blocks;
    unsigned char *pages = x4_test_r23_pages(3 * 4096 + 1);
    assert(pages && memc_virtual_live - live0 == 4 * 4096 && memc_virtual_regions - regions0 == 1);
    assert(x4_test_r23_release(pages) && memc_virtual_live == live0 && memc_virtual_regions == regions0);
    size_t room = 0;
    uint64_t *block = x4_test_c_block(0, NULL, 5, NULL, &room);
    assert(block && memc_heap_blocks - blocks0 == 1);
    free(block); /* C's free (mem_count's) of a block the Rust made: counted out as it was counted in */
    assert(memc_heap_blocks == blocks0);
    printf("x4 near: R23 the Rust core's VirtualAlloc / VirtualFree / malloc through mem_count's counting "
           "wrappers (virtual bytes, regions and heap blocks in and out as a C module's) PASS\n");
}

static void test_xn_regions(void) {
    test_xr_regions();
    test_xr_exports();
    test_xr_c_heap();
    test_xr_r5();
    test_xr_r6();
    test_xr_r7();
    test_xr_r9();
    test_xr_r17();
    test_xr_r19();
    test_xr_r21();
    test_xr_r23();
    printf("x4 near: R4 code regions (near_in as uiguard_alloc, above as udv_alloc_page, the write "
           "session as uiguard_region_write) and C-heap blocks (malloc, realloc, free shared with C) PASS\n");
}
