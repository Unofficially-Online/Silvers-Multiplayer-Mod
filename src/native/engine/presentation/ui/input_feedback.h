/* Input feedback: X4's notice of an input shows only on the screen of the player whose input it is.
 * Every client replays every player's inputs, so one player's key showed its ticker or HUD line everywhere.
 * X4's feedback worker jumps here: on the input's own client it runs as it came, elsewhere without the text.
 * No voice line in a session: speaking it is each PC's own option, and speech is simulation state.
 * Turn on: with native_gate_speech_local (on in every session; Windows gate). Status inside SPEECH_LOCAL.
 * History: docs/native/history/input_feedback.md */

/* Entry points.
 *   ifb_install(), ifb_restore()   presentation/ui/speech_local.h: with its lines (the game's thread, the
 *                                  session's first steps), and at its stop
 *   ifb_worker(...)                called by X4: the feedback worker's entry jumps here, any thread
 *   ifb_status(out, capacity)      gate.speech_local_status: the feedback= part of the SPEECH_LOCAL row
 *   ifb_rows_text(out, capacity)   gate.speech_local_rows: the INPUT_FEEDBACK rows, after the speech rows
 * No per-tick check and no stop reason: ifb_intact() only reports in the status. */

/* ---- The worker's code ---- */

#define IFB_WORKER 0x1257ca0u
#define IFB_HEAD_SIZE 0x29u
#define IFB_FIRST 5u /* mov [rsp+0x10],rbx: the trampoline's copy */
#define IFB_MANAGER 0x6cf1890u
#define IFB_STATE 0x100u /* the manager's state: 2 or 4 text, 3 or 4 voice */
#define IFB_STUB 0x00u /* on the page: mov rax,ifb_worker; jmp rax */
#define IFB_TRAMPOLINE 0x20u /* the first instruction, then on at +5 */
#define IFB_ROWS 64u
static const unsigned char ifb_head[IFB_HEAD_SIZE] = {
        0x48, 0x89, 0x5c, 0x24, 0x10, 0x44, 0x89, 0x4c, 0x24, 0x20, 0x48, 0x89, 0x4c, 0x24,
        0x08, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8d,
        0x6c, 0x24, 0x80, 0x48, 0x81, 0xec, 0x80, 0x01, 0x00, 0x00, 0x45, 0x8b, 0xe0};
static const struct {
    unsigned rva, n;
    unsigned char bytes[6];
} ifb_tests[5] = {
        {0x1257e79u, 4, {0x41, 0x83, 0xfc, 0x02}}, /* cmp r12d,2: the ticker */
        // clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
    {0x1257f59u,4,{0x41,0x83,0xfc,0x03}},               /* cmp r12d,3: the HUD's line */
    {0x1257fe6u,4,{0x41,0x83,0xf9,0x02}},               /* cmp r9d,2: the voice option */
    {0x1257cd2u,6,{0x8b,0x81,0x00,0x01,0x00,0x00}},     /* mov eax,[rcx+0x100]: the state, before the text */
    {0x1257fd8u,6,{0x8b,0x81,0x00,0x01,0x00,0x00}}};    /* the same before the voice */
static const unsigned ifb_entry_calls[3]={0x12579fcu,0x1257adcu,0x1257c6bu};   /* in 0x1257950, 0x1257a20, 0x1257b00 */
// clang-format on
typedef void (*ifb_worker_fn)(void *manager, int line, int text, int voice, void *data, float value);

/* ---- State ---- */

/* The hook: the game's thread at install and restore. */
static unsigned char *ifb_page;
static unsigned char ifb_patched[5];
static int ifb_installed;
static const char *ifb_why = "off";
static ifb_worker_fn ifb_original_test; /* tests: in place of the trampoline */
static unsigned (*ifb_owner_test)(void); /* tests: the call's slot */
static uint64_t *(*ifb_word_test)(void); /* tests: the thread's simulation word */
/* The worker's counters, any thread (interlocked). */
static volatile LONG64 ifb_own, ifb_held, ifb_passed, ifb_voiced, ifb_drew;
typedef struct {
    uint64_t tick;
    uint32_t site, caller;
    int32_t line;
    uint8_t owner, kind, text, voice, state, drew;
} ifb_row_t;
/* A ring of rows: written on the UI thread, read on the main thread. */
static ifb_row_t ifb_rows[IFB_ROWS];
static volatile LONG64 ifb_rows_written;
static LONG64 ifb_rows_read;
static int view_cas_bytes(unsigned rva, const unsigned char *expected, const unsigned char *value,
                          unsigned n); /* determinism/attention/view_points/view_points.h */

/* ---- Pins ---- */

