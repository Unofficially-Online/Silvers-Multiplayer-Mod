/* SLHelper::Implementation::SetVulkanInfo. After a failed setup, X4 logs the error and calls
 * Shutdown at 0xfb1d9a. Shutdown releases the runtime and clears its active flag. With queues
 * present X4 can then call the cached slDLSSGGetState through the released module (0xfb1e37).
 * In the 36417 report the shutdown error immediately preceded that call and the main thread
 * ended up in the crash reporter. An earlier hang at 36938 was inside Shutdown itself.
 *
 * The guard replaces the error path's 'mov rcx,rbx; call Shutdown' (8 bytes at 0xfb1d97) with
 * 'mov rax,[rbx+0x30]; mov dword [rax],r15d; nop' (r15 is zero in the whole function): X4's
 * Streamline flags [0] on, [1] DLSS-G, [2] DLSS, [3] Reflex are cleared, as after a Shutdown, and
 * Streamline is neither shut down nor released. X4 then makes no further Streamline calls (its
 * own checks of byte [0]); the one late query (0xfb1e37) reaches a module still loaded. Shutdown
 * after the failed second setup was unsafe itself: an earlier guard that took the other exit
 * (Shutdown, then the epilogue) stopped the released-DLL crash but one X4 died in Streamline's
 * Shutdown with heap corruption 0xc0000374 (live 13 Dec, run F1). The success branch goes
 * straight to 0xfb1d9f as before. DLSS / frame generation stay off until X4 restarts.
 *
 * The guard stays in X4's code after a session stops. X4 calls SetVulkanInfo again only when it
 * rebuilds its graphics device: ProcessGraphicsStateChanges 0xfa396f, on the device-lost bit
 * 0x40000 of 0x6adfbc0, which only EndFrameSubmitPresent sets (0x100df07, a present answered
 * VK_ERROR_DEVICE_LOST). The first rebuild with Streamline active fails (eErrorInvalidIntegration).
 * In the 000848 report (13 Dec) that happened in the start menu 6.67 s after a resync in place,
 * where the stopped gate had restored the guard: X4 then crashed at 0xfb1e39. The five bytes jump
 * inside X4's own function and point at nothing of this DLL, so they outlive this DLL copy. The
 * next session's copy finds them and takes them over. X4LS_SL_GUARD_KEEP=0 restores them at the
 * stop as before (the control of the live test). */
#define SL_SETUP_SITE 0xfb1d97u
#define SL_SETUP_FN 0xfb1c10u
#define SL_SETUP_FN_SIZE 0x270u
static const unsigned char sl_setup_original[8]={0x48,0x8b,0xcb,0xe8,0xf1,0xde,0xff,0xff};
static const unsigned char sl_setup_failure[8]={0x48,0x8b,0x43,0x30,0x44,0x89,0x38,0x90};
static int sl_setup_installed;      /* this DLL copy's session holds the guard */
static LONG sl_setup_kept,sl_setup_adopted,sl_setup_rearmed;
static int sl_setup_keep_test=-1;   /* tests: -1 reads X4LS_SL_GUARD_KEEP */

/* The pins hash a copy of the function with the site's original bytes. A guard left by an earlier
 * DLL copy is the only other content accepted there, and the hash proves the rest. */
