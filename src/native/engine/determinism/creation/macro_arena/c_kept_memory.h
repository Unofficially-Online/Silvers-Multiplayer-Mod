/* Macro arena, part kept in C in both builds: the arena's reservation (at a fixed address first) and the
 * commit of one slot inside it. The core has no call for either yet (RESHAPE/CORE-REQUESTS.md
 * "macro_arena"); the Rust module calls them by their C names. */

static unsigned char *ma_reserve(void) {
    unsigned char *p = VirtualAlloc((void *)(uintptr_t)MA_BASE, MA_REGION, MEM_RESERVE, PAGE_NOACCESS);
    return p ? p : VirtualAlloc(NULL, MA_REGION, MEM_RESERVE, PAGE_NOACCESS);
}
/* One slot committed and zeroed; 0 when Windows refuses. */
static int ma_commit(unsigned char *p) {
    if (!VirtualAlloc(p, MA_SLOT, MEM_COMMIT, PAGE_READWRITE)) {
        return 0;
    }
    memset(p, 0, MA_SLOT);
    return 1;
}
