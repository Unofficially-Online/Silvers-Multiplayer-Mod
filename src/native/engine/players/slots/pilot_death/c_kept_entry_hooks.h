/* Pilot death, part: the screen fade of a suit exit and a ship entry, on the client whose player it is. */

/* ---- The fade ---- */

/* X4's eject and suited entry start a fade through 0xfa7330. The action is replayed on every client, so every
 * screen went black. The routine's entry is hooked and its callers told apart by the return address: from
 * those sites the fade runs only on the client whose slot the action runs for. Pinned; else X4's own.
 * Status: fade=installed/shown/left out. */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_FADE 0xfa7330u
#define PVEHK_FADE_SIZE 0x170u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_FADE_SHA "bec27a340681d75915721d0c085fe3975db8516c4ffed84796f9ee9b5bd5125a"
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_FADE_STATE 0x31bef20u /* what 0xfa7330 answers */
#define PVEHK_FADE_RET_EJECT 0x7100b3u /* the return addresses of the two calls */
#define PVEHK_FADE_RET_ENTER 0x710512u
#endif
/* The third caller: X4's move of a player on foot to its ship's transporter (pilot_teleport.h pins it). */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_FADE_RET_TELEPORT 0x713c44u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static int ptele_fade_site;
#endif
/* on the slots' near page, after the entry's (0x100): the jump to the wrapper */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_FADE_STUB 0x120u
#define PVEHK_FADE_TRAMPOLINE 0x140u /* the routine's first two instructions, then on at +9 */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: callbacks.rs (the shell defines it) */
typedef void *(*pvehk_fade_fn)(double, double, double, double, uint64_t, uint64_t, uint64_t, uint64_t,
                               uint64_t);
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static const unsigned char pvehk_fade_head[9] = {
        0x48, 0x83, 0xec, 0x48, 0x48, 0x8b, 0x44, 0x24, 0x70}; /* sub rsp,0x48; mov rax,[rsp+0x70] */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static int pvehk_fade_installed,
        pvehk_fade_site_test = -1; /* tests: 1 the call is from one of the two sites, 0 it is not */
static unsigned char pvehk_fade_patched[5];
static volatile LONG64 pvehk_fades_shown, pvehk_fades_kept;
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: callbacks.rs (the shell defines it) */
static pvehk_fade_fn pvehk_fade_original; /* tests: in place of the trampoline */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (entry_hooks.rs) */
__attribute__((noinline)) static void *pvehk_fade(double out, double in, double hold, double now, uint64_t a5,
                                                  uint64_t a6, uint64_t a7, uint64_t a8, uint64_t a9) {
    const uintptr_t ret = X4RB(pnat_base, (uintptr_t)__builtin_return_address(0));
    const int site = pvehk_fade_site_test >= 0
                             ? pvehk_fade_site_test
                             : (ret == PVEHK_FADE_RET_EJECT || ret == PVEHK_FADE_RET_ENTER ||
                                (ptele_fade_site && ret == PVEHK_FADE_RET_TELEPORT));
    pvehk_fade_fn original = pvehk_fade_original
                                     ? pvehk_fade_original
                                     : (pvehk_fade_fn)(void *)(pslot_page + PVEHK_FADE_TRAMPOLINE);
    if (site) {
        const unsigned running = pstk_scope_slot ? pstk_scope_slot : 1u,
                       own = pstk_capture_slot ? pstk_capture_slot : 1u;
        if (running != own) {
            InterlockedIncrement64(&pvehk_fades_kept);
            return X4B(pnat_base, PVEHK_FADE_STATE);
        }
        InterlockedIncrement64(&pvehk_fades_shown);
    }
    return original(out, in, hold, now, a5, a6, a7, a8, a9);
}
static void pvehk_fade_install(void) {
    DWORD old, ignored;
    int32_t rel = 0;
    if (pvehk_fade_installed || !pslot_page ||
        !hash_ok(X4B(pnat_base, PVEHK_FADE), PVEHK_FADE_SIZE, PVEHK_FADE_SHA) ||
        memcmp(X4B(pnat_base, PVEHK_FADE), pvehk_fade_head, sizeof(pvehk_fade_head))) {
        return;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return;
    }
    pview_abs_jump(pslot_page + PVEHK_FADE_STUB, (void *)pvehk_fade);
    memcpy(pslot_page + PVEHK_FADE_TRAMPOLINE, pvehk_fade_head, sizeof(pvehk_fade_head));
    pview_abs_jump(pslot_page + PVEHK_FADE_TRAMPOLINE + sizeof(pvehk_fade_head),
                   X4B(pnat_base, PVEHK_FADE) + sizeof(pvehk_fade_head));
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    rel = (int32_t)((intptr_t)(pslot_page + PVEHK_FADE_STUB) - (intptr_t)(X4B(pnat_base, PVEHK_FADE) + 5));
    pvehk_fade_patched[0] = 0xe9;
    memcpy(pvehk_fade_patched + 1, &rel, 4);
    if (pview_cas(PVEHK_FADE, pvehk_fade_head, pvehk_fade_patched, 5)) {
        pvehk_fade_installed = 1;
    }
}
static void pvehk_fade_restore(void) {
    if (pvehk_fade_installed && pview_cas(PVEHK_FADE, pvehk_fade_patched, pvehk_fade_head, 5)) {
        pvehk_fade_installed = 0;
    }
}
#endif

