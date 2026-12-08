/* Nav local hold: this client's own view never makes X4 refresh a ship's navigation state.
 * A refresh writes simulation state whenever some thread asks for a ship's transform, so a client's own view
 * would write it at moments of its own. One hook on X4's refresh holds those calls; the walk refreshes.
 * Turn on: native_gate_nav_local_hold, on in every session.
 * Limits: Windows gate. The hook is installed before the first admitted step and checked every tick.
 * History: docs/native/history/nav_refresh_watch.md (shared with the watch) */

/* How it works.
 * The entry of X4's RefreshFromPathingState jumps to a stub on our page; a trampoline there replays the
 * entry's first instruction and goes on into X4's function. The hook predicts from the original's own test
 * whether a call would refresh. The hold returns at once for such a call inside one of this client's own
 * phases, as the original does when the controller is current; the walk then refreshes it at the step's time.
 * The hook also carries two diagnostics: the watch and the store counts
 * (diagnostics/watches/nav_refresh_watch.h, which includes this file). */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in diagnostics/watches/lua/nav_refresh_watch_lua.h.
 *   nlh_arm()                   lua_nav_local_hold: the probe, before the first admitted step
 *   nrw_install()               nlh_arm, and the diagnostics' arming: the hook, once
 *   nrw_hook(controller, ...)   called by X4 through the patched entry, on any thread
 *   nrw_walk_refresh()          determinism/navigation/path_determinism.h and path_stamp.h: the walk
 *   nrw_overlaps, nrw_unpatch_copy   the gate's pin and copy helpers: X4's own bytes under the patch
 *   nrw_check()                 every gate tick while installed: rows flushed, site still ours, else stop 198
 *   nrw_owned()                 the gate's ownership list
 *   nrw_restore()               finish(), at the stop: the hold ends, X4's bytes back
 *   nlh_status, nlh_take_rows   the Lua status and row functions */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_nav_local_hold   on in every session: this client's own view never refreshes
 *   Stop reason: NRW_STOP_REASON, the entry or our page changed.
 *   Status: nlh_status (NAV_LOCAL_HOLD); rows: nlh_take_rows. */

/* ---- X4 facts and state ---- */

#define NRW_STOP_REASON 198u
#define NRW_ENTRY 0xea2a20u
#define NRW_RESUME 0xea2a25u
#define NRW_SIZE 537u
#define NRW_SHA "d301bea94b279ddce92ced403bafdd17a90ed2eb83c5cc5944cf2ae600fc4a4f"
#define NRW_SELECTOR 0x38f4ee4u
#define NRW_STAMP 0xc0u
#define NRW_CURSOR 0xc8u
#define NRW_OWNER 0x28u
#define NRW_PAGE_ANCHOR 0xea0000u
#define NRW_STUB 0x00u
#define NRW_TRAMP 0x20u
#define NRW_CODE 0x40u
static const unsigned char nrw_original[5] = {0x48, 0x89, 0x74, 0x24, 0x20};
typedef uint64_t (*nrw_fn)(void *, void *, void *, void *);
/* The hook: installed at arming on the UI thread, restored by the gate thread; nrw_any is read by
 * the gate's copy helpers on any thread. */
static int nrw_installed, nrw_restored;
static unsigned char *nrw_page;
static volatile LONG nrw_any;
/* The hold's state: on, its counts (UI thread only), the rows' (owner, caller) pairs. */
#define NLH_ROWS 32u
static volatile LONG nlh_on;
static uint64_t nlh_held, nlh_ticks, nlh_tick_last, nlh_first_tick, nlh_first_owner, nlh_last_owner;
static uint64_t nlh_scopes[5];
static uint64_t nlh_pair_owner[NLH_ROWS];
static uintptr_t nlh_pair_caller[NLH_ROWS];
static unsigned nlh_pairs;
static char nlh_text[NLH_ROWS * 640u];
static size_t nlh_text_used; /* the rows the probe logs (gate.nav_local_hold_rows) */
static const char *nlh_stage = "idle";
/* The passengers' switches and counts, read by the hook. The watch's window is armed (the hook may be
 * installed for the hold alone); its window and owner filter; the watch's counters; the store counts' and
 * the store owner's switches. diagnostics/watches/nav_refresh_watch.h arms them. */
