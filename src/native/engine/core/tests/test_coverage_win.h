/* gate.c part 7, function coverage's Windows side, on this test program's own image: the .text bounds from
 * its section table, an entry's 16 bytes against the program's file on disk, the marked pages made writable
 * once and put back, and coverage.txt next to the program. Each case puts back what it set. */
#define TEST_COV_PAGE 4096u
/* The .text bounds of the image, from its section table (copied out: no casts). */
static void test_coverage_win_text_span(uintptr_t *lo, uintptr_t *hi) {
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    IMAGE_SECTION_HEADER section;
    memcpy(&dos, image, sizeof(dos));
    memcpy(&nt, image + dos.e_lfanew, sizeof(nt));
    const unsigned char *first = image + dos.e_lfanew + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) +
                                 nt.FileHeader.SizeOfOptionalHeader;
    *lo = *hi = 0;
    for (unsigned i = 0; i < nt.FileHeader.NumberOfSections && !*lo; i++) {
        memcpy(&section, first + i * sizeof(section), sizeof(section));
        if (!memcmp(section.Name, ".text", 6)) {
            *lo = (uintptr_t)image + section.VirtualAddress;
            *hi = *lo + section.Misc.VirtualSize;
        }
    }
}
static void test_coverage_win_text(const unsigned char *data) {
    uintptr_t lo, hi;
    test_coverage_win_text_span(&lo, &hi);
    assert(lo && hi > lo);
    cov_text_image = NULL;
    assert(cov_in_text(lo) && cov_in_text(hi - 1) && !cov_in_text(hi) && !cov_in_text(lo - 1));
    assert(cov_text_image == image && cov_text_lo == lo && cov_text_hi == hi);
    assert(cov_in_text((uintptr_t)test_coverage_win_text) && !cov_in_text((uintptr_t)data));
    cov_text_image = NULL;
}
static void test_coverage_win_entry(unsigned char *bytes) {
    const HANDLE prior_file = cov_file;
    volatile unsigned char *entry = bytes;
    cov_file = INVALID_HANDLE_VALUE;
    assert(!win_cov_entry_foreign((uintptr_t)bytes) && cov_file != INVALID_HANDLE_VALUE);
    const HANDLE opened = cov_file;
    entry[7] ^= 255u; /* a hook's patch */
    assert(win_cov_entry_foreign((uintptr_t)bytes) && cov_file == opened);
    entry[7] ^= 255u;
    assert(!win_cov_entry_foreign((uintptr_t)bytes + 16)); /* the file is opened once */
    entry[16] ^= 1u;
    assert(win_cov_entry_foreign((uintptr_t)bytes + 1)); /* its last byte differs */
    entry[16] ^= 1u;
    assert(win_cov_entry_foreign((uintptr_t)image + 16)); /* the headers: in no section's file bytes */
    CloseHandle(cov_file);
    cov_file = prior_file;
}
static void test_coverage_win_pages(void) {
    unsigned char *pages = VirtualAlloc(NULL, 2 * TEST_COV_PAGE, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READ);
    unsigned char *reserved = VirtualAlloc(NULL, TEST_COV_PAGE, MEM_RESERVE, PAGE_NOACCESS);
    MEMORY_BASIC_INFORMATION m;
    assert(pages && reserved && !cov_page_count);
    assert(cov_page_open((uintptr_t)pages + 291) && cov_page_count == 1 && cov_pages[0] == (uintptr_t)pages);
    assert(VirtualQuery(pages, &m, sizeof(m)) == sizeof(m) &&
           (m.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)));
    assert(cov_page_open((uintptr_t)pages + TEST_COV_PAGE - 1) &&
           cov_page_count == 1); /* the same page: kept once */
    assert(cov_page_open((uintptr_t)pages + TEST_COV_PAGE) && cov_page_count == 2 &&
           cov_pages[1] == (uintptr_t)pages + TEST_COV_PAGE);
    pages[16] = 204;
    pages[TEST_COV_PAGE + 16] = 204; /* both writable */
    cov_flush((uintptr_t)pages + 16);
    assert(!cov_page_open((uintptr_t)reserved) && cov_page_count == 2); /* VirtualProtect refused */
    assert(cov_pages_close() && !cov_page_count);
    assert(VirtualQuery(pages, &m, sizeof(m)) == sizeof(m) && m.Protect == PAGE_EXECUTE_READ &&
           m.RegionSize >= 2 * TEST_COV_PAGE);
    memset(cov_pages, 0, sizeof(cov_pages));
    cov_page_count = COV_PAGES; /* full: no page opens */
    assert(!cov_page_open((uintptr_t)pages) && cov_page_count == COV_PAGES);
    cov_page_count = 0;
    assert(VirtualQuery(pages, &m, sizeof(m)) == sizeof(m) && m.Protect == PAGE_EXECUTE_READ);
    VirtualFree(pages, 0, MEM_RELEASE);
    VirtualFree(reserved, 0, MEM_RELEASE);
}
static void test_coverage_win_list_write(const WCHAR *path, const char *text, size_t size) {
    FILE *file = _wfopen(path, L"wb");
    assert(file && fwrite(text, 1, size, file) == size && !fclose(file));
}
static void test_coverage_win_list(void) {
    WCHAR path[MAX_PATH + 16];
    DWORD n = GetModuleFileNameW(NULL, path, MAX_PATH);
    assert(n && n < MAX_PATH);
    while (n && path[n - 1] != L'\\' && path[n - 1] != L'/') {
        n--;
    }
    memcpy(path + n, L"coverage.txt", sizeof(L"coverage.txt"));
    DeleteFileW(path); /* this program's folder: a test's own file */
    assert(!cov_armed && !cov_count);
    const unsigned invalid = cov_invalid;
    assert(!cov_load()); /* no list */
    const unsigned long long first = (uintptr_t)test_coverage_win_text - (uintptr_t)image,
                             second = (uintptr_t)test_coverage_win_pages - (uintptr_t)image;
    char text[96];
    const int length = snprintf(text, sizeof(text), "# two functions\r\n0x%llx\r\n%llX \n", first, second);
    assert(length > 0 && length < (int)sizeof(text));
    test_coverage_win_list_write(path, text, (size_t)length);
    assert(cov_load() && cov_count == 2 && cov_invalid == invalid);
    assert(cov_sites[0].address == (uintptr_t)image + first &&
           cov_sites[1].address == (uintptr_t)image + second);
    cov_count = 0;
    memset(cov_table, 0, sizeof(cov_table));
    memset(cov_sites, 0, 2 * sizeof(*cov_sites));
    const size_t over = COV_MAX * 20u + 1u; /* past the list's buffer: refused, not cut */
    char *comment = malloc(over);
    assert(comment);
    memset(comment, ' ', over);
    comment[0] = '#';
    test_coverage_win_list_write(path, comment, over);
    free(comment);
    assert(!cov_load() && !cov_count);
    assert(DeleteFileW(path));
    cov_text_image = NULL;
}
static void test_coverage_win(void) {
    unsigned char *const prior_image = image;
    const unsigned prior_build = x4_build;
    static unsigned char entry_bytes[32] = "an entry as the file holds it.."; /* .data: on disk too */
    HMODULE self = NULL;
    assert(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, NULL, &self) && self);
    memcpy(&image, &self, sizeof(image)); /* this program's own image */
    x4_build = 0;
    test_coverage_win_text(entry_bytes);
    test_coverage_win_entry(entry_bytes);
    test_coverage_win_pages();
    test_coverage_win_list();
    image = prior_image;
    x4_build = prior_build;
    printf("x4 coverage (Windows): .text bounds, entries against the file, pages opened once and put "
           "back, the list next to the program PASS\n");
}