/* Pilot death, part: the menu X4 opens when it seats a player, and a running conversation it would end. */

/* ---- The seat's menu ---- */

/* X4's seating of a player opens a menu by name (0x8c82f0): one player's docking opened a menu on every
 * client and held the others' flight. The entry is hooked like the fade's: from the seating's sites the menu
 * opens only on the seated slot's client. With a conversation running every client decides alike from its
 * owner o and the seated slot k: o != k, no menu and no cancel; o == k, every client cancels it and client k
 * opens the menu. Pinned; else X4's own.
 * Status: menu=installed/shown/left out, seatconv=on/kept/cancelled. */

/* ---- A running conversation ---- */

#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define CONV_SET 0x38f0a68u /* set while the conversation system is up */
#define CONV_MANAGER 0x38f0a60u /* Conv::ConversationManager*; its state at +0x1a0, 1 = idle */
#define CONV_CANCEL 0x1179b10u /* ConversationManager::CancelConversation(manager, force) */
#define CONV_CANCEL_SIZE 0x39u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define CONV_CANCEL_SHA "6d038913cf8196f7f29a81d9d48b47383522540c37cf4f13a60a692525a36e62"
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: callbacks.rs (the shell defines it) */
typedef unsigned char (*conv_cancel_fn)(void *manager, unsigned char force);
static conv_cancel_fn conv_cancel_override; /* tests only */
#endif
/* C users before its owner: this module and presentation/ui/menus/md_presentation.h */
#if !defined(X4MP_RUST_PILOT_DEATH) || !defined(X4MP_RUST_MD_PRESENTATION)
static unsigned cvo_owner_now(void); /* presentation/ui/replay/conversation_owner.h: 0 nobody */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (entry_hooks.rs) */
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
#endif

/* ---- The hook ---- */

#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_MENU 0x8c82f0u
#define PVEHK_MENU_SIZE 0x25bu
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_MENU_SHA "7e901a2b3eebe35935bc5f456df7841eb55647ac1656b89ccc70f6a5601610f5"
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_MENU_STUB 0x940u /* on the slots' near page, after the controller's end (0x900, 0x920) */
#define PVEHK_MENU_TRAMPOLINE 0x960u /* the routine's first instruction, then on at +5 */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static const unsigned char pvehk_menu_head[5] = {0x48, 0x89, 0x5c, 0x24, 0x08}; /* mov [rsp+8],rbx */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: callbacks.rs (the shell defines it) */
typedef void (*pvehk_menu_fn)(void *name);
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static int pvehk_menu_installed,
        pvehk_menu_site_test = -1; /* tests: 1 the call is from a seating site, 0 it is not */
