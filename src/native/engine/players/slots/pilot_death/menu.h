/* Pilot death, part: the menu X4 opens when it seats a player, and a running conversation it would end. */

/* ---- The seat's menu ---- */

/* X4's seating of a player opens a menu by name (0x8c82f0): one player's docking opened a menu on every
 * client and held the others' flight. The entry is hooked like the fade's: from the seating's sites the menu
 * opens only on the seated slot's client. With a conversation running every client decides alike from its
 * owner o and the seated slot k: o != k, no menu and no cancel; o == k, every client cancels it and client k
 * opens the menu. Pinned; else X4's own.
 * Status: menu=installed/shown/left out, seatconv=on/kept/cancelled. */

/* ---- A running conversation ---- */

#define CONV_SET 0x38f0a68u /* set while the conversation system is up */
#define CONV_MANAGER 0x38f0a60u /* Conv::ConversationManager*; its state at +0x1a0, 1 = idle */
#define CONV_CANCEL 0x1179b10u /* ConversationManager::CancelConversation(manager, force) */
#define CONV_CANCEL_SIZE 0x39u
#define CONV_CANCEL_SHA "6d038913cf8196f7f29a81d9d48b47383522540c37cf4f13a60a692525a36e62"
typedef unsigned char (*conv_cancel_fn)(void *manager, unsigned char force);
static conv_cancel_fn conv_cancel_override; /* tests only */
static unsigned cvo_owner_now(void); /* presentation/ui/replay/conversation_owner.h: 0 nobody */
/* The conversation manager when a conversation runs (what a menu's open would cancel), else NULL. */
static unsigned char *conv_running(const unsigned char *base) {
    uint64_t set = 0;
    unsigned char *manager = NULL;
    int state = 0;
    if (!base || !read_local(X4B(base, CONV_SET), &set, 8) || !set ||
        !read_local(X4B(base, CONV_MANAGER), &manager, 8) || !manager) {
        return NULL;
    }
    return read_local(manager + 0x1a0, &state, 4) && state != 1 ? manager : NULL;
}
static unsigned char conv_cancel(const unsigned char *base, void *manager) {
    const conv_cancel_fn cancel =
            conv_cancel_override ? conv_cancel_override : (conv_cancel_fn)(void *)(X4B(base, CONV_CANCEL));
    return cancel(manager, 0);
}

/* ---- The hook ---- */

#define PVEHK_MENU 0x8c82f0u
#define PVEHK_MENU_SIZE 0x25bu
#define PVEHK_MENU_SHA "7e901a2b3eebe35935bc5f456df7841eb55647ac1656b89ccc70f6a5601610f5"
#define PVEHK_MENU_STUB 0x940u /* on the slots' near page, after the controller's end (0x900, 0x920) */
#define PVEHK_MENU_TRAMPOLINE 0x960u /* the routine's first instruction, then on at +5 */
static const unsigned char pvehk_menu_head[5] = {0x48, 0x89, 0x5c, 0x24, 0x08}; /* mov [rsp+8],rbx */
typedef void (*pvehk_menu_fn)(void *name);
static int pvehk_menu_installed,
        pvehk_menu_site_test = -1; /* tests: 1 the call is from a seating site, 0 it is not */
static int pvehk_menu_conv; /* the conversation rule: the cancel's pin held at the install */
static unsigned char pvehk_menu_patched[5];
static volatile LONG64 pvehk_menus_shown, pvehk_menus_kept, pvehk_menu_conv_kept, pvehk_menu_conv_cancelled;
static pvehk_menu_fn pvehk_menu_original; /* tests: in place of the trampoline */
__attribute__((noinline)) static void pvehk_menu(void *name) {
    const uintptr_t ret = X4RB(pnat_base, (uintptr_t)__builtin_return_address(0));
    const int site = pvehk_menu_site_test >= 0 ? pvehk_menu_site_test
                                               : ((ret >= 0x70dc50u && ret < 0x70e0e1u) ||
                                                  (ret >= 0x716670u && ret < 0x716d7bu) || ret == 0x705292u);
    pvehk_menu_fn original = pvehk_menu_original
                                     ? pvehk_menu_original
                                     : (pvehk_menu_fn)(void *)(pslot_page + PVEHK_MENU_TRAMPOLINE);
    if (site) {
        const unsigned running = pstk_scope_slot ? pstk_scope_slot : 1u,
                       own = pstk_capture_slot ? pstk_capture_slot : 1u;
        unsigned char *const manager = pvehk_menu_conv ? conv_running(pnat_base) : NULL;
        if (manager) {
            const unsigned owner = cvo_owner_now() ? cvo_owner_now() : 1u;
            if (owner != running) {
                InterlockedIncrement64(&pvehk_menu_conv_kept);
                InterlockedIncrement64(&pvehk_menus_kept);
                return;
            }
            conv_cancel(pnat_base, manager);
            InterlockedIncrement64(&pvehk_menu_conv_cancelled);
        }
        if (running != own) {
            InterlockedIncrement64(&pvehk_menus_kept);
            return;
        }
        InterlockedIncrement64(&pvehk_menus_shown);
    }
    original(name);
}
static void pvehk_menu_install(void) {
    DWORD old, ignored;
    int32_t rel = 0;
    if (pvehk_menu_installed || !pslot_page ||
        !hash_ok(X4B(pnat_base, PVEHK_MENU), PVEHK_MENU_SIZE, PVEHK_MENU_SHA) ||
        memcmp(X4B(pnat_base, PVEHK_MENU), pvehk_menu_head, sizeof(pvehk_menu_head))) {
        return;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return;
    }
    pview_abs_jump(pslot_page + PVEHK_MENU_STUB, (void *)pvehk_menu);
    memcpy(pslot_page + PVEHK_MENU_TRAMPOLINE, pvehk_menu_head, sizeof(pvehk_menu_head));
    pview_abs_jump(pslot_page + PVEHK_MENU_TRAMPOLINE + sizeof(pvehk_menu_head),
                   X4B(pnat_base, PVEHK_MENU) + sizeof(pvehk_menu_head));
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    rel = (int32_t)((intptr_t)(pslot_page + PVEHK_MENU_STUB) - (intptr_t)(X4B(pnat_base, PVEHK_MENU) + 5));
    pvehk_menu_patched[0] = 0xe9;
    memcpy(pvehk_menu_patched + 1, &rel, 4);
    pvehk_menu_conv = hash_ok(X4B(pnat_base, CONV_CANCEL), CONV_CANCEL_SIZE, CONV_CANCEL_SHA);
    if (pview_cas(PVEHK_MENU, pvehk_menu_head, pvehk_menu_patched, 5)) {
        pvehk_menu_installed = 1;
    }
}
static void pvehk_menu_restore(void) {
    if (pvehk_menu_installed && pview_cas(PVEHK_MENU, pvehk_menu_patched, pvehk_menu_head, 5)) {
        pvehk_menu_installed = 0;
    }
}
