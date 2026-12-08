/* Speech local, part: a line's start with its owner's answer, and the rows of a line's end and of a
 * duration change. */

/* ---- Line starts ---- */

/* A start's row after X4's SpeakNextLine: the speak data's state, the line's start (+0x20, the unpaused
 * clock) and its duration (+0x18), as bits: clients whose line ends apart show which of the two differs. */
static void spl_start_answer(unsigned at, void *data) {
    uint64_t start = 0, duration = 0, offset = 0;
    uint32_t variant = 0, handle = 0;
    if (data) {
        (void)read_local((unsigned char *)data + 0x20, &start, 8);
        (void)read_local((unsigned char *)data + 0x18, &duration, 8);
        (void)read_local((unsigned char *)data + 0x30, &offset, 8);
        (void)read_local((unsigned char *)data + 0x54, &variant, 4);
        (void)read_local((unsigned char *)data + 0x14, &handle, 4);
    }
    spl_rows[at % SPL_ROWS].all = handle;
    at %= SPL_ROWS;
    spl_rows[at].state[1] = spl_data_state(data);
    spl_rows[at].start = start;
    spl_rows[at].duration = duration;
    spl_rows[at].offset = offset;
    spl_rows[at].variant = variant;
}
static void spl_next(void *data) {
    const spl_next_fn next = spl_next_original ? spl_next_original : (spl_next_fn)(X4P(SPL_NEXT));
    const int here = spl_armed && stats.active && GetCurrentThreadId() == ui_thread;
    const unsigned owner = here ? spl_speaker_owner(data) : 0;
    if (!owner) {
        if (!here) {
            next(data);
            return;
        }
        if (spl_lazy) {
            (void)spl_site(spl_muted); /* the answer of the frame this line starts in */
        }
        const unsigned at = spl_row(1, data, NULL, 0, spl_muted);
        spl_started_note(data, spl_muted);
        next(data);
        spl_start_answer(at, data);
        return;
    }
    const int before = spl_muted, mute = spl_catching_up() || stats.slot != owner;
    const unsigned at = spl_row(1, data, NULL, owner, mute);
    spl_started_note(data, mute);
    InterlockedIncrement64(mute ? &spl_lines_muted : &spl_lines_played);
    (void)spl_set(mute);
    if (spl_lazy) {
        (void)spl_site(spl_muted);
    }
    next(data);
    spl_start_answer(at, data);
    if (spl_armed) {
        (void)spl_set(before);
        if (spl_lazy && !spl_owner_depth) {
            (void)spl_site(spl_muted);
        }
    }
}

/* ---- Where a line ends (rows only) ---- */

