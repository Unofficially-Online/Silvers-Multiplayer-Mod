/* Scope flags, part: the TEB thread identifier. */

/* GetCurrentThreadId's answer from the TEB, without the call: every entry on every thread asks. */
static inline DWORD scf_thread(void) {
    return *(const DWORD *)((const unsigned char *)NtCurrentTeb() + 0x48);
}