static int pvehk_menu_conv; /* the conversation rule: the cancel's pin held at the install */
static unsigned char pvehk_menu_patched[5];
static volatile LONG64 pvehk_menus_shown, pvehk_menus_kept, pvehk_menu_conv_kept, pvehk_menu_conv_cancelled;
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: callbacks.rs (the shell defines it) */
static pvehk_menu_fn pvehk_menu_original; /* tests: in place of the trampoline */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (entry_hooks.rs) */
/* Undock and seating run everywhere. Only the acting client shows the menu. */
static int pvehk_menu_site(uintptr_t ret) {
    return (ret >= X4_RVA_PLAYER_SEAT_HELPER && ret < X4_PLAYER_SEAT_HELPER_END) ||
           (ret >= X4_RVA_PLAYER_ENTER_CONTROL_POSITION && ret < X4_PLAYER_SEAT_END) ||
           ret == X4_PLAYER_DOCKED_SEAT_MENU_RETURN ||
           (ret > PVEHK_MENU_UNDOCK && ret < PVEHK_MENU_UNDOCK_END);
}
__attribute__((noinline)) static void pvehk_menu(void *name) {
    const uintptr_t ret = X4RB(pnat_base, (uintptr_t)__builtin_return_address(0));
    const int site = pvehk_menu_site_test >= 0 ? pvehk_menu_site_test : pvehk_menu_site(ret);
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
#endif

/* Pilot death, part: a flying slot's reference frame while X4's own player has no flight control. */

/* ---- The environment zone of a slot's controller ---- */

/* A docking PlayerController refreshes its frame offsets in 0xd9b250 from the environment zone, with no test
 * for none. X4 calls it outside every scope, where the zone is X4's own player's: none on foot. The entry is
 * hooked: for slot k's controller outside its scope the zone is slot k's own for the call; a zone of none
 * skips it. Pinned; else X4's own.
 * Status: zone=installed/own/none. */
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_ZONE 0xd9b250u
#define PVEHK_ZONE_SIZE 0x150u
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: numbers.rs, a strings entry */
#define PVEHK_ZONE_SHA "fd0f07686216a79b10edba28734546d7b2d301793798b5003884996c96965679"
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* in Rust: c_api.rs constants, #[c_define] (the shell defines them) */
#define PVEHK_ZONE_POINTER 0x6b661e8u /* players/slots/virtual_players.h: environment_zone */
#define PVEHK_ZONE_STUB 0x1c0u /* on the slots' near page, after the speech's (0x180, 0x1a0) */
#define PVEHK_ZONE_TRAMPOLINE 0x1e0u /* the routine's first instruction, then on at +5 */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static const unsigned char pvehk_zone_head[5] = {0x48, 0x89, 0x74, 0x24, 0x20};
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: callbacks.rs (the shell defines it) */
typedef void (*pvehk_zone_fn)(void *controller);
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (state.rs) */
static int pvehk_zone_installed;
static unsigned char pvehk_zone_patched[5];
static volatile LONG64 pvehk_zone_own, pvehk_zone_none;
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* Rust: callbacks.rs (the shell defines it) */
static pvehk_zone_fn pvehk_zone_original; /* tests: in place of the trampoline */
#endif
#ifndef X4MP_RUST_PILOT_DEATH /* this part's C; Rust: src/native/rust/engine (zone.rs) */
/* Slot k's environment zone while its scope is closed, from its stored bank (pslot_exchange's order). */
static int pvehk_zone_stored(unsigned k, void **zone) {
    unsigned n = 0;
    for (unsigned i = 0; i < VPL_REGION_COUNT; i++) {
        const vpl_region *r = &vpl_regions[i];
        if (r->base != VPL_BASE_IMAGE || !(PSLOT_CLASSES >> r->cls & 1u)) {
            continue;
        }
        if (r->offset == PVEHK_ZONE_POINTER && r->size == 8 && n + 8u <= pslots[k].length) {
            memcpy(zone, pslots[k].store + n, 8);
            return 1;
        }
        n += r->size;
    }
    return 0;
}
__attribute__((noinline)) static void pvehk_zone(void *controller) {
    const pvehk_zone_fn original = pvehk_zone_original
                                           ? pvehk_zone_original
                                           : (pvehk_zone_fn)(void *)(pslot_page + PVEHK_ZONE_TRAMPOLINE);
    void *volatile *const live = (void *volatile *)(X4B(pnat_base, PVEHK_ZONE_POINTER));
    const unsigned k = pslot_of(controller);
    void *own = NULL;
    if (k && pstk_scope_slot != k && pslot_frame_thread() && pvehk_zone_stored(k, &own)) {
        if (!own) {
            InterlockedIncrement64(&pvehk_zone_none);
            return;
        }
        void *const was = *live;
        *live = own;
        original(controller);
        *live = was;
        InterlockedIncrement64(&pvehk_zone_own);
        return;
    }
    if (!*live) {
        InterlockedIncrement64(&pvehk_zone_none);
        return;
    }
    original(controller);
}
static void pvehk_zone_install(void) {
    DWORD old, ignored;
    int32_t rel = 0;
    if (pvehk_zone_installed || !pslot_page ||
        !hash_ok(X4B(pnat_base, PVEHK_ZONE), PVEHK_ZONE_SIZE, PVEHK_ZONE_SHA) ||
        memcmp(X4B(pnat_base, PVEHK_ZONE), pvehk_zone_head, sizeof(pvehk_zone_head))) {
        return;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return;
    }
    pview_abs_jump(pslot_page + PVEHK_ZONE_STUB, (void *)pvehk_zone);
    memcpy(pslot_page + PVEHK_ZONE_TRAMPOLINE, pvehk_zone_head, sizeof(pvehk_zone_head));
    pview_abs_jump(pslot_page + PVEHK_ZONE_TRAMPOLINE + sizeof(pvehk_zone_head),
                   X4B(pnat_base, PVEHK_ZONE) + sizeof(pvehk_zone_head));
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    rel = (int32_t)((intptr_t)(pslot_page + PVEHK_ZONE_STUB) - (intptr_t)(X4B(pnat_base, PVEHK_ZONE) + 5));
    pvehk_zone_patched[0] = 0xe9;
    memcpy(pvehk_zone_patched + 1, &rel, 4);
    if (pview_cas(PVEHK_ZONE, pvehk_zone_head, pvehk_zone_patched, 5)) {
        pvehk_zone_installed = 1;
    }
}
static void pvehk_zone_restore(void) {
    if (pvehk_zone_installed && pview_cas(PVEHK_ZONE, pvehk_zone_patched, pvehk_zone_head, 5)) {
        pvehk_zone_installed = 0;
    }
}
#endif
