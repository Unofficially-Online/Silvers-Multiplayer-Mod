/* Conversation cancel: a menu one player opens never ends another player's conversation.
 * X4 cancels the world's one conversation whenever its UI opens a menu, but a menu is one client's own.
 * At the menu-open call sites the cancel answers from the conversation's owner: another player's
 * conversation goes on and the menu opens; the own one is kept and X4 does not open that menu.
 * No switch of its own: armed with conversation_owner (native_gate_conversation_slots, on in every session).
 * Limits: when X4's code differs from the pinned build it stays off; the CONVERSATION_OWNER row says so.
 * History: docs/native/history/conversation_cancel.md */

/* Entry points (callers in presentation/ui/replay/conversation_owner.h).
 *   cvc_install()            cvo_arm: at arming, before the first tick; when it fails, cvc_why says why
 *   cvc_intact()             cvo_check, every tick: else conversation_owner stops with slot_changed
 *   cvc_restore()            cvo_restore, at the stop
 *   cvc_cancel(manager, f)   called by X4 in place of CancelConversation, through the page's stub
 *   cvo_status reads cvc_installed, the three counters and cvc_why: cancel= in the CONVERSATION_OWNER row. */

/* ---- X4 code: the cancel's entry, its menu-open call sites, its first bytes ---- */

#define CVC_ENTRY 0x1179b10u
#define CVC_HEAD 6u
#define CVC_SITES 5u
#define CVC_STUB 0x00u          /* on the page: mov rax,cvc_cancel; jmp rax */
#define CVC_TRAMPOLINE 0x20u    /* the entry's first two instructions, then on at +6 */
static const unsigned cvc_sites[CVC_SITES] = {
        0x2d4863u,   /* Lua OpenMenu (0x2d46a0), the keep argument false */
        0x8c8593u,   /* 0x8c8550 (open a menu by name, the menu helper's own keep argument false) */
        0x8c86eeu, 0x8c88afu, 0x8c8c55u};   /* 0x8c85f0, the menu by name's own branches */
static const unsigned char cvc_head[CVC_HEAD] = {0x40, 0x53, 0x48,
                                                 0x83, 0xec, 0x30};   /* push rbx; sub rsp,0x30 */
typedef unsigned char (*cvc_fn)(void *manager, unsigned char force);

/* ---- State ---- */

/* The hook: its page, the entry's new bytes, why it is off. Written at arming and at the stop. */
static unsigned char *cvc_page;
static unsigned char cvc_patched[5];
static int cvc_installed;
static const char *cvc_why = "off";
static cvc_fn cvc_original_test;   /* tests: in place of the trampoline */
/* Cancel calls kept for another player, refused for this client's own, passed to X4: interlocked. */
static volatile LONG64 cvc_kept, cvc_refused, cvc_passed;
static int view_cas_bytes(unsigned rva, const unsigned char *expected, const unsigned char *value,
                          unsigned n);   /* determinism/attention/view_points/view_points.h */

/* ---- The rule ---- */

/* 1 a menu open that keeps another player's conversation, 0 refused (this client's own), -1 X4's own call. */
static int cvc_rule(uintptr_t ret_rva) {
    int site = 0;
    for (unsigned i = 0; i < CVC_SITES; i++) {
        site |= ret_rva == cvc_sites[i];
    }
    if (!site || !stats.active || GetCurrentThreadId() != ui_thread) {
        return -1;
    }
    const unsigned owner = cvo_owner_now() ? cvo_owner_now() : 1u, own = stats.slot ? stats.slot : 1u;
    return owner != own;
}
/* Kept and refused calls answer without X4's cancel; every other call runs X4's code by the trampoline. */
static unsigned char cvc_dispatch(uintptr_t ret_rva, void *manager, unsigned char force) {
    const int rule = cvc_rule(ret_rva);
    if (rule == 1) {
        InterlockedIncrement64(&cvc_kept);
        return 1;
    }
    if (rule == 0) {
        InterlockedIncrement64(&cvc_refused);
        return 0;
    }
    InterlockedIncrement64(&cvc_passed);
    return (cvc_original_test ? cvc_original_test : (cvc_fn)(void *)(cvc_page + CVC_TRAMPOLINE))(manager,
                                                                                                 force);
}
/* The stub's target: the caller's return address tells a menu open from X4's other callers. */
__attribute__((noinline)) static unsigned char cvc_cancel(void *manager, unsigned char force) {
    return cvc_dispatch(X4RB(image, (uintptr_t)__builtin_return_address(0)), manager, force);
}
/* ---- Install, check, restore ---- */

