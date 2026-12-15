/* Ware ID shared by loadout ordering and research. A failed read leaves a question mark. */
static void sw_ware_id_cap(const void *ware, char *out, size_t room) {
    strcpy(out, "?");
    if (!ware) {
        return;
    }
    unsigned char obj[0x100];
    if (!read_local(ware, obj, sizeof(obj))) {
        return;
    }
    for (unsigned at = 0; at + 0x20 <= sizeof(obj); at += 8) {
        uint64_t size, cap;
        memcpy(&size, obj + at + 0x10, 8);
        memcpy(&cap, obj + at + 0x18, 8);
        if (size < 2 || size > 63 || cap < size || cap > 4096) {
            continue;
        }
        char text[64];
        const void *src = cap < 16 ? (const void *)(obj + at) : NULL;
        if (!src) {
            uint64_t p;
            memcpy(&p, obj + at, 8);
            src = (const void *)(uintptr_t)p;
        }
        if (cap < 16) {
            memcpy(text, src, (size_t)size);
        } else if (!read_local(src, text, (size_t)size)) {
            continue;
        }
        int ok = 1;
        for (uint64_t k = 0; k < size && ok; k++) {
            ok = (text[k] >= 'a' && text[k] <= 'z') || (text[k] >= '0' && text[k] <= '9') || text[k] == '_';
        }
        if (!ok) {
            continue;
        }
        size_t n = size < room - 1 ? (size_t)size : room - 1;
        memcpy(out, text, n);
        out[n] = 0;
        return;
    }
}