static volatile LONG nrw_watching;
static uint64_t nrw_from, nrw_to, nrw_owner_only;
#define NRW_FRAMES 14u
static volatile LONG64 nrw_calls_ui, nrw_calls_other, nrw_refresh_ui, nrw_refresh_other, nrw_lost, nrw_rows,
        nrw_dropped, nrw_failures;
static volatile LONG nst_counting, nst_owner_on;
static const char *nrw_stage = "idle";
/* The passengers' functions, in diagnostics/watches/nav_refresh_watch.h. */
static void nrw_append(const char *row, int n);
static void nrw_flush(void);
static void nst_note(DWORD me, uintptr_t caller, uintptr_t controller, int held, uint64_t tick);
static int nst_walk_call(DWORD me);
static int nst_holds(DWORD me);

/* ---- The original's test, read before it runs ---- */

/* The calling thread's game time (the X4 TLS block +0x300 once its +0x10 flag is set); 0 when not yet. */
static int nrw_thread_now(double *now) {
    /* direct reads: the original reads the same words next */
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    if (!slots || !slots[0] || !((volatile unsigned char *)slots[0])[0x10]) {
        return 0;
    }
    memcpy(now, (const unsigned char *)slots[0] + 0x300, 8);
    return 1;
}
/* What the original's test sees: the stamp, the cursor, the owner's ID; refresh when it would refresh. */
typedef struct {
    int ok, refresh, have_now;
    double now, stamp;
    uint32_t sel, cursor;
    uint64_t owner;
} nrw_before;
/* The original's test, read before it runs: now past the stamp, the selector not the cursor. */
static void nrw_read_before(const unsigned char *nav, uint32_t sel, int have_now, double now, nrw_before *b) {
    memset(b, 0, sizeof(*b));
    b->sel = sel;
    b->have_now = have_now;
    b->now = now;
    unsigned char *owner = NULL; /* direct reads: the controller's words the original reads next */
    if (!nav) {
        return;
    }
    memcpy(&b->stamp, nav + NRW_STAMP, 8);
    memcpy(&b->cursor, nav + NRW_CURSOR, 4);
    memcpy(&owner, nav + NRW_OWNER, 8);
    if (owner) {
        memcpy(&b->owner, owner + 8, 8);
    }
    b->ok = 1;
    b->refresh = have_now && now > b->stamp && sel != b->cursor;
}

/* ---- Row text (the hold's rows and the watch's) ---- */

/* One row. kind: NAV_REFRESH (the watch's) or NAV_LOCAL_HOLD (the hold's); held: the hold kept the call from
 * running (won is then 0); scope: the hold's phase name (NULL none). */
