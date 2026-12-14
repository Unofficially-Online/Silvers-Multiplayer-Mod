static unsigned char *unwind_room(const unsigned char *close_to, unsigned bytes) {
    bytes = (bytes + 7u) & ~7u;
    for (unsigned i = 0; i < UNWIND_ARENAS; i++) {
        if (unwind_arenas[i].at && unwind_reach(unwind_arenas[i].at, close_to) &&
            unwind_arenas[i].used + bytes <= UNWIND_ARENA) {
            unsigned char *p = unwind_arenas[i].at + unwind_arenas[i].used;
            unwind_arenas[i].used += bytes;
            return p;
        }
    }
    for (unsigned i = 0; i < UNWIND_ARENAS; i++) {
        if (unwind_arenas[i].at) {
            continue;
        }
        const uintptr_t at = (uintptr_t)close_to & ~(uintptr_t)65535;
        for (uintptr_t distance = 65536; distance < 0x60000000; distance += 65536) {
            for (int sign = -1; sign <= 1; sign += 2) {
                if (sign < 0 && distance > at) {
                    continue;
                }
                unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance),
                                                UNWIND_ARENA, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
                if (!p) {
                    continue;
                }
                if (!unwind_reach(p, close_to)) {
                    VirtualFree(p, 0, MEM_RELEASE);
                    continue;
                }
                unwind_arenas[i].at = p;
                unwind_arenas[i].used = bytes;
                return p;
            }
        }
        return NULL;
    }
    return NULL;
}
