/* SLHelper::Implementation::SetVulkanInfo. After a failed setup, X4 logs the error and calls
 * Shutdown at 0xfb1d9a. Shutdown releases the runtime and clears its active flag. With queues
 * present X4 can then call the cached slDLSSGGetState through the released module (0xfb1e37).
 * In the 36417 report the shutdown error immediately preceded that call and the main thread
 * ended up in the crash reporter. An earlier hang at 36938 was inside Shutdown itself.
 *
 * Reuse this same function's other failure exit, which calls the same Shutdown with the same
 * helper in rcx and jumps to the epilogue. Only the error path changes. The success branch
 * goes straight to 0xfb1d9f as before. This cannot unblock a driver stalled inside Shutdown. */
#define SL_SETUP_SITE 0xfb1d9au
static const unsigned char sl_setup_original[5]={0xe8,0xf1,0xde,0xff,0xff};
static const unsigned char sl_setup_failure[5]={0xe9,0x24,0xff,0xff,0xff};
static int sl_setup_installed;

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
    return (x4_rva(SL_SETUP_SITE)&15u)<=11u &&
        hash_ok(X4P(0xfb1c10u),0x270u,setup) && hash_ok(X4P(0xfafc90u),0x48u,shutdown) &&
        x4_rel_target(0xfb1d9fu,0xfb1d9bu)==0xfafc90u &&
        x4_rel_target(0xfb1cc8u,0xfb1cc4u)==0xfafc90u &&
        x4_rel_target(0xfb1ccdu,0xfb1cc9u)==0xfb1e57u &&
        X4P(SL_SETUP_SITE)+5-0xdc==X4P(0xfb1cc3u);
}
static int sl_setup_owned(void) {
    return !sl_setup_installed || !memcmp(X4P(SL_SETUP_SITE),sl_setup_failure,sizeof(sl_setup_failure));
}
static int sl_setup_arm(void) {
    if(sl_setup_installed) return sl_setup_owned();
    if(!sl_setup_pins() || !view_cas_bytes(SL_SETUP_SITE,sl_setup_original,sl_setup_failure,sizeof(sl_setup_failure))) return 0;
    sl_setup_installed=1;return 1;
}
static int sl_setup_restore(void) {
    if(!sl_setup_installed) return 1;
    if(!view_cas_bytes(SL_SETUP_SITE,sl_setup_failure,sl_setup_original,sizeof(sl_setup_original))) return 0;
    sl_setup_installed=0;return 1;
}