static int nrw_row_kind(char *out, size_t capacity, const char *kind, uint64_t tick, int ui, uintptr_t caller,
                        const nrw_before *b, int won, int held, const char *scope, const char *frames) {
    uint64_t sb, nb;
    memcpy(&sb, &b->stamp, 8);
    memcpy(&nb, &b->now, 8);
    char now_text[20];
    if (b->have_now) {
        snprintf(now_text, sizeof(now_text), "%016llx", (unsigned long long)nb);
    } else {
        strcpy(now_text, "-");
    }
    status_row row = status_begin(out, capacity);
    status_word(&row, "[X4LAN]");
    status_word(&row, "NATIVE_GATE");
    status_separate(&row);
    status_append_text(&row, kind);
    status_u64(&row, "tick", tick);
    status_uint(&row, "thread", GetCurrentThreadId());
    status_int(&row, "ui", ui);
    status_hex_u64(&row, "caller", caller);
    status_hex64(&row, "nav", b->owner);
    status_uint(&row, "sel", b->sel);
    status_uint(&row, "cursor_before", b->cursor);
    status_hex64(&row, "t_before", sb);
    status_text(&row, "now", now_text);
    status_key(&row, "won");
    status_append_int(&row, won);
    status_append_text(&row, held ? " held=1" : "");
    status_append_text(&row, scope ? " scope=" : "");
    status_append_text(&row, scope ? scope : "");
    status_append_text(&row, frames[0] ? " frames=" : "");
    status_append_text(&row, frames);
    status_append_text(&row, "\r\n");
    return status_end(&row);
}
static int nrw_row(char *out, size_t capacity, uint64_t tick, int ui, uintptr_t caller, const nrw_before *b,
                   int won, const char *frames) {
    return nrw_row_kind(out, capacity, "NAV_REFRESH", tick, ui, caller, b, won, 0, NULL, frames);
}
/* The calling stack's frames in the image, as image offsets (the owner filter's rows). */
static void nrw_frames(char *out, size_t capacity) {
    void *stack[NRW_FRAMES + 4];
    const USHORT got = unwind_capture(1, NRW_FRAMES + 4, stack, NULL);
    const uintptr_t low = (uintptr_t)image, high = low + 0x6fa9000u;
    size_t at = 0;
    unsigned n = 0;
    out[0] = 0;
    for (USHORT i = 0; i < got && n < NRW_FRAMES && at + 12 < capacity; i++) {
        if ((uintptr_t)stack[i] >= low && (uintptr_t)stack[i] < high) {
            at += (size_t)snprintf(out + at, capacity - at, "%s%llx", n++ ? "," : "",
                                   (unsigned long long)(X4R(stack[i])));
        }
    }
}

/* ---- The hold ---- */

enum {
    NLH_NONE = 0,
    NLH_UI = 1,
    NLH_DISPATCH = 2,
    NLH_PRESENT = 3,
    NLH_RENDER = 4,
    NLH_VIEW = 5
};
static const char *const nlh_scope_names[6] = {"-", "ui", "dispatch", "present", "render", "view"};
/* The read selector's word in the running build (set at the install). */
static volatile uint32_t *nrw_selector;
/* Which of this client's own phases the calling thread is in: uirep_local_phase's set (read here without its
 * counter) and a client-only view call. NLH_NONE on any other thread, outside them, and inside the claims'
 * damage, which is the simulation's. Every flag is the UI thread's own: plain reads. */
static unsigned nlh_scope(void) {
    const DWORD me = GetCurrentThreadId();
    if (me != ui_thread) {
        return NLH_NONE;
    }
    const unsigned scope = pres_open                                    ? NLH_PRESENT
                           : render_rng_in_slot                         ? NLH_RENDER
                           : uirep_dispatch_depth > 0                   ? NLH_DISPATCH
                           : rid_scope_thread && rid_scope_thread == me ? NLH_VIEW
                           : uirep_ui_depth > 0                         ? NLH_UI
                                                                        : NLH_NONE;
    return scope && hitn_apply_depth ? NLH_NONE : scope;
}
/* 1: the hold keeps this call in a local phase (scope) from running, since the original would refresh.
 * Counted. A new (owner, caller) pair keeps a NAV_LOCAL_HOLD row with the stack for the probe (the first
 * NLH_ROWS). A watch window over the tick writes its NAV_REFRESH row with held=1 to the watch's sink. */
