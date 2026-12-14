/* ---- Instruction builders ---- */

/* jmp [rip+0] and the target after it: 14 bytes. */
static void thunk_absolute_jump(unsigned char *out, void *target) {
    const unsigned char op[6] = {0xff, 0x25, 0, 0, 0, 0};
    memcpy(out, op, 6);
    memcpy(out + 6, &target, 8);
}
/* mov r11, target; jmp r11: 13 bytes. r11 is no argument and unused on entry to these X4 functions; unlike
 * jmp [rip], the unwinder cannot take it for a tail epilogue while the copied stack adjustments hold. */
static void thunk_r11_jump(unsigned char *out, void *target) {
    out[0] = 0x49;
    out[1] = 0xbb;
    memcpy(out + 2, &target, 8);
    out[10] = 0x41;
    out[11] = 0xff;
    out[12] = 0xe3;
}
