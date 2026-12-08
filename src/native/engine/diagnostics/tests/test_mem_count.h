/* diagnostics/mem_count.h: the counting wrappers keep the live totals of what the gate's own sources allocate, and the
 * status names the process's figures. */
static long long test_memc_value(const char *status, const char *key) {
    char want[32], line[400];
    snprintf(want, sizeof(want), " %s=", key);
    snprintf(line, sizeof(line), " %s", status);
    const char *at = strstr(line, want);
    assert(at);
    return strtoll(at + strlen(want), NULL, 10);
}
static void test_mem_count(void) {
    char s[320];
    const LONG64 heap0 = memc_heap_live, blocks0 = memc_heap_blocks, virtual0 = memc_virtual_live,
                 regions0 = memc_virtual_regions;
    unsigned char *a = malloc(1000), *b = calloc(10, 100);
    assert(a && b);
    assert(memc_heap_live - heap0 >= 2000 && memc_heap_blocks - blocks0 == 2);
    a = realloc(a, 5000);
    assert(a);
    assert(memc_heap_live - heap0 >= 6000 && memc_heap_blocks - blocks0 == 2);
    unsigned char *c = realloc(NULL, 300);
    assert(c && memc_heap_blocks - blocks0 == 3);
    free(a);
    free(b);
    free(c);
    free(NULL);
    assert(memc_heap_live == heap0 && memc_heap_blocks == blocks0);
    unsigned char *v = VirtualAlloc(NULL, 3 * 4096 + 5, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(v);
    assert(memc_virtual_live - virtual0 == 4 * 4096 && memc_virtual_regions - regions0 == 1);
    assert(VirtualFree(v + 4096, 4096, MEM_DECOMMIT) && memc_virtual_live - virtual0 == 3 * 4096);
    assert(VirtualFree(v, 0, MEM_RELEASE));
    assert(memc_virtual_live == virtual0 && memc_virtual_regions == regions0);
    unsigned char *r = VirtualAlloc(NULL, 1 << 20, MEM_RESERVE, PAGE_NOACCESS);
    assert(r && memc_virtual_regions - regions0 == 1 && memc_virtual_live == virtual0);
    assert(VirtualAlloc(r + 8192, 100, MEM_COMMIT, PAGE_READWRITE) && memc_virtual_live - virtual0 == 4096 &&
           memc_virtual_regions - regions0 == 1);
    assert(VirtualFree(r, 0, MEM_RELEASE) && memc_virtual_live == virtual0 &&
           memc_virtual_regions == regions0);
    const int n = memory_status(s, sizeof(s));
    assert(n > 0 && !strstr(s, "process=unread"));
    assert(test_memc_value(s, "private") > (1 << 20) && test_memc_value(s, "ws") > (1 << 20) &&
           test_memc_value(s, "peak_ws") >= test_memc_value(s, "ws"));
    assert(test_memc_value(s, "heap") == memc_heap_live &&
           test_memc_value(s, "virtual") == memc_virtual_live);
    assert(!memory_status(s, 16));
    puts("mem count ok");
}