static int nlh_hold(const unsigned char *nav, unsigned scope, uint32_t sel, int have_now, double now,
                    uint64_t tick, uintptr_t caller, nrw_before *b) {
    if (!scope || scope > NLH_VIEW) {
        return 0;
    }
    nrw_read_before(nav, sel, have_now, now, b);
    if (!b->ok || !b->refresh) {
        return 0;
    }
    if (!nlh_held++) {
        nlh_first_tick = tick;
        nlh_first_owner = b->owner;
    }
    if (nlh_ticks == 0 || tick != nlh_tick_last) {
        ++nlh_ticks;
        nlh_tick_last = tick;
    }
    nlh_last_owner = b->owner;
    ++nlh_scopes[scope - 1];
    unsigned i = 0;
    while (i < nlh_pairs && !(nlh_pair_owner[i] == b->owner && nlh_pair_caller[i] == caller)) {
        ++i;
    }
    char frames[NRW_FRAMES * 12 + 4];
    frames[0] = 0;
    char row[600];
    if (i == nlh_pairs && nlh_pairs < NLH_ROWS) {
        nlh_pair_owner[nlh_pairs] = b->owner;
        nlh_pair_caller[nlh_pairs] = caller;
        ++nlh_pairs;
        nrw_frames(frames, sizeof(frames));
        static const char prefix[] = "[X4LAN] NATIVE_GATE ";
        const int n = nrw_row_kind(row, sizeof(row), "NAV_LOCAL_HOLD", tick, 1, caller, b, 0, 1,
                                   nlh_scope_names[scope], frames);
        /* the row without the prefix and the \r\n */
        const size_t body = n > (int)(sizeof(prefix) + 1) ? (size_t)n - (sizeof(prefix) - 1) - 2 : 0;
        if (body && nlh_text_used + body + 1 <= sizeof(nlh_text)) {
            memcpy(nlh_text + nlh_text_used, row + sizeof(prefix) - 1, body);
            nlh_text_used += body;
            nlh_text[nlh_text_used++] = '\n';
        }
    }
    if (nrw_watching && nrw_to && tick >= nrw_from && tick <= nrw_to &&
        (!nrw_owner_only || b->owner == nrw_owner_only)) {
        if (nrw_owner_only && !frames[0]) {
            nrw_frames(frames, sizeof(frames));
        }
        const int n = nrw_row_kind(row, sizeof(row), "NAV_REFRESH", tick, 1, caller, b, 0, 1,
                                   nlh_scope_names[scope], frames);
        if (n) {
            nrw_append(row, n);
        } else {
            InterlockedIncrement64(&nrw_dropped);
        }
    }
    return 1;
}

/* ---- The hook's dispatch ---- */

/* X4's refresh, entered through the stub: the store owner, the hold, then the watch; else X4's original. */
static __attribute__((noinline)) uint64_t nrw_hook(void *nav, void *a2, void *a3, void *a4) {
    const DWORD me = GetCurrentThreadId();
    const int ui = me == ui_thread;
    if ((nst_counting || nst_owner_on) && !nst_walk_call(me)) {
        double now = 0.0;
        nrw_before b;
        const int have_now = nrw_thread_now(&now);
        nrw_read_before((const unsigned char *)nav, *nrw_selector, have_now, now, &b);
        if (b.ok && b.refresh) {
            const int held = nst_holds(me);
            const uintptr_t caller = X4R((uintptr_t)__builtin_return_address(0));
            if (nst_counting) {
                nst_note(me, caller, (uintptr_t)nav, held, stats.issued);
            }
            if (held) {
                if (nrw_watching && nrw_to && stats.issued >= nrw_from && stats.issued <= nrw_to &&
                    (!nrw_owner_only || b.owner == nrw_owner_only)) {
                    char frames[NRW_FRAMES * 12 + 4];
                    frames[0] = 0;
                    if (nrw_owner_only) {
                        nrw_frames(frames, sizeof(frames));
                    }
                    char row[600];
                    const int n = nrw_row_kind(row, sizeof(row), "NAV_REFRESH", stats.issued, ui, caller, &b,
                                               0, 1, "owner", frames);
                    if (n) {
                        nrw_append(row, n);
                    } else {
                        InterlockedIncrement64(&nrw_dropped);
                    }
                }
                return 0; /* as the original returns when the cursor is current: nothing written */
            }
        }
    }
    if (ui && nlh_on) {
        const unsigned scope = nlh_scope();
        if (scope) {
            double now = 0.0;
            nrw_before b;
            const int have_now = nrw_thread_now(&now);
            if (nlh_hold((const unsigned char *)nav, scope, *nrw_selector, have_now, now, stats.issued,
                         X4R((uintptr_t)__builtin_return_address(0)), &b)) {
                return 0; /* as the original returns when the cursor is current: nothing written */
            }
        }
    }
    if (!nrw_watching) {
        return ((nrw_fn)(void *)(nrw_page + NRW_TRAMP))(nav, a2, a3, a4);
    }
    InterlockedIncrement64(ui ? &nrw_calls_ui : &nrw_calls_other);
    uint32_t sel = 0;
    double now = 0.0;
    nrw_before b;
    const int have_now = nrw_thread_now(&now);
    sel = *(volatile uint32_t *)(X4P(NRW_SELECTOR));
    nrw_read_before((const unsigned char *)nav, sel, have_now, now, &b);
    const uintptr_t caller = X4R((uintptr_t)__builtin_return_address(0));
    const uint64_t result = ((nrw_fn)(void *)(nrw_page + NRW_TRAMP))(nav, a2, a3, a4);
    if (b.ok && b.refresh) {
        InterlockedIncrement64(ui ? &nrw_refresh_ui : &nrw_refresh_other);
        const uint32_t after = *(volatile uint32_t *)((unsigned char *)nav + NRW_CURSOR);
        const int won = after == sel;
        if (!won) {
            InterlockedIncrement64(&nrw_lost);
        }
        const uint64_t tick = stats.issued;
        if (nrw_to && tick >= nrw_from && tick <= nrw_to && (!nrw_owner_only || b.owner == nrw_owner_only)) {
            char frames[NRW_FRAMES * 12 + 4];
            frames[0] = 0;
            if (nrw_owner_only) {
                nrw_frames(frames, sizeof(frames));
            }
            char row[512];
            const int n = nrw_row(row, sizeof(row), tick, ui, caller, &b, won, frames);
            if (n) {
                nrw_append(row, n);
            } else {
                InterlockedIncrement64(&nrw_dropped);
            }
        }
    }
    return result;
}

