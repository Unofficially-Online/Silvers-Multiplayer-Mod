
/* The calling thread's game time (the X4 TLS block +0x300 once its +0x10 flag is set); 0 when not yet. */
static int nrw_thread_now(double *now) {
    /* direct reads: the original reads the same words next */
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    if (!slots || !slots[0] || !((volatile unsigned char *)slots[0])[0x10]) {
        return 0;
    }
    memcpy(now, (const unsigned char *)slots[0] + 0x300, 8);
    return 1;
}
