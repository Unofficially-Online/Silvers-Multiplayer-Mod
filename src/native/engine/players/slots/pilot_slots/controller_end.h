/* Pilot slots, part: X4 ends a slot's PlayerController at a docking; the destructor then runs in the slot's
 * scope. */

/* ---- A slot's ship docks ---- */

/* A docking ship gets its docking controller and X4 deletes the old one: for a slot's ship C_k, in the middle
 * of the simulation and outside every scope, so the destructor's player side would hit slot 1's. The
 * destructor's entry is hooked: for a seated slot's controller it runs in that slot's scope, and the seat
 * becomes 'docked' (no controller), which the next pass confirms. Every other controller passes. Pinned, else
 * not installed (status ctl_end=installed/scoped/plain/inside). */
#define PSLOT_CTL_END 0xd84730u
#define PSLOT_CTL_END_SIZE 0x4e7u
#define PSLOT_CTL_END_SHA "41bbe8ba92a63d834f7a6c11f485e5ca94ef333cbd238c012b879f4073651e50"
#define PSLOT_CTL_END_STUB 0x900u /* on the slots' near page, well after the others (they end at 0x480) */
#define PSLOT_CTL_END_TRAMPOLINE 0x920u /* the destructor's first instruction, then on at +5 */
static const unsigned char pslot_ctl_end_head[5] = {0x48, 0x89, 0x5c, 0x24, 0x10}; /* mov [rsp+0x10],rbx */
typedef void (*pslot_ctl_end_fn)(void *controller);
static int pslot_ctl_end_installed;
static unsigned char pslot_ctl_end_patched[5];
static volatile LONG64 pslot_ctl_ends_scoped, pslot_ctl_ends_plain, pslot_ctl_ends_inside;
static int pslot_own_release; /* our own release of a seat runs (a stand-up, a seat's end): not X4's doing */
static pslot_ctl_end_fn pslot_ctl_end_original; /* tests: in place of the trampoline */
/* The controller whose end X4 runs now, and its thread (presentation/render/head_own.h drops its head). */
static void *volatile pslot_ending;
static volatile DWORD pslot_ending_thread;
static void pslot_ctl_end_call(pslot_ctl_end_fn original, void *controller) {
    void *const was = pslot_ending;
    const DWORD was_thread = pslot_ending_thread;
    pslot_ending = controller;
    pslot_ending_thread = GetCurrentThreadId();
    original(controller);
    pslot_ending = was;
    pslot_ending_thread = was_thread;
}
__attribute__((noinline)) static void pslot_ctl_end(void *controller) {
    const pslot_ctl_end_fn original =
            pslot_ctl_end_original ? pslot_ctl_end_original
                                   : (pslot_ctl_end_fn)(void *)(pslot_page + PSLOT_CTL_END_TRAMPOLINE);
    const unsigned k = pslot_of(controller);
    if (!k || !pslots[k].seated || pslot_own_release) {
        pslot_ctl_end_call(original, controller);
        return;
    }
    pslot_slot *s = &pslots[k];
    /* already inside its scope: X4's docking reached from the slot's own Move (pilot_foot_body) */
    if (pstk_scope_slot == k) {
        pslot_ctl_end_call(original, controller);
        s->controller = NULL;
        s->docked = 1;
        s->dock_checked = 0;
        InterlockedIncrement64(&pslot_ctl_ends_inside);
        return;
    }
    const int scoped = pslot_enter(k);
    pslot_ctl_end_call(original, controller);
    s->controller = NULL;
    s->docked = 1;
    s->dock_checked = 0;
    if (scoped) {
        InterlockedIncrement64(&pslot_ctl_ends_scoped);
        if (!pslot_leave(k)) {
            pslot_async("ctl_end_leave");
        }
    } else {
        InterlockedIncrement64(&pslot_ctl_ends_plain);
    }
}
static void pslot_ctl_end_install(void) {
    DWORD old, ignored;
    int32_t rel = 0;
    if (pslot_ctl_end_installed || !pslot_page ||
        !hash_ok(X4B(pnat_base, PSLOT_CTL_END), PSLOT_CTL_END_SIZE, PSLOT_CTL_END_SHA) ||
        memcmp(X4B(pnat_base, PSLOT_CTL_END), pslot_ctl_end_head, sizeof(pslot_ctl_end_head))) {
        return;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return;
    }
    pview_abs_jump(pslot_page + PSLOT_CTL_END_STUB, (void *)pslot_ctl_end);
    memcpy(pslot_page + PSLOT_CTL_END_TRAMPOLINE, pslot_ctl_end_head, sizeof(pslot_ctl_end_head));
    pview_abs_jump(pslot_page + PSLOT_CTL_END_TRAMPOLINE + sizeof(pslot_ctl_end_head),
                   X4B(pnat_base, PSLOT_CTL_END) + sizeof(pslot_ctl_end_head));
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    rel = (int32_t)((intptr_t)(pslot_page + PSLOT_CTL_END_STUB) -
                    (intptr_t)(X4B(pnat_base, PSLOT_CTL_END) + 5));
    pslot_ctl_end_patched[0] = 0xe9;
    memcpy(pslot_ctl_end_patched + 1, &rel, 4);
    if (pview_cas(PSLOT_CTL_END, pslot_ctl_end_head, pslot_ctl_end_patched, 5)) {
        pslot_ctl_end_installed = 1;
    }
}
static int pslot_ctl_end_restore(void) {
    if (pslot_ctl_end_installed && pview_cas(PSLOT_CTL_END, pslot_ctl_end_patched, pslot_ctl_end_head, 5)) {
        pslot_ctl_end_installed = 0;
    }
    return !pslot_ctl_end_installed;
}