/* ---- The walk's direct call ---- */

/* The path determinism walk's refresh (native_gate_path_det_fast): X4's original through the trampoline when
 * the hook would run the walk's calls unchanged. That is: the hook installed for the hold alone, no watch
 * window (which records every call), and the walk's thread in none of the hold's phases (read at the walk's
 * start and end). The store counter and owner skip the walk's own calls already. NULL: call the entry, as
 * before. */
static void *nrw_walk_refresh(void) {
    if (!nrw_installed || !nrw_page || nrw_watching) {
        return NULL;
    }
    if (nlh_on && nlh_scope() != NLH_NONE) {
        return NULL;
    }
    return nrw_page + NRW_TRAMP;
}

/* ---- The page and the entry (determinism/flight/safe_pos_order.h's scheme) ---- */

/* The page's code: the stub's jump to the hook, then the trampoline (X4's first instruction, a jump back). */
static void nrw_code(unsigned char out[NRW_CODE]) {
    memset(out, 0xcc, NRW_CODE);
    spo_jump_to(out + NRW_STUB, (const void *)nrw_hook);
    memcpy(out + NRW_TRAMP, nrw_original, 5);
    spo_jump_to(out + NRW_TRAMP + 5, (const void *)(X4P(NRW_RESUME)));
}
/* The page is within a rel32 jump of the entry. */
static int nrw_reach(const unsigned char *page) {
    const intptr_t d = (intptr_t)(page + NRW_STUB) - (intptr_t)(X4P(NRW_ENTRY) + 5);
    return d > INT32_MIN + 0x2000 && d < INT32_MAX - 0x2000;
}
/* A page near X4's code, searched outward in 64 KB steps. */
static unsigned char *nrw_alloc_page(void) {
    const uintptr_t at = (uintptr_t)(X4P(NRW_PAGE_ANCHOR)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            const uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            if (nrw_reach(p)) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int nrw_write_page(void) {
    DWORD old, ignored;
    if (!VirtualProtect(nrw_page, 0x1000, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(nrw_page, 0xcc, 0x1000);
    nrw_code(nrw_page);
    if (!VirtualProtect(nrw_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), nrw_page, 0x1000);
    return 1;
}
static int nrw_page_ok(void) {
    unsigned char want[NRW_CODE];
    if (!nrw_page) {
        return 0;
    }
    nrw_code(want);
    return !memcmp(nrw_page, want, NRW_CODE);
}
static void nrw_patch_bytes(unsigned char out[5]) {
    const int32_t rel = (int32_t)((intptr_t)(nrw_page + NRW_STUB) - (intptr_t)(X4P(NRW_ENTRY) + 5));
    out[0] = 0xe9;
    memcpy(out + 1, &rel, 4);
}
/* The entry: 0 X4's own bytes, 1 our jump, -1 anything else. */
static int nrw_state(void) {
    unsigned char now[5], ours[5];
    memcpy(now, (const void *)(X4P(NRW_ENTRY)), 5);
    if (!memcmp(now, nrw_original, 5)) {
        return 0;
    }
    if (nrw_page && nrw_reach(nrw_page)) {
        nrw_patch_bytes(ours);
        if (!memcmp(now, ours, 5)) {
            return 1;
        }
    }
    return -1;
}
/* X4's whole function is the pinned one. */
static int nrw_pins(void) {
    static unsigned char body[NRW_SIZE];
    return read_local(X4P(NRW_ENTRY), body, NRW_SIZE) && hash_ok(body, NRW_SIZE, NRW_SHA) &&
           !memcmp(body, nrw_original, 5);
}
/* For the gate's pins and copies: whether a range covers our patch, and X4's own bytes in a copy of it. */
static int nrw_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&nrw_any || !image || !source || !bytes) {
        return 0;
    }
    const uintptr_t a = (uintptr_t)source, lo = (uintptr_t)(X4P(NRW_ENTRY)), hi = lo + 5;
    return a < hi && a + bytes > lo;
}
static void nrw_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!nrw_overlaps(source, bytes)) {
        return;
    }
    const uintptr_t a = (uintptr_t)source, lo = (uintptr_t)(X4P(NRW_ENTRY));
    for (unsigned i = 0; i < 5; i++) {
        if (lo + i >= a && lo + i < a + bytes) {
            ((unsigned char *)copy)[lo + i - a] = nrw_original[i];
        }
    }
}
/* No frozen thread stands inside the entry's first five bytes. */
static int nrw_window_clear(void) {
    const uintptr_t entry = (uintptr_t)(X4P(NRW_ENTRY));
    for (unsigned i = 0; i < pmath_frozen_count; i++) {
        CONTEXT c;
        memset(&c, 0, sizeof(c));
        c.ContextFlags = CONTEXT_CONTROL;
        if (!GetThreadContext(pmath_frozen[i], &c)) {
            return 0;
        }
        if (c.Rip > entry && c.Rip < entry + 5) {
            return 0;
        }
    }
    return 1;
}
/* Writes our jump (install) or X4's bytes back with every other thread frozen; retried up to 200 times. */
static int nrw_switch(int install) {
    unsigned char ours[5];
    nrw_patch_bytes(ours);
    if (install) {
        InterlockedExchange(&nrw_any, 1);
    }
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        if (!pmath_freeze()) {
            break;
        }
        if (!nrw_window_clear()) {
            pmath_thaw();
            Sleep(1);
            continue;
        }
        const int ok =
                view_cas_bytes(NRW_ENTRY, install ? nrw_original : ours, install ? ours : nrw_original, 5);
        pmath_thaw();
        if (ok != install) {
            InterlockedExchange(&nrw_any, 0);
        }
        return ok;
    }
    if (install) {
        InterlockedExchange(&nrw_any, 0);
    }
    return 0;
}
/* The entry hook for either user (the watch, the hold): UI thread, before the first admitted frame; once. */
static int nrw_install(void) {
    if (nrw_installed) {
        return 1;
    }
    if (!stats.active || stats.issued || (boot_mode && boot_phase) || GetCurrentThreadId() != ui_thread) {
        nrw_stage = "state";
        return 0;
    }
    if (!nrw_pins()) {
        nrw_stage = "pins";
        return 0;
    }
    if (nrw_state() != 0) {
        nrw_stage = "entry";
        return 0;
    }
    if (!nrw_page) {
        nrw_page = nrw_alloc_page();
    }
    if (!nrw_page || !nrw_write_page() || !nrw_page_ok()) {
        nrw_stage = "page";
        return 0;
    }
    nrw_selector = (volatile uint32_t *)(X4P(NRW_SELECTOR));
    nrw_restored = 0;
    if (!nrw_switch(1)) {
        nrw_stage = "busy";
        return 0;
    }
    nrw_installed = 1;
    nrw_stage = "armed";
    return 1;
}

