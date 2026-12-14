/* Speech local, kept C part: what writes the slots' near page (the line hooks' installs and restores,
 * the first walk's hand-written stub) and the line end's entry (its return address and frame walk). It stays
 * C until the core writes code on another module's page (RESHAPE CORE-REQUESTS.md, lane ui-b, speech_local);
 * the C module includes it here, the Rust module's shell at its end. */

static int ifb_install(void);
static void ifb_restore(void); /* presentation/ui/input_feedback.h */
static const unsigned spl_next_sites[4] = {0x562575u, 0x5628cbu, 0x564108u, 0x9f07b4u};
static const unsigned char spl_queue_head[5] = {0x44, 0x88, 0x4c, 0x24, 0x20}; /* mov [rsp+0x20],r9b */

/* ---- Subtitles ---- */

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

/* ---- The request ---- */

static void spl_queue_install(void) {
    DWORD old, ignored;
    if (spl_queue_installed || !pslot_page || !hash_ok(X4P(SPL_QUEUE), SPL_QUEUE_SIZE, SPL_QUEUE_SHA) ||
        memcmp(X4B(pnat_base, SPL_QUEUE), spl_queue_head, 5)) {
        return;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return;
    }
    pview_abs_jump(pslot_page + SPL_QUEUE_STUB, (void *)spl_queue);
    memcpy(pslot_page + SPL_QUEUE_TRAMPOLINE, spl_queue_head, 5);
    pview_abs_jump(pslot_page + SPL_QUEUE_TRAMPOLINE + 5, X4B(pnat_base, SPL_QUEUE) + 5);
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    const int32_t rel =
            (int32_t)((intptr_t)(pslot_page + SPL_QUEUE_STUB) - (intptr_t)(X4B(pnat_base, SPL_QUEUE) + 5));
    spl_queue_patched[0] = 0xe9;
    memcpy(spl_queue_patched + 1, &rel, 4);
    if (pview_cas(SPL_QUEUE, spl_queue_head, spl_queue_patched, 5)) {
        spl_queue_installed = 1;
    }
}
static void spl_queue_restore(void) {
    if (spl_queue_installed && pview_cas(SPL_QUEUE, spl_queue_patched, spl_queue_head, 5)) {
        spl_queue_installed = 0;
    }
}

/* ---- The cut and the first walk ---- */

static void spl_cut_install(void) {
    if (spl_cut_installed || !spl_queue_installed || !pslot_page || !spl_cut_pins(image)) {
        return;
    }
    if (pres_site_install(SPL_CUT_SITE, SPL_CUT, SPL_CUT_STUB, (void *)spl_cut, spl_cut_patched)) {
        spl_cut_installed = 1;
    }
}
static void spl_cut_restore(void) {
    if (spl_cut_installed && pres_site_uninstall(SPL_CUT_SITE, SPL_CUT, spl_cut_patched)) {
        spl_cut_installed = 0;
    }
}
static const unsigned char spl_first_head[5] = {0x41, 0x83, 0xfa, 0x07, 0x74};
/* The stub inside X4's walk: X4's state-7 skip, then spl_first_same with the walk's registers kept; the
 * requester's player goes on to X4's compare, another player's gets equal flags, so X4's refusal is not
 * taken. */
static void spl_first_stub_write(unsigned char *p, const void *fn, const void *compare, const void *next) {
    static const unsigned char code[70] = {
            0x41, 0x83, 0xfa, 0x07, /*  0 cmp r10d,7 */
            0x74, 0x3a, /*  4 je next (64) */
            0x51, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53, /*  6 push rcx, r8, r9, r10, r11 */
            0x48, 0x83, 0xec, 0x28, /* 15 sub rsp,0x28 */
            0x4c, 0x89, 0xc9, /* 19 mov rcx,r9 */
            0xff, 0x15, 0x2c, 0x00, 0x00, 0x00, /* 22 call [rip+44]: fn at 72 */
            0x48, 0x83, 0xc4, 0x28, /* 28 add rsp,0x28 */
            0x41, 0x5b, 0x41, 0x5a, 0x41, 0x59, 0x41, 0x58, 0x59, /* 32 pop r11, r10, r9, r8, rcx */
            0x84, 0xc0, /* 41 test al,al */
            0x74, 0x0a, /* 43 jz other (55) */
            0x45, 0x3b, 0x59, 0x58, /* 45 cmp r11d,[r9+0x58] (X4's) */
            0xff, 0x25, 0x19, 0x00, 0x00, 0x00, /* 49 jmp [rip+25]: compare at 80 */
            0x45, 0x39, 0xdb, /* 55 other: cmp r11d,r11d */
            0xff, 0x25, 0x10, 0x00, 0x00, 0x00, /* 58 jmp [rip+16]: compare at 80 */
            0xff, 0x25, 0x12, 0x00, 0x00, 0x00}; /* 64 next: jmp [rip+18]: next at 88 */
    memset(p, 0xcc, SPL_FIRST_STUB_SIZE);
    memcpy(p, code, sizeof(code));
    memcpy(p + 72, &fn, 8);
    memcpy(p + 80, &compare, 8);
    memcpy(p + 88, &next, 8);
}
static void spl_first_install(void) {
    DWORD old, ignored;
    if (spl_first_installed || !spl_queue_installed || !pslot_page || !spl_first_pins(image) ||
        memcmp(X4B(pnat_base, SPL_FIRST_SITE), spl_first_head, 5)) {
        return;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return;
    }
    spl_first_stub_write(pslot_page + SPL_FIRST_STUB, (const void *)spl_first_same,
                         X4B(pnat_base, SPL_FIRST_COMPARE), X4B(pnat_base, SPL_FIRST_NEXT));
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    const int32_t rel = (int32_t)((intptr_t)(pslot_page + SPL_FIRST_STUB) -
                                  (intptr_t)(X4B(pnat_base, SPL_FIRST_SITE) + 5));
    spl_first_patched[0] = 0xe9;
    memcpy(spl_first_patched + 1, &rel, 4);
    if (pview_cas(SPL_FIRST_SITE, spl_first_head, spl_first_patched, 5)) {
        spl_first_installed = 1;
    }
}
static void spl_first_restore(void) {
    if (spl_first_installed && pview_cas(SPL_FIRST_SITE, spl_first_patched, spl_first_head, 5)) {
        spl_first_installed = 0;
    }
}

