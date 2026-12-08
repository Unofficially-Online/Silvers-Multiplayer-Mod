/* Pilot death, part: the screen fade of a suit exit and a ship entry, on the client whose player it is. */

/* ---- The fade ---- */

/* X4's eject and suited entry start a fade through 0xfa7330. The action is replayed on every client, so every
 * screen went black. The routine's entry is hooked and its callers told apart by the return address: from
 * those sites the fade runs only on the client whose slot the action runs for. Pinned; else X4's own.
 * Status: fade=installed/shown/left out. */
#define PVEHK_FADE 0xfa7330u
#define PVEHK_FADE_SIZE 0x170u
#define PVEHK_FADE_SHA "bec27a340681d75915721d0c085fe3975db8516c4ffed84796f9ee9b5bd5125a"
#define PVEHK_FADE_STATE 0x31bef20u /* what 0xfa7330 answers */
#define PVEHK_FADE_RET_EJECT 0x7100b3u /* the return addresses of the two calls */
#define PVEHK_FADE_RET_ENTER 0x710512u
/* The third caller: X4's move of a player on foot to its ship's transporter (pilot_teleport.h pins it). */
#define PVEHK_FADE_RET_TELEPORT 0x713c44u
static int ptele_fade_site;
/* on the slots' near page, after the entry's (0x100): the jump to the wrapper */
#define PVEHK_FADE_STUB 0x120u
#define PVEHK_FADE_TRAMPOLINE 0x140u /* the routine's first two instructions, then on at +9 */
typedef void *(*pvehk_fade_fn)(double, double, double, double, uint64_t, uint64_t, uint64_t, uint64_t,
                               uint64_t);
static const unsigned char pvehk_fade_head[9] = {
        0x48, 0x83, 0xec, 0x48, 0x48, 0x8b, 0x44, 0x24, 0x70}; /* sub rsp,0x48; mov rax,[rsp+0x70] */
static int pvehk_fade_installed,
        pvehk_fade_site_test = -1; /* tests: 1 the call is from one of the two sites, 0 it is not */
static unsigned char pvehk_fade_patched[5];
static volatile LONG64 pvehk_fades_shown, pvehk_fades_kept;
static pvehk_fade_fn pvehk_fade_original; /* tests: in place of the trampoline */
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
