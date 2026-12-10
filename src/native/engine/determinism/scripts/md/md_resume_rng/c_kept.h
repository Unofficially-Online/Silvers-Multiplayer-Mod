/* MD resume RNG, kept C part (both builds; RESHAPE CORE-REQUESTS "md_resume_rng"): X4 enters md_resume_delay
 * through thunk slot MD_RESUME_THUNK, which needs the native return address (a return-address hook, which the
 * core keeps out of the portable test programs), and the Windows patch: pins, the rel32 swap, arming, the
 * owned check and the restore. The Linux gate defines the patch itself (linux/gate_md_resume.h). */

/* noinline: the return address is the native caller's (the thunk jumps). */
static __attribute__((noinline)) double md_resume_delay(void *cue, uint64_t slot) {
    return md_resume_run((uintptr_t)__builtin_return_address(0), (md_resume_fn)(X4P(MD_RESUME_DELAY)),
                         interrupt_rng(), cue, slot);
}

/* ---- The patch (Windows; the Linux gate has its own) ---- */

#ifndef MD_RESUME_OWN_PLATFORM
/* The caller with the call site, the evaluator, and the cue-name layout. */
static int md_resume_pinned(void) {
    return npc_layout_pinned() &&
           hash_ok(X4P(0x1111a40), 905, "bde488a4463be31fa0a9d096c61c1b5922d2b1e3191a939bf11302905e688ee4") &&
           hash_ok(X4P(MD_RESUME_CALLER), 716,
                   "13f50df874238bf75f8b6ed321847b42ef380e507775f419843ede0aefc93439") &&
           hash_ok(X4P(MD_RESUME_DELAY), 204,
                   "4ef0d708fd22c34127043a5c56f56315650175e786359ee323448e75414afd56");
}
/* The rel32 at site+1 is unaligned but inside one 64-byte line: one locked CAS. */
static int md_resume_swap(int32_t expected, int32_t value) {
    unsigned char *rel = X4P(MD_RESUME_SITE) + 1;
    DWORD old, ignored;
    if (((uintptr_t)rel & 63) > 60 || !VirtualProtect(rel, 4, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    int32_t actual = (int32_t)InterlockedCompareExchange((volatile LONG *)rel, (LONG)value, (LONG)expected);
    VirtualProtect(rel, 4, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(MD_RESUME_SITE), 5);
    return actual == expected;
}
/* Original and patched rel32: E8 to the evaluator becomes E8 to the thunk. */
static int md_resume_prepare(void) {
    unsigned char call[5];
    int32_t rel;
    if (!read_local(X4P(MD_RESUME_SITE), call, 5) || call[0] != 0xe8) {
        return 0;
    }
    memcpy(&rel, call + 1, 4);
    if ((uintptr_t)(X4P(MD_RESUME_SITE) + 5) + (intptr_t)rel != (uintptr_t)(X4P(MD_RESUME_DELAY))) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + MD_RESUME_THUNK) - (intptr_t)(X4P(MD_RESUME_SITE) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    md_resume_original_rel = rel;
    md_resume_patched_rel = (int32_t)distance;
    return 1;
}
static int md_resume_owned(void) {
    int32_t rel = 0;
    if (!md_resume_installed) {
        return 1;
    }
    memcpy(&rel, X4P(MD_RESUME_SITE) + 1, 4);
    return rel == md_resume_patched_rel;
}
/* Armed once at boot, before load (idempotent on a loading-UI reload). */
static int md_resume_arm(void) {
    if (md_resume_armed) {
        return stats.active && md_resume_installed;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread ||
        !thunk || !md_resume_pinned() || !thunk_slot_ready(MD_RESUME_THUNK) || !md_resume_prepare() ||
        !md_resume_swap(md_resume_original_rel, md_resume_patched_rel)) {
        return 0;
    }
    md_resume_installed = 1;
    md_resume_armed = 1;
    InterlockedExchange(&md_resume_active, 1);
    return 1;
}
/* Open scopes still restore their own words; this gives the call back. */
static void md_resume_restore(void) {
    if (!md_resume_armed) {
        return;
    }
    InterlockedExchange(&md_resume_active, 0);
    if (md_resume_installed && md_resume_swap(md_resume_patched_rel, md_resume_original_rel)) {
        md_resume_installed = 0;
    }
    md_resume_restored = !md_resume_installed;
}
#endif