/* ---- Arming the hold, its rows and status ---- */

/* gate.nav_local_hold(): the hold on (UI thread, before the first admitted frame). Again: 1, no change. */
static int nlh_arm(void) {
    if (nlh_on) {
        return 1;
    }
    if (!stats.active || stats.issued || (boot_mode && boot_phase) || GetCurrentThreadId() != ui_thread) {
        nlh_stage = "state";
        return 0;
    }
    nlh_held = nlh_ticks = nlh_tick_last = nlh_first_tick = nlh_first_owner = nlh_last_owner = 0;
    nlh_pairs = 0;
    memset(nlh_scopes, 0, sizeof(nlh_scopes));
    if (!nrw_install()) {
        nlh_stage = nrw_stage;
        return 0;
    }
    InterlockedExchange(&nlh_on, 1);
    nlh_stage = "armed";
    return 1;
}
/* The hold's rows since the last call, one a line (the probe logs them), and cleared; 0 none. */
static size_t nlh_take_rows(char *out, size_t capacity) {
    const size_t n = nlh_text_used <= capacity ? nlh_text_used : 0;
    if (n) {
        memcpy(out, nlh_text, n);
    }
    nlh_text_used = 0;
    return n;
}
/* The NAV_LOCAL_HOLD status row. */
static int nlh_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "on", nlh_on);
    status_text(&row, "stage", nlh_stage);
    status_int(&row, "installed", nrw_installed);
    status_u64(&row, "held", nlh_held);
    status_u64(&row, "ticks", nlh_ticks);
    status_key(&row, "first");
    status_append_u64(&row, nlh_first_tick);
    status_append_text(&row, ":");
    status_append_hex_u64(&row, nlh_first_owner);
    status_key(&row, "last");
    status_append_u64(&row, nlh_tick_last);
    status_append_text(&row, ":");
    status_append_hex_u64(&row, nlh_last_owner);
    status_u64(&row, "ui", nlh_scopes[0]);
    status_u64(&row, "dispatch", nlh_scopes[1]);
    status_u64(&row, "present", nlh_scopes[2]);
    status_u64(&row, "render", nlh_scopes[3]);
    status_u64(&row, "view", nlh_scopes[4]);
    status_uint(&row, "pairs", nlh_pairs);
    return status_end(&row);
}