/* 1 when the worker's head, its option and state tests, and each entry's call of it are the pinned ones. */
static int ifb_pins_at(const unsigned char *base) {
    unsigned char b[IFB_HEAD_SIZE];
    if (!base || !read_local(X4B(base, IFB_WORKER), b, IFB_HEAD_SIZE) || memcmp(b, ifb_head, IFB_HEAD_SIZE)) {
        return 0;
    }
    for (unsigned i = 0; i < sizeof(ifb_tests) / sizeof(ifb_tests[0]); i++) {
        if (!read_local(X4B(base, ifb_tests[i].rva), b, ifb_tests[i].n) ||
            memcmp(b, ifb_tests[i].bytes, ifb_tests[i].n)) {
            return 0;
        }
    }
    for (unsigned i = 0; i < 3; i++) {
        int32_t rel = 0;
        if (!read_local(X4B(base, ifb_entry_calls[i]), b, 5) || b[0] != 0xe8) {
            return 0;
        }
        memcpy(&rel, b + 1, 4);
        if (X4REL(ifb_entry_calls[i] + 5u, rel) != IFB_WORKER) {
            return 0;
        }
    }
    return 1;
}

/* ---- Whose input ---- */

/* The slot whose input this call answers; 0: not a replayed input (passes as it came). */
static unsigned ifb_owner(void) {
    if (ifb_owner_test) {
        return ifb_owner_test();
    }
    if (!stats.active || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (pstk_scope_slot) {
        return pstk_scope_slot;
    }
    if (InterlockedCompareExchange(&pres_open, 0, 0)) {
        return 0;
    }
    if (InterlockedCompareExchange(&uirep_replaying, 0, 0) ||
        InterlockedCompareExchange(&pstk_replay_phase, 0, 0)) {
        return 1;
    }
    return 0;
}

/* ---- Rows ---- */

static void ifb_row(uintptr_t site, uintptr_t caller, unsigned owner, unsigned kind, int line, int text,
                    int voice, unsigned state, int drew) {
    const LONG64 at = InterlockedIncrement64(&ifb_rows_written) - 1;
    ifb_row_t *r = &ifb_rows[(uint64_t)at % IFB_ROWS];
    const uintptr_t base = (uintptr_t)image;
    r->tick = stats.issued;
    r->owner = (uint8_t)owner;
    r->kind = (uint8_t)kind;
    r->line = line;
    r->text = (uint8_t)text;
    r->voice = (uint8_t)voice;
    r->state = (uint8_t)state;
    r->drew = (uint8_t)drew;
    r->site = base && site >= base && site < X4B(base, 0x6fa9000u) ? (uint32_t)X4RB(base, site) : 0u;
    r->caller = base && caller >= base && caller < X4B(base, 0x6fa9000u) ? (uint32_t)X4RB(base, caller) : 0u;
}
/* The INPUT_FEEDBACK rows since the last call, one per line. */
static int ifb_rows_text(char *out, size_t capacity) {
    size_t n = 0;
    static const char *const kinds[3] = {"own", "held", "passed"};
    const LONG64 written = InterlockedCompareExchange64(&ifb_rows_written, 0, 0);
    if (written - ifb_rows_read > (LONG64)IFB_ROWS) {
        ifb_rows_read = written - (LONG64)IFB_ROWS;
    }
    if (capacity) {
        out[0] = 0;
    }
    while (ifb_rows_read < written && n + 200 < capacity) {
        const ifb_row_t r = ifb_rows[(uint64_t)ifb_rows_read % IFB_ROWS];
        status_row row = status_begin(out + n, capacity - n);
        status_word(&row, "INPUT_FEEDBACK");
        status_u64(&row, "tick", r.tick);
        status_uint(&row, "slot", r.owner);
        status_text(&row, "kind", kinds[r.kind < 3 ? r.kind : 2]);
        status_hex(&row, "site", r.site);
        status_hex(&row, "caller", r.caller);
        status_int(&row, "line", r.line);
        status_uint(&row, "text", r.text);
        status_uint(&row, "voice", r.voice);
        status_uint(&row, "state", r.state);
        status_key(&row, "drew");
        status_append_uint(&row, r.drew);
        status_append_text(&row, "\n");
        if (!status_fits(&row)) {
            break;
        }
        n += (size_t)status_length(&row);
        ++ifb_rows_read;
    }
    return (int)n;
}

/* ---- The call ---- */

/* Text on the input's own client only; never a voice line in a session. */
static void ifb_dispatch(uintptr_t site, uintptr_t caller, void *manager, int line, int text, int voice,
                         void *data, float value) {
    const ifb_worker_fn original =
            ifb_original_test ? ifb_original_test : (ifb_worker_fn)(void *)(ifb_page + IFB_TRAMPOLINE);
    uint32_t state = 0;
    (void)(manager && read_local((unsigned char *)manager + IFB_STATE, &state, 4));
    const unsigned owner = ifb_owner();
    const int session = stats.active != 0;
    if (session && line && voice == 2 && (state == 3u || state == 4u)) {
        InterlockedIncrement64(&ifb_voiced); /* left out */
    }
    if (!owner) {
        InterlockedIncrement64(&ifb_passed);
        if (session && GetCurrentThreadId() == ui_thread) {
            ifb_row(site, caller, 0, 2, line, text, voice, state, 0);
        }
        original(manager, line, text, session ? 0 : voice, data, value);
        return;
    }
    const unsigned own = stats.slot ? stats.slot : 1u;
    const int held = owner != own || spl_catching_up();
    uint64_t *word = ifb_word_test ? ifb_word_test() : actor_all_tls_rng();
    const uint64_t before = word ? *word : 0;
    const unsigned outer = spl_input_owner;
    spl_input_owner = owner; /* the voice line's speaker: the input's player's */
    original(manager, line, held ? 0 : text, session ? 0 : voice, data, value);
    spl_input_owner = outer;
    const int drew = word && *word != before;
    if (drew) {
        InterlockedIncrement64(&ifb_drew);
    }
    InterlockedIncrement64(held ? &ifb_held : &ifb_own);
    ifb_row(site, caller, owner, held ? 1u : 0u, line, text, voice, state, drew);
}
/* X4's worker comes here (the stub's jump): the entry it returns to, and that entry's caller (the input). */
__attribute__((noinline)) static void ifb_worker(void *manager, int line, int text, int voice, void *data,
                                                 float value) {
    const uintptr_t site = (uintptr_t)__builtin_return_address(0);
    uintptr_t caller = 0;
    if (image && !ifb_original_test) {
        void *frames[6];
        const USHORT got = unwind_capture(0, 6, frames, NULL);
        for (USHORT i = 0, seen = 0; i < got; i++) {
            const uintptr_t f = (uintptr_t)frames[i];
            if (f < (uintptr_t)image || f >= (uintptr_t)X4P(0x6fa9000u)) {
                continue;
            }
            if (seen++) {
                caller = f;
                break;
            } /* the first in the image is the entry (site), the next its caller */
        }
    }
    ifb_dispatch(site, caller, manager, line, text, voice, data, value);
}

/* ---- Install and restore ---- */

/* A page within reach of a rel32 jump from the worker. */
static unsigned char *ifb_alloc_page(void) {
    const uintptr_t at = (uintptr_t)(X4P(IFB_WORKER)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), 0x1000,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            const intptr_t d = (intptr_t)p - (intptr_t)(X4P(IFB_WORKER));
            if (d > INT32_MIN / 2 && d < INT32_MAX / 2) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static void ifb_abs_jump(unsigned char *p, const void *target) {
    p[0] = 0x48;
    p[1] = 0xb8;
    memcpy(p + 2, &target, 8);
    p[10] = 0xff;
    p[11] = 0xe0;
}
/* With speech_local's lines (spl_lines_install: the game's thread, the session's first steps). */
static int ifb_install(void) {
    if (ifb_installed) {
        return 1;
    }
    if (!image || !ifb_pins_at(image)) {
        ifb_why = "pins";
        return 0;
    }
    if (!ifb_page && !(ifb_page = ifb_alloc_page())) {
        ifb_why = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(ifb_page, 0x1000, PAGE_READWRITE, &old)) {
        ifb_why = "page";
        return 0;
    }
    memset(ifb_page, 0xcc, 0x1000);
    ifb_abs_jump(ifb_page + IFB_STUB, (const void *)ifb_worker);
    memcpy(ifb_page + IFB_TRAMPOLINE, ifb_head, IFB_FIRST);
    ifb_abs_jump(ifb_page + IFB_TRAMPOLINE + IFB_FIRST, X4P(IFB_WORKER) + IFB_FIRST);
    if (!VirtualProtect(ifb_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        ifb_why = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), ifb_page, 0x1000);
    const int32_t rel = (int32_t)((intptr_t)(ifb_page + IFB_STUB) - (intptr_t)(X4P(IFB_WORKER) + 5));
    ifb_patched[0] = 0xe9;
    memcpy(ifb_patched + 1, &rel, 4);
    ifb_own = ifb_held = ifb_passed = ifb_voiced = ifb_drew = 0;
    ifb_rows_written = ifb_rows_read = 0;
    if (!view_cas_bytes(IFB_WORKER, ifb_head, ifb_patched, 5)) {
        ifb_why = "entry";
        return 0;
    }
    ifb_installed = 1;
    ifb_why = "-";
    return 1;
}
static void ifb_restore(void) {
    if (ifb_installed && view_cas_bytes(IFB_WORKER, ifb_patched, ifb_head, 5)) {
        ifb_installed = 0;
        ifb_why = "off";
    } else if (ifb_installed) {
        ifb_why = "restore"; /* the page stays: a call inside the trampoline finishes there */
    }
}
static int ifb_intact(void) {
    return !ifb_installed || !memcmp(X4P(IFB_WORKER), ifb_patched, 5);
}

/* ---- Status ---- */

static int ifb_status(char *out, size_t capacity) {
    status_row row = status_continue(out, capacity);
    status_key(&row, "feedback");
    status_append_int(&row, ifb_installed);
    status_append_text(&row, "/");
    status_append_i64(&row, ifb_own);
    status_append_text(&row, "/");
    status_append_i64(&row, ifb_held);
    status_append_text(&row, "/");
    status_append_i64(&row, ifb_passed);
    status_append_text(&row, "/");
    status_append_i64(&row, ifb_voiced);
    status_append_text(&row, "/");
    status_append_i64(&row, ifb_drew);
    status_int(&row, "intact", ifb_intact());
    status_text(&row, "why", ifb_why);
    return status_end(&row);
}
