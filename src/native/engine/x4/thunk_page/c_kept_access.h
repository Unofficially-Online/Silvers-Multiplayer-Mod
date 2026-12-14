/* Only the two Windows calls behind the page checks. The page stays read-only during a check. */
static int thunk_query_page(const unsigned char *page, thunk_page_info *out) {
    MEMORY_BASIC_INFORMATION m;
    if (!VirtualQuery(page, &m, sizeof(m))) {
        return 0;
    }
    out->state = m.State;
    out->protect = m.Protect;
    out->allocation = m.AllocationBase;
    out->base = m.BaseAddress;
    out->size = m.RegionSize;
    return 1;
}

static int thunk_copy_slot(unsigned offset, unsigned char *out, size_t size, size_t *copied) {
    return ReadProcessMemory(GetCurrentProcess(), thunk + offset, out, size, copied);
}