/* ---- Where a line ends ---- */

static const unsigned char spl_finish_head[5] = {0x48, 0x89, 0x5c, 0x24, 0x18}; /* mov [rsp+0x18],rbx */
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

/* ---- Installing the line hooks ---- */

static void spl_lines_install(void) {
    if (spl_lines_installed || spl_lines_tried || !pslot_page) {
        return;
    }
    spl_lines_tried = 1;
    (void)ifb_install(); /* the input feedback per player: its voice lines noted through the request's hook */
    spl_queue_install(); /* on its own: the four calls below read its notes when they are there */
    spl_cut_install(); /* with the request's hook: the request's player */
    spl_first_install(); /* the same player's lines alone hold a request back */
    spl_finish_install(); /* rows only */
    spl_pick_install(); /* on its own too: without the four calls below it picks as X4 does */
    if (!hash_ok(X4P(SPL_OPTION), SPL_OPTION_HEAD, SPL_OPTION_SHA) ||
        !hash_ok(X4P(SPL_SPEAKER), SPL_SPEAKER_SIZE, SPL_SPEAKER_SHA) ||
        !hash_ok(X4P(SPL_NEXT), SPL_NEXT_HEAD, SPL_NEXT_SHA)) {
        return;
    }
    unsigned done = 0;
    for (; done < 4; done++) {
        if (!pres_site_install(spl_next_sites[done], SPL_NEXT, SPL_NEXT_STUB, (void *)spl_next,
                               spl_next_patched[done])) {
            break;
        }
        /* the speak timer's block check reads this site as the original call */
        const int32_t rel = X4D(SPL_NEXT, spl_next_sites[done] + 5u);
        speak_timer_sites[done].rva = spl_next_sites[done];
        speak_timer_sites[done].original[0] = 0xe8;
        memcpy(speak_timer_sites[done].original + 1, &rel, 4);
        memcpy(speak_timer_sites[done].patched, spl_next_patched[done], 5);
        speak_timer_sites[done].on = 1;
    }
    if (done == 4 && pres_site_install(SPL_OPTION_SITE, SPL_OPTION, SPL_OPTION_STUB, (void *)spl_option,
                                       spl_option_patched)) {
        spl_lines_installed = 1;
        spl_lazy = 1;
        return; /* every call of SpeakNextLine through spl_next: the site lazily */
    }
    while (done) {
        --done;
        if (pres_site_uninstall(spl_next_sites[done], SPL_NEXT, spl_next_patched[done])) {
            speak_timer_sites[done].on = 0;
        }
    }
}
static void spl_lines_restore(void) {
    ifb_restore();
    spl_finish_restore();
    spl_first_restore();
    spl_cut_restore();
    spl_queue_restore();
    spl_pick_restore();
    if (!spl_lines_installed) {
        return;
    }
    if (spl_lazy) {
        spl_lazy = 0;
        (void)spl_site(spl_muted);
    } /* the site holds the answer again before the four calls go */
    int ok = pres_site_uninstall(SPL_OPTION_SITE, SPL_OPTION, spl_option_patched);
    for (unsigned i = 0; i < 4; i++) {
        if (pres_site_uninstall(spl_next_sites[i], SPL_NEXT, spl_next_patched[i])) {
            speak_timer_sites[i].on = 0;
        } else {
            ok = 0;
        }
    }
    if (ok) {
        spl_lines_installed = 0;
    }
    memset(spl_speakers, 0, sizeof(spl_speakers));
}
