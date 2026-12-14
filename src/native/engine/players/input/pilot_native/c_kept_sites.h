/* Pilot native, kept C (both builds): the 16-byte compare-and-swap of an entry patch and the patch's bytes
 * (unsigned __int128 values, which the Rust interface does not pass). */

/* 16 aligned bytes of X4's code in one compare-and-swap. */
static int pnat_swap16(unsigned rva, unsigned __int128 expected, unsigned __int128 value) {
    DWORD old, ignored;
    unsigned char *p = X4B(pnat_base, rva);
    if (((uintptr_t)p & 15) || !VirtualProtect(p, 16, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 actual = __sync_val_compare_and_swap((unsigned __int128 *)p, expected, value);
    VirtualProtect(p, 16, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), p, 16);
    return actual == expected;
}
/* An entry patch: an absolute jump to target, filled to 16 bytes. */
static unsigned __int128 pnat_jump(void *target) {
    unsigned char b[16] = {0x48, 0xb8};
    unsigned __int128 v;
    memcpy(b + 2, &target, 8);
    b[10] = 0xff;
    b[11] = 0xe0;
    memset(b + 12, 0xcc, 4);
    memcpy(&v, b, 16);
    return v;
}