/* OnSpeakFinished's entry jumps to spl_finish: a SPEECH_END row per call with its callers, then X4's own. */
#define SPL_FINISH 0x562590u
#define SPL_FINISH_STUB 0xac0u /* on the slots' near page (free from 0xac0 to 0xbff after the cut's) */
#define SPL_FINISH_TRAMPOLINE 0xae0u
typedef void (*spl_finish_fn)(void *, unsigned char);
static const unsigned char spl_finish_head[5] = {0x48, 0x89, 0x5c, 0x24, 0x18}; /* mov [rsp+0x18],rbx */
static unsigned char spl_finish_patched[5];
static int spl_finish_installed;
static spl_finish_fn spl_finish_original; /* tests: in place of the trampoline */
static volatile LONG64 spl_finish_calls;
static void spl_finish_row(void *data, unsigned char interrupted, uintptr_t caller) {
    const unsigned at = spl_row(3, data, NULL, spl_speaker_owner(data), 0) % SPL_ROWS;
    uint32_t index = 0;
    uint64_t start = 0, duration = 0, clock = 0;
    uintptr_t span[2] = {0, 0};
    (void)read_local((unsigned char *)data + 0x50, &index, 4);
    (void)read_local((unsigned char *)data + 0x20, &start, 8);
    (void)read_local((unsigned char *)data + 0x18, &duration, 8);
    (void)read_local(X4P(0x6b60e48u), &clock, 8);
    if (read_local((unsigned char *)data + 0x38, span, sizeof(span)) && span[1] >= span[0]) {
        spl_rows[at].count = (unsigned)((span[1] - span[0]) / 0x30);
    }
    const uintptr_t base = (uintptr_t)image;
    spl_rows[at].first = caller >= base && caller < X4B(base, 0x6fa9000u) ? X4RB(base, caller) : caller;
    spl_rows[at].result = interrupted;
    spl_rows[at].line[0] = index;
    spl_rows[at].chosen = clock;
    spl_rows[at].start = start;
    spl_rows[at].duration = duration;
    /* X4's callers above the direct one: which interruption, which request, the ticker */
    void *frames[SPL_CHAIN + 2];
    const USHORT got = spl_finish_original ? 0 : unwind_capture(1, SPL_CHAIN + 2, frames, NULL);
    for (unsigned i = 0, k = 0; i < got && k < SPL_CHAIN; i++) {
        const uintptr_t f = (uintptr_t)frames[i];
        if (f >= base && f < X4B(base, 0x6fa9000u)) {
            spl_rows[at].chain[k++] = (uint32_t)(X4RB(base, f));
        }
    }
}
__attribute__((noinline)) static void spl_finish(void *data, unsigned char interrupted) {
    const spl_finish_fn original = spl_finish_original
                                           ? spl_finish_original
                                           : (spl_finish_fn)(void *)(pslot_page + SPL_FINISH_TRAMPOLINE);
    if (spl_armed && stats.active && data && GetCurrentThreadId() == ui_thread) {
        InterlockedIncrement64(&spl_finish_calls);
        spl_finish_row(data, interrupted, (uintptr_t)__builtin_return_address(0));
    }
    original(data, interrupted);
}
static void spl_finish_install(void) {
    DWORD old, ignored;
    if (spl_finish_installed || !pslot_page || memcmp(X4B(pnat_base, SPL_FINISH), spl_finish_head, 5)) {
        return;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return;
    }
    pview_abs_jump(pslot_page + SPL_FINISH_STUB, (void *)spl_finish);
    memcpy(pslot_page + SPL_FINISH_TRAMPOLINE, spl_finish_head, 5);
    pview_abs_jump(pslot_page + SPL_FINISH_TRAMPOLINE + 5, X4B(pnat_base, SPL_FINISH) + 5);
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    const int32_t rel =
            (int32_t)((intptr_t)(pslot_page + SPL_FINISH_STUB) - (intptr_t)(X4B(pnat_base, SPL_FINISH) + 5));
    spl_finish_patched[0] = 0xe9;
    memcpy(spl_finish_patched + 1, &rel, 4);
    if (pview_cas(SPL_FINISH, spl_finish_head, spl_finish_patched, 5)) {
        spl_finish_installed = 1;
    }
}
static void spl_finish_restore(void) {
    if (spl_finish_installed && pview_cas(SPL_FINISH, spl_finish_patched, spl_finish_head, 5)) {
        spl_finish_installed = 0;
    }
}

/* ---- Duration changes (rows only) ---- */

/* spl_frame compares every speak data of the set with what it saw the frame before: a duration that changed
 * after its line's start gets a SPEECH_DUR row, which names a new writer. */
static volatile LONG64 spl_dur_changes;
static void spl_change_row(unsigned kind, void *data, uint64_t old, uint64_t now_bits, int ui) {
    const unsigned at = spl_row(kind, data, NULL, spl_speaker_owner(data), 0) % SPL_ROWS;
    uint32_t handle = 0;
    uint64_t start = 0, clock = 0;
    (void)read_local((unsigned char *)data + 0x14, &handle, 4);
    (void)read_local((unsigned char *)data + 0x20, &start, 8);
    (void)read_local(X4P(0x6b60e48u), &clock, 8);
    spl_rows[at].all = handle;
    spl_rows[at].result = ui;
    spl_rows[at].first = old;
    spl_rows[at].chosen = now_bits;
    spl_rows[at].start = start;
    spl_rows[at].duration = clock;
}
#define SPL_DURS 64u
static struct {
    const void *data;
    uint64_t start, duration;
} spl_durs[SPL_DURS];
static void spl_dur_scan(unsigned char *begin, unsigned char *end) {
    unsigned char *node = begin;
    for (unsigned guard = 0; node && node != end && guard < 4096u; guard++) {
        unsigned char *const sd = *(unsigned char **)(node + 0x20);
        uint64_t start = 0, duration = 0;
        if (sd && read_local(sd + 0x20, &start, 8) && read_local(sd + 0x18, &duration, 8)) {
            const uintptr_t p = (uintptr_t)sd;
            const unsigned at = (unsigned)(((p >> 4) ^ (p >> 12)) % SPL_DURS);
            if (spl_durs[at].data == sd && spl_durs[at].start == start && spl_durs[at].duration != duration &&
                duration) {
                InterlockedIncrement64(&spl_dur_changes);
                spl_change_row(4, sd, spl_durs[at].duration, duration, 1);
            }
            spl_durs[at].data = sd;
            spl_durs[at].start = start;
            spl_durs[at].duration = duration;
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
}
