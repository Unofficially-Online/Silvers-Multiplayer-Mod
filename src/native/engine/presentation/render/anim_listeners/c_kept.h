/* Anim listeners, kept C part: the arm writes the slots' near page (the stub to animl_serve, the trampoline
 * with X4's first instruction) and the entry's jump. It stays C until the core offers pilot_slots' page and
 * the trampoline (RESHAPE CORE-REQUESTS.md, lane ui-b, anim_listeners); the C module includes it at this
 * spot, the Rust module's shell at its end. */

/* gate.anim_listeners(1) for scopes and cache builds, (2) for the scopes only, once the pilot modules know
 * the game's image. 1: the entry is hooked, or was with the same rule. */
static int animl_arm(int cache_rule) {
    DWORD old, ignored;
    int32_t rel = 0;
    if (animl_installed) {
        return animl_cache_rule == cache_rule;
    }
    if (!pnat_base) {
        animl_why = "no_image";
        return 0;
    }
    if (cache_rule && !hash_ok(X4B(pnat_base, ANIML_CACHE_LO), ANIML_CACHE_SIZE, ANIML_CACHE_SHA)) {
        animl_why = "cache_pin";
        return 0;
    }
    animl_cache_rule = cache_rule;
    if (!pslot_page && !(pslot_page = pslot_alloc_page())) {
        animl_why = "page";
        return 0;
    }
    if (!hash_ok(X4B(pnat_base, ANIML_PIN), ANIML_PIN_SIZE, ANIML_PIN_SHA) ||
        !hash_ok(X4B(pnat_base, ANIML_TARGET), ANIML_TARGET_SIZE, ANIML_TARGET_SHA) ||
        memcmp(X4B(pnat_base, ANIML_TARGET), animl_head, sizeof(animl_head))) {
        animl_why = "pins";
        return 0;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        animl_why = "protect";
        return 0;
    }
    pview_abs_jump(pslot_page + ANIML_STUB, (void *)animl_serve);
    memcpy(pslot_page + ANIML_TRAMPOLINE, animl_head, sizeof(animl_head));
    pview_abs_jump(pslot_page + ANIML_TRAMPOLINE + sizeof(animl_head),
                   X4B(pnat_base, ANIML_TARGET) + sizeof(animl_head));
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        animl_why = "protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    rel = (int32_t)((intptr_t)(pslot_page + ANIML_STUB) - (intptr_t)(X4B(pnat_base, ANIML_TARGET) + 5));
    animl_patched[0] = 0xe9;
    memcpy(animl_patched + 1, &rel, 4);
    if (!pview_cas(ANIML_TARGET, animl_head, animl_patched, 5)) {
        animl_why = "entry";
        return 0;
    }
    animl_installed = 1;
    animl_why = "-";
    return 1;
}
