/* Input feedback: X4's notice of an input shows only on the screen of the player whose input it is.
 * Every client replays every player's inputs, so one player's key showed its ticker or HUD line everywhere.
 * X4's feedback worker jumps here: on the input's own client it runs as it came, elsewhere without the text.
 * No voice line in a session: speaking it is each PC's own option, and speech is simulation state.
 * Turn on: with native_gate_speech_local (on in every session; Windows gate). Status inside SPEECH_LOCAL.
 * History: docs/native/history/input_feedback.md */

#ifndef X4MP_RUST_INPUT_FEEDBACK /* the C module; Rust: src/native/rust/engine */
/* Entry points.
 *   ifb_install(), ifb_restore()   presentation/ui/speech_local.h: with its lines (the game's thread, the
 *                                  session's first steps), and at its stop
 *   ifb_worker(...)                called by X4: the feedback worker's entry jumps here, any thread
 *   ifb_status(out, capacity)      gate.speech_local_status: the feedback= part of the SPEECH_LOCAL row
 *   ifb_rows_text(out, capacity)   gate.speech_local_rows: the INPUT_FEEDBACK rows, after the speech rows
 * No per-tick check and no stop reason: ifb_intact() only reports in the status. */

#include "presentation/ui/input_feedback/types.h"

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
/* A ring of rows: written on the UI thread, read on the main thread. */
static ifb_row_t ifb_rows[IFB_ROWS];
static volatile LONG64 ifb_rows_written;
static LONG64 ifb_rows_read;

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
#include "presentation/ui/input_feedback/c_kept.h"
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
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/input_feedback/rust_check.h"
#endif
#else
#include "presentation/ui/input_feedback/rust.h"
#endif