static int sl_setup_pins(void) {
    const char *setup,*shutdown;
    switch(x4_builds[x4_build].number) {
    case 611726:
        setup="609c9ef1687699f31ebc86a4ebf4b118d19eb86f0898b5d18b7d0097737e1602";
        shutdown="373e273e0a211b49a1ff38fe29b8caf647bc9f7e5fa567d428302ccf2586ae44";
        break;
    case 634655:
        setup="6878c8b839a8d273b545afb162802c36d147fd3abaeb29fc6f8d9e54ec26ee56";
        shutdown="ee1bbea319362c711a41a2591ac2249a72895ad99da28b55a15abaa7b86f63f1";
        break;
    default:return 0;
    }
    unsigned char code[SL_SETUP_FN_SIZE],*site=code+(SL_SETUP_SITE-SL_SETUP_FN);
    memcpy(code,X4P(SL_SETUP_FN),sizeof(code));
    const int guarded=!memcmp(site,sl_setup_failure,sizeof(sl_setup_failure));
    if(guarded) memcpy(site,sl_setup_original,sizeof(sl_setup_original));
    /* one 16-byte block (view_cas_bytes swaps the 8 bytes at once); r15 is zeroed at 0xfb1c64 */
    return (x4_rva(SL_SETUP_SITE)&15u)<=8u &&
        hash_ok(code,sizeof(code),setup) && hash_ok(X4P(0xfafc90u),0x48u,shutdown) &&
        (guarded || x4_rel_target(0xfb1d9fu,0xfb1d9bu)==0xfafc90u) &&
        !memcmp(X4P(0xfb1c64u),"\x45\x33\xff",3);
}
static int sl_setup_owned(void) {
    return !sl_setup_installed || !memcmp(X4P(SL_SETUP_SITE),sl_setup_failure,sizeof(sl_setup_failure));
}
static void sl_setup_note(const char *what) {
    char line[160];
    const int n=snprintf(line,sizeof(line),"[X4LAN] NATIVE_GATE SL_GUARD what=%s tick=%llu kept=%ld adopted=%ld rearmed=%ld\r\n",
                         what,(unsigned long long)stats.issued,(long)sl_setup_kept,(long)sl_setup_adopted,(long)sl_setup_rearmed);
    if(n>0 && (size_t)n<sizeof(line)) crash_note_write(line,n);
}
static int sl_setup_arm(void) {
    if(sl_setup_installed) return sl_setup_owned();
    if(!sl_setup_pins()) return 0;
    if(!memcmp(X4P(SL_SETUP_SITE),sl_setup_failure,sizeof(sl_setup_failure))) {
        sl_setup_installed=1;InterlockedIncrement(&sl_setup_adopted);sl_setup_note("adopted");return 1;
    }
    if(!view_cas_bytes(SL_SETUP_SITE,sl_setup_original,sl_setup_failure,sizeof(sl_setup_failure))) return 0;
    sl_setup_installed=1;return 1;
}
static int sl_setup_restore(void) {
    if(!sl_setup_installed) return 1;
    if(!view_cas_bytes(SL_SETUP_SITE,sl_setup_failure,sl_setup_original,sizeof(sl_setup_original))) return 0;
    sl_setup_installed=0;return 1;
}
static int sl_setup_keep_on(void) {
    if(sl_setup_keep_test>=0) return sl_setup_keep_test;
    char text[8];const DWORD n=GetEnvironmentVariableA("X4LS_SL_GUARD_KEEP",text,sizeof(text));
    return !(n==1 && text[0]=='0');
}
/* finish(): the guard stays (kept) while it is still the guard; restored only for the control. */
static int sl_setup_stop(void) {
    if(!sl_setup_installed) return 1;
    if(!sl_setup_keep_on()) return sl_setup_restore();
    if(!sl_setup_owned()) return 0;
    sl_setup_installed=0;InterlockedIncrement(&sl_setup_kept);sl_setup_note("kept");return 1;
}

/* gate.unhook() at X4's start menu puts X4's read-only sections back as this copy found them before its session
 * (lockstep_image_restore.h), the guard with them: X4's start menu was unguarded until the next copy's session armed
 * it again, and that copy wrote it fresh instead of adopting it (live 13 Dec, run P3: every round 'kept=1 adopted=0',
 * the site bytes original at the next arm). A copy that kept the guard at its stop writes it again right after the
 * restore, so the menu stays guarded and the next copy's image copy holds the guard (adopted at its arm, kept through
 * its own restore). 1 guarded (or nothing to do), 0 refused (pins changed: X4's bytes are left as restored). */