/* The entry's bytes and every site a call of the entry. */
static int cvc_pins(void) {
    if (!image || !hash_ok(X4P(CVC_ENTRY), CONV_CANCEL_SIZE, CONV_CANCEL_SHA) ||
        memcmp(X4P(CVC_ENTRY), cvc_head, CVC_HEAD)) {
        return 0;
    }
    for (unsigned i = 0; i < CVC_SITES; i++) {
        int32_t rel = 0;
        if (X4P(cvc_sites[i] - 5u)[0] != 0xe8) {
            return 0;
        }
        memcpy(&rel, X4P(cvc_sites[i] - 4u), 4);
        if (X4REL(cvc_sites[i], rel) != CVC_ENTRY) {
            return 0;
        }
    }
    return 1;
}
/* A page within a 32-bit jump of the entry, for the stub and the trampoline. */
static unsigned char *cvc_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(CVC_ENTRY)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t d = (intptr_t)p - (intptr_t)(X4P(CVC_ENTRY));
            if (d > INT32_MIN / 2 && d < INT32_MAX / 2) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
/* mov rax, target; jmp rax */
static void cvc_abs_jump(unsigned char *p, const void *target) {
    p[0] = 0x48;
    p[1] = 0xb8;
    memcpy(p + 2, &target, 8);
    p[10] = 0xff;
    p[11] = 0xe0;
}
/* With the conversation owners' arming, before the first tick. 1: hooked. */
static int cvc_install(void) {
    if (cvc_installed) {
        return 1;
    }
    if (!cvc_pins()) {
        cvc_why = "pins";
        return 0;
    }
    if (!cvc_page && !(cvc_page = cvc_alloc_page())) {
        cvc_why = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(cvc_page, 0x1000, PAGE_READWRITE, &old)) {
        cvc_why = "page";
        return 0;
    }
    memset(cvc_page, 0xcc, 0x1000);
    cvc_abs_jump(cvc_page + CVC_STUB, (const void *)cvc_cancel);
    memcpy(cvc_page + CVC_TRAMPOLINE, cvc_head, CVC_HEAD);
    cvc_abs_jump(cvc_page + CVC_TRAMPOLINE + CVC_HEAD, X4P(CVC_ENTRY) + CVC_HEAD);
    if (!VirtualProtect(cvc_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        cvc_why = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), cvc_page, 0x1000);
    const int32_t rel = (int32_t)((intptr_t)(cvc_page + CVC_STUB) - (intptr_t)(X4P(CVC_ENTRY) + 5));
    cvc_patched[0] = 0xe9;
    memcpy(cvc_patched + 1, &rel, 4);
    cvc_kept = cvc_refused = cvc_passed = 0;
    if (!view_cas_bytes(CVC_ENTRY, cvc_head, cvc_patched, 5)) {
        cvc_why = "entry";
        return 0;
    }
    cvc_installed = 1;
    cvc_why = "-";
    return 1;
}
/* X4's bytes back at the stop; cvc_why says restore when the entry is no longer ours. */
static void cvc_restore(void) {
    if (cvc_installed && view_cas_bytes(CVC_ENTRY, cvc_patched, cvc_head, 5)) {
        cvc_installed = 0;
        cvc_why = "off";
    } else if (cvc_installed) {
        cvc_why = "restore";
    }
}
/* 1 while the entry is ours (or the guard is off). */
static int cvc_intact(void) {
    return !cvc_installed || !memcmp(X4P(CVC_ENTRY), cvc_patched, 5);
}
