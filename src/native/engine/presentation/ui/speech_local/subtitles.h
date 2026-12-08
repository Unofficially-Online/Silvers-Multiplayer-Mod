/* Speech local, part: subtitles. X4's picker, without the lines this client started muted. */

/* ---- Subtitles ---- */

/* X4's subtitle picker is ours: the same walk and choices, but a line that started here muted is left out, so
 * a line this client does not hear is not shown either. The set of lines and their timers stay X4's. */
#define SPL_PICK 0x563bb0u
#define SPL_PICK_SIZE 0xb0u
#define SPL_PICK_SHA "3062f192868831cb6f66ff4da524710bf51c66cb8e5c1321b0c700c9771e0add"
#define SPL_PICK_BEGIN 0x2f57680u /* the set's first node */
#define SPL_PICK_END 0x2f57660u /* the set's end (its header) */
#define SPL_PICK_STUB 0xa80u /* on the slots' near page, after the undock events' (0xa40, 0xa60) */
#define SPL_STARTED 256u
static const unsigned char spl_pick_head[5] = {0x48, 0x8b, 0x05, 0xc9,
                                               0x3a}; /* mov rax,[rip+0x29f3ac9] (its first five bytes) */
/* the running build's bytes (x4/builds.h X4EXPECT; the macro names the array inside itself) */
#define spl_pick_head ((const unsigned char *)X4EXPECT(SPL_PICK, spl_pick_head, 5))
static unsigned char spl_pick_patched[5];
static int spl_pick_installed;
static volatile LONG64 spl_pick_hidden;
static struct {
    const void *data;
    int muted;
} spl_started[SPL_STARTED]; /* a speak data's last start here: muted by us? */
static unsigned spl_started_at(const void *data) {
    const uintptr_t p = (uintptr_t)data;
    return (unsigned)(((p >> 4) ^ (p >> 12)) % SPL_STARTED);
}
static void spl_started_note(const void *data, int muted) {
    if (!data) {
        return;
    }
    const unsigned at = spl_started_at(data);
    spl_started[at].data = data;
    spl_started[at].muted = muted != 0;
}
static int spl_started_muted(const void *data) {
    const unsigned at = spl_started_at(data);
    return spl_started[at].data == data && spl_started[at].muted;
}
/* X4's picker with the one rule more (the set's nodes: +0 parent, +8 left, +0x10 right, +0x20 the speak
 * data). */
static void *spl_pick_in(unsigned char *begin, unsigned char *end, int filter) {
    unsigned char *node = begin, *best = NULL;
    for (unsigned guard = 0; node && node != end && guard < 4096u; guard++) {
        unsigned char *const sd = *(unsigned char **)(node + 0x20);
        const uint32_t state = *(const uint32_t *)(sd + 0x10);
        if (!(state <= 7u && ((0xc5u >> state) & 1u)) && (state == 4u || !sd[0x61])) {
            if (filter && spl_started_muted(sd)) {
                InterlockedIncrement64(&spl_pick_hidden);
            } else {
                if (!sd[0x5e]) {
                    return sd;
                }
                if (!sd[0x60] && (!best || *(const int32_t *)(sd + 0x58) > *(const int32_t *)(best + 0x58))) {
                    best = sd;
                }
            }
        }
        unsigned char *next = *(unsigned char **)(node + 0x10);
        if (next) {
            while (*(unsigned char **)(next + 8)) {
                next = *(unsigned char **)(next + 8);
            }
        } else {
            unsigned char *child = node;
            next = *(unsigned char **)node;
            for (unsigned up = 0; next && *(unsigned char **)(next + 8) != child && up < 64u; up++) {
                child = next;
                next = *(unsigned char **)next;
            }
        }
        node = next;
    }
    return best;
}
static __attribute__((noinline)) void *spl_pick(void) {
    return spl_pick_in(*(unsigned char **)(X4P(SPL_PICK_BEGIN)), X4P(SPL_PICK_END),
                       spl_armed && stats.active && GetCurrentThreadId() == ui_thread);
}
static int spl_pick_pins(const unsigned char *base) {
    return hash_ok(X4B(base, SPL_PICK), SPL_PICK_SIZE, SPL_PICK_SHA) &&
           !memcmp(X4B(base, SPL_PICK), spl_pick_head, 5);
}
static void spl_pick_install(void) {
    DWORD old, ignored;
    if (spl_pick_installed || !pslot_page || !spl_pick_pins(image)) {
        return;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return;
    }
    pview_abs_jump(pslot_page + SPL_PICK_STUB, (void *)spl_pick);
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    const int32_t rel =
            (int32_t)((intptr_t)(pslot_page + SPL_PICK_STUB) - (intptr_t)(X4B(pnat_base, SPL_PICK) + 5));
    spl_pick_patched[0] = 0xe9;
    memcpy(spl_pick_patched + 1, &rel, 4);
    memset(spl_started, 0, sizeof(spl_started));
    if (pview_cas(SPL_PICK, spl_pick_head, spl_pick_patched, 5)) {
        spl_pick_installed = 1;
    }
}
static void spl_pick_restore(void) {
    if (spl_pick_installed && pview_cas(SPL_PICK, spl_pick_patched, spl_pick_head, 5)) {
        spl_pick_installed = 0;
    }
}
