/* Map specs, kept C part: the arm writes this module's near page (the stub to mspec_add, the trampoline
 * with X4's first instruction) and the entry's jump. It stays C until the core offers pilot_slots' page
 * allocation and the trampoline (RESHAPE CORE-REQUESTS.md, lane ui-b, map_specs); the C module includes it
 * at the arm's spot, the Rust module's shell at its end. */

static const unsigned char mspec_head[5] = {0x44, 0x89, 0x4c, 0x24, 0x20}; /* mov [rsp+0x20],r9d */
/* gate.map_specs(1) block, (2) observe: before the first tick, on the frame thread. */
static int mspec_arm(int mode) {
    DWORD old, ignored;
    int32_t rel;
    if (mspec_installed) {
        if (mode == MSPEC_BLOCK || mode == MSPEC_OBSERVE) {
            mspec_mode = mode;
        }
        return mspec_mode == mode;
    }
    if (mode != MSPEC_BLOCK && mode != MSPEC_OBSERVE) {
        mspec_why = "mode";
        return 0;
    }
    if (stats.issued || !pnat_base) {
        mspec_why = stats.issued ? "late" : "no_image";
        return 0;
    }
    if (!hash_ok(X4B(pnat_base, MSPEC_FN), MSPEC_SIZE, MSPEC_SHA) ||
        memcmp(X4B(pnat_base, MSPEC_FN), mspec_head, sizeof(mspec_head))) {
        mspec_why = "pins";
        return 0;
    }
    if (!mspec_page && !(mspec_page = pslot_alloc_page())) {
        mspec_why = "page";
        return 0;
    }
    if (!VirtualProtect(mspec_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        mspec_why = "protect";
        return 0;
    }
    pview_abs_jump(mspec_page + MSPEC_STUB, (void *)mspec_add);
    memcpy(mspec_page + MSPEC_TRAMPOLINE, mspec_head, sizeof(mspec_head));
    pview_abs_jump(mspec_page + MSPEC_TRAMPOLINE + sizeof(mspec_head),
                   X4B(pnat_base, MSPEC_FN) + sizeof(mspec_head));
    if (!VirtualProtect(mspec_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        mspec_why = "protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), mspec_page, PVIEW_PAGE);
    rel = (int32_t)((intptr_t)(mspec_page + MSPEC_STUB) - (intptr_t)(X4B(pnat_base, MSPEC_FN) + 5));
    mspec_patched[0] = 0xe9;
    memcpy(mspec_patched + 1, &rel, 4);
    mspec_mode = mode;
    if (!pview_cas(MSPEC_FN, mspec_head, mspec_patched, 5)) {
        mspec_mode = MSPEC_OFF;
        mspec_why = "entry";
        return 0;
    }
    mspec_installed = 1;
    mspec_why = "-";
    return 1;
}