/* ---- Ownership, check, restore ---- */

static int nrw_owned(void) {
    return !nrw_installed || (nrw_state() == 1 && nrw_page_ok());
}
/* Every gate tick: the watch's rows flushed; 0 (stop 198) when the entry or our page changed. */
static int nrw_check(void) {
    nrw_flush();
    if (InterlockedCompareExchange64(&nrw_failures, 0, 0)) {
        return 0;
    }
    if (!nrw_owned()) {
        nrw_stage = "site_changed";
        InterlockedIncrement64(&nrw_failures);
        return 0;
    }
    return 1;
}
/* At the stop: the hold and the store owner end, X4's bytes back. */
static void nrw_restore(void) {
    InterlockedExchange(&nlh_on, 0); /* the hold ends with the gate: every call runs as X4's own from here */
    InterlockedExchange(&nst_owner_on, 0);
    InterlockedExchange(&nst_counting, 0);
    if (!nrw_installed) {
        return;
    }
    if (nrw_state() != 1) {
        nrw_stage = "restore_foreign";
        return;
    }
    if (nrw_switch(0)) {
        nrw_installed = 0;
        nrw_restored = 1;
        InterlockedExchange(&nrw_watching, 0);
        nrw_stage = "restored";
        if (nlh_stage[0] == 'a') {
            nlh_stage = "restored";
        }
        nrw_flush();
    } else {
        nrw_stage = "restore_busy";
    }
}
