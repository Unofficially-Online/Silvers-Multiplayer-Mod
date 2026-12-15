/* With native_gate_again, snapshot the read-only sections once before this copy installs hooks.
 * At the start menu after teardown, put back each changed aligned block and compare again.
 * Keep the DLL and its stubs loaded. Report ranges still different so release can refuse them. */
#pragma once
#define IMR_SECTIONS 12u
#define IMR_GAP 8u      /* differing bytes this close are one range (as tools/dev/x4_image_diff.py) */
#define IMR_LISTED 32u  /* range RVAs kept for the status row */
typedef struct {
    uint32_t rva, size;
} imr_section_t;
typedef struct {
    uint32_t ranges, bytes, split, listed;
    uint32_t rva[IMR_LISTED];
    uint16_t len[IMR_LISTED];
} imr_diff_t;
static struct {
    imr_section_t sections[IMR_SECTIONS];
    unsigned count;
    unsigned char *copy, *base;
    size_t bytes;
    const char *stage;
    imr_diff_t before, after;
    uint64_t blocks_restored, blocks_failed;
    int done;
} imr = {.stage = "idle"};
/* The read-only sections of the image at base (its in-memory headers), .reloc left out. */
static unsigned imr_sections_of(const unsigned char *base, imr_section_t *out, unsigned max) {
    if (!base || base[0] != 'M' || base[1] != 'Z') {
        return 0;
    }
    uint32_t pe;
    memcpy(&pe, base + 0x3c, 4);
    if (memcmp(base + pe, "PE\0\0", 4)) {
        return 0;
    }
    uint16_t sections, optional;
    memcpy(&sections, base + pe + 6, 2);
    memcpy(&optional, base + pe + 20, 2);
    const unsigned char *s = base + pe + 24 + optional;
    unsigned n = 0;
    for (unsigned i = 0; i < sections && n < max; i++, s += 40) {
        uint32_t size, rva, flags;
        memcpy(&size, s + 8, 4);
        memcpy(&rva, s + 12, 4);
        memcpy(&flags, s + 36, 4);
        if ((flags & 0x80000000u) || !size || !memcmp(s, ".reloc", 6)) {
            continue;
        }
        out[n].rva = rva;
        out[n].size = size;
        n++;
    }
    return n;
}
static int imr_take(unsigned char *base) {
    if (imr.copy || imr.done) {
        return 2;   /* once per copy of the DLL */
    }
    imr.stage = "sections";
    imr.count = imr_sections_of(base, imr.sections, IMR_SECTIONS);
    if (!imr.count) {
        return 0;
    }
    size_t total = 0;
    for (unsigned i = 0; i < imr.count; i++) {
        total += imr.sections[i].size;
    }
    imr.stage = "alloc";
    imr.copy = VirtualAlloc(NULL, total, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!imr.copy) {
        return 0;
    }
    size_t at = 0;
    for (unsigned i = 0; i < imr.count; i++) {
        memcpy(imr.copy + at, base + imr.sections[i].rva, imr.sections[i].size);
        at += imr.sections[i].size;
    }
    imr.base = base;
    imr.bytes = total;
    imr.stage = "taken";
    return 1;
}
static void imr_range_end(imr_diff_t *d, uint32_t first, uint32_t last) {
    if ((first >> 4) != (last >> 4)) {
        ++d->split;   /* across a 16-byte block edge: put back by two writes */
    }
    if (d->listed < IMR_LISTED) {
        d->rva[d->listed] = first;
        d->len[d->listed] = (uint16_t)(last - first + 1u);
        d->listed++;
    }
}
/* The ranges and bytes where the image differs from the copy now, with the first IMR_LISTED ranges' RVAs. */
static void imr_diff(imr_diff_t *d) {
    memset(d, 0, sizeof(*d));
    if (!imr.copy) {
        return;
    }
    size_t at = 0;
    for (unsigned i = 0; i < imr.count; i++) {
        const unsigned char *now = imr.base + imr.sections[i].rva, *was = imr.copy + at;
        size_t first = (size_t)-1, last = (size_t)-1;
        for (size_t k = 0; k < imr.sections[i].size; k++) {
            if (now[k] != was[k]) {
                if (last == (size_t)-1 || k - last > IMR_GAP) {
                    if (last != (size_t)-1) {
                        imr_range_end(d, imr.sections[i].rva + (uint32_t)first,
                                      imr.sections[i].rva + (uint32_t)last);
                    }
                    ++d->ranges;
                    first = k;
                }
                ++d->bytes;
                last = k;
            }
        }
        if (last != (size_t)-1) {
            imr_range_end(d, imr.sections[i].rva + (uint32_t)first, imr.sections[i].rva + (uint32_t)last);
        }
        at += imr.sections[i].size;
    }
}
static int imr_put_block(unsigned char *block, const unsigned char *was) {
    DWORD old, ignored;
    if (!VirtualProtect(block, 16, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 current, desired;
    memcpy(&current, (const void *)block, 16);
    memcpy(&desired, was, 16);
    int ok = current == desired ||
             __sync_val_compare_and_swap((unsigned __int128 *)block, current, desired) == current;
    VirtualProtect(block, 16, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), block, 16);
    return ok;
}
static int imr_restore(void) {
    if (imr.done) {
        return (int)imr.after.ranges;
    }
    if (!imr.copy) {
        imr.stage = "no_copy";
        return -1;
    }
    imr_diff(&imr.before);
    size_t at = 0;
    for (unsigned i = 0; i < imr.count; i++) {
        unsigned char *now = imr.base + imr.sections[i].rva;
        const unsigned char *was = imr.copy + at;
        for (size_t k = 0; k + 16u <= imr.sections[i].size;
             k += 16u) {   /* sections are page aligned: blocks are aligned */
            if (memcmp(now + k, was + k, 16)) {
                if (imr_put_block(now + k, was + k)) {
                    ++imr.blocks_restored;
                } else {
                    ++imr.blocks_failed;
                }
            }
        }
        const size_t tail =
                imr.sections[i].size & ~(size_t)15;   /* a section's last partial block: byte by byte */
        if (tail < imr.sections[i].size && memcmp(now + tail, was + tail, imr.sections[i].size - tail)) {
            DWORD old, ignored;
            if (VirtualProtect(now + tail, imr.sections[i].size - tail, PAGE_EXECUTE_READWRITE, &old)) {
                memcpy(now + tail, was + tail, imr.sections[i].size - tail);
                VirtualProtect(now + tail, imr.sections[i].size - tail, old, &ignored);
                ++imr.blocks_restored;
            } else {
                ++imr.blocks_failed;
            }
        }
        at += imr.sections[i].size;
    }
    imr_diff(&imr.after);
    imr.done = 1;
    imr.stage = imr.after.ranges ? "left" : "clean";
    VirtualFree(imr.copy, 0, MEM_RELEASE);
    imr.copy = NULL;
    return (int)imr.after.ranges;
}
/* Read the game start name on the UI thread. Refuse on a missing export. */
static int imr_at_start_menu(void) {
    typedef const char *(*name_fn)(void);
    const name_fn name = (name_fn)(void *)GetProcAddress(GetModuleHandleW(NULL), "GetGameStartName");
    if (!name) {
        return -1;
    }
    const char *now = name();
    return now && !strcmp(now, "startmenu");
}
/* Require a finished session and the start menu before restoring anything. */
static int imr_unhook(int used_now, int active_now, int menu) {
    if (!used_now || active_now) {
        return -2;
    }
    if (menu != 1) {
        if (!imr.done) {
            imr.stage = "not_menu";
        }
        return -3;
    }
    return imr_restore();
}
static int imr_list(char *out, size_t capacity, const imr_diff_t *d) {
    if (!d->listed) {
        return snprintf(out, capacity, "-");
    }
    size_t n = 0;
    for (uint32_t i = 0; i < d->listed && n < capacity; i++) {
        const int w =
                snprintf(out + n, capacity - n, "%s%x+%u", i ? "," : "", d->rva[i], (unsigned)d->len[i]);
        if (w < 0) {
            break;
        }
        n += (size_t)w;
    }
    if (d->listed < d->ranges && n < capacity) {
        n += (size_t)snprintf(out + n, capacity - n, ",...");
    }
    return (int)(n < capacity ? n : capacity - 1);
}
static int imr_status(char *out, size_t capacity) {
    char was[IMR_LISTED * 16 + 8], left[IMR_LISTED * 16 + 8];
    imr_list(was, sizeof(was), &imr.before);
    imr_list(left, sizeof(left), &imr.after);
    const int n = snprintf(
            out, capacity,
            "image=%s sections=%u copy_mb=%.1f before=%u/%u after=%u/%u split=%u blocks=%llu failed=%llu was=%s left=%s",
            imr.stage, imr.count, (double)imr.bytes / 1048576.0, imr.before.ranges, imr.before.bytes,
            imr.after.ranges, imr.after.bytes, imr.before.split, (unsigned long long)imr.blocks_restored,
            (unsigned long long)imr.blocks_failed, was, left);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