static int sl_setup_after_unhook(void) {
    if(!sl_setup_kept || sl_setup_installed || !sl_setup_keep_on()) return 1;
    if(!memcmp(X4P(SL_SETUP_SITE),sl_setup_failure,sizeof(sl_setup_failure))) return 1;
    if(!sl_setup_pins() || !view_cas_bytes(SL_SETUP_SITE,sl_setup_original,sl_setup_failure,sizeof(sl_setup_failure))) {
        sl_setup_note("rearm_refused");return 0;
    }
    InterlockedIncrement(&sl_setup_rearmed);sl_setup_note("rearmed");return 1;
}

/* Test only. X4LS_TEST_DEVICE_REBUILD_MS=N: N ms after this DLL copy's first stop, set X4's
 * device-lost bit as EndFrameSubmitPresent does, so X4 rebuilds its graphics device in the menu
 * (the 000848 chain without a real lost device). Refused unless X4's own write is where pinned. */
#define SL_GFX_FLAGS 0x6adfbc0u
#define SL_GFX_DEVICE_LOST 0x40000u
#define SL_PRESENT_LOST_OR 0x100df07u   /* or dword [rip+d], 0x40000 (10 bytes) */
#define SL_STREAMLINE_HELPER 0x6cf1908u
static LONG sl_rebuild_started;
static int sl_rebuild_pins(void) {
    const unsigned char *p=X4P(SL_PRESENT_LOST_OR);int32_t d;uint32_t imm;
    memcpy(&d,p+2,4);memcpy(&imm,p+6,4);
    return p[0]==0x81 && p[1]==0x0d && imm==SL_GFX_DEVICE_LOST && p+10+d==X4P(SL_GFX_FLAGS);
}
static unsigned sl_active_byte(void) {
    unsigned char *helper=NULL,*inner=NULL,on=0;
    if(!read_local(X4P(SL_STREAMLINE_HELPER),&helper,8) || !helper || !read_local(helper+0x30,&inner,8) || !inner ||
       !read_local(inner,&on,1)) return 9u;
    return on!=0;
}
static DWORD WINAPI sl_rebuild_thread(void *arg) {
    const DWORD ms=(DWORD)(uintptr_t)arg;
    Sleep(ms);
    char line[200];int n;
    if(!sl_rebuild_pins()) n=snprintf(line,sizeof(line),"[X4LAN] NATIVE_GATE SL_TEST_REBUILD refused ms=%lu\r\n",(unsigned long)ms);
    else {
        const unsigned sl=sl_active_byte();
        const unsigned guard=!memcmp(X4P(SL_SETUP_SITE),sl_setup_failure,sizeof(sl_setup_failure));
        InterlockedOr((volatile LONG*)X4P(SL_GFX_FLAGS),(LONG)SL_GFX_DEVICE_LOST);
        n=snprintf(line,sizeof(line),"[X4LAN] NATIVE_GATE SL_TEST_REBUILD set ms=%lu sl=%u guard=%u\r\n",(unsigned long)ms,sl,guard);
    }
    if(n>0 && (size_t)n<sizeof(line)) crash_note_write(line,n);
    return 0;
}
static void sl_rebuild_after_stop(void) {
    char text[16];const DWORD n=GetEnvironmentVariableA("X4LS_TEST_DEVICE_REBUILD_MS",text,sizeof(text));
    if(!n || n>=sizeof(text)) return;
    char *end=NULL;const unsigned long ms=strtoul(text,&end,10);
    if(!stats.issued || !end || *end || !ms || ms>600000ul || InterlockedExchange(&sl_rebuild_started,1)) return;
    HANDLE thread=CreateThread(NULL,0,sl_rebuild_thread,(void*)(uintptr_t)ms,0,NULL);
    if(thread) CloseHandle(thread);
}
