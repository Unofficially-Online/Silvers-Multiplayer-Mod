/* Keep the actual game call and the test double under the same access-violation guard. */
static void (*uics_crate_open_test)(unsigned char *, unsigned char *);
static int uics_crate_call(unsigned char *open, unsigned char *crate, unsigned char *player) {
    int fault = 0;
    __try {
        if (uics_crate_open_test) {
            uics_crate_open_test(crate, player);
        } else {
            ((void (*)(unsigned char *, unsigned char *))(void *)open)(crate, player);
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    return !fault;
}
