/* Script RNG MD checks, kept C (both builds): a block's prepare and its 16-byte compare-and-swap
 * (`unsigned __int128` values, which the Rust interface does not pass). Rust calls them by imports. */

static int md_timed_swap(unsigned i, unsigned __int128 expected, unsigned __int128 value) {
    unsigned char *block = X4P((md_timed_site[i] & ~15u));
    DWORD old, ignored;
    if (!VirtualProtect(block, 16, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 actual = __sync_val_compare_and_swap((unsigned __int128 *)block, expected, value);
    VirtualProtect(block, 16, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), block, 16);
    return actual == expected;
}
/* Original and patched block of site i: E8 to 0x111c290 becomes E8 to the thunk. */
static int md_timed_prepare(unsigned i) {
    uint32_t site = md_timed_site[i], at = site & 15u;
    unsigned char bytes[16];
    int32_t rel;
    if (at > 11 || !read_local(X4P((site & ~15u)), bytes, 16) || bytes[at] != 0xe8) {
        return 0;
    }
    memcpy(&rel, bytes + at + 1, 4);
    if ((uintptr_t)(X4P(site) + 5) + (intptr_t)rel != (uintptr_t)(X4P(MD_TIMED_CHECK))) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + MD_TIMED_THUNK) - (intptr_t)(X4P(site) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    memcpy(&md_timed_original[i], bytes, 16);
    rel = (int32_t)distance;
    memcpy(bytes + at + 1, &rel, 4);
    memcpy(&md_timed_patched[i], bytes, 16);
    return 1;
}
