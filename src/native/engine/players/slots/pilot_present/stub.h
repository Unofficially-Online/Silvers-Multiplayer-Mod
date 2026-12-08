/* Pilot present, part: a stub on the slots' near page, entered by a jump from inside an X4 function (the
 * sound's source; pilot_death.h and md_fullscreen.h place theirs with it too). */

/* ---- The stub, its unwind entry, its site ---- */

/* A stub entered by a jump from inside an X4 function. It keeps rax..r11, the flags and xmm0..xmm5.
 * `load` (at most 16 bytes) puts the arguments into rcx and rdx; xmm2 stays as it came (a double).
 * `fn` is called; its answer goes nowhere, into r12, or into the saved r9 or rax (PSND_OUT_*).
 * Then X4's own `tail` (at most 16 bytes: the instructions the site's jump replaced), and a jump to `resume`.
 * at_entry: the site is a function's first instruction (rsp 8 mod 16), else inside a body (rsp 16-aligned).
 * Answers the bytes written; 0 when they do not fit in `room`. */
#define PSND_STUB_ROOM 0xc0u
enum {
    PSND_OUT_NONE,
    PSND_OUT_R12,
    PSND_OUT_R9,
    PSND_OUT_RAX
};
static unsigned psnd_stub(unsigned char *p, unsigned room, const unsigned char *load, unsigned load_size,
                          const void *fn, int out, int at_entry, const unsigned char *tail,
                          unsigned tail_size, const void *resume) {
    static const unsigned char save[] = {0x50, 0x51, 0x52, 0x41, 0x50, 0x41,
                                         0x51, 0x41, 0x52, 0x41, 0x53, 0x9c}; /* push rax..r11, pushfq */
    static const unsigned char xsave[] = {
            0xf3, 0x0f, 0x7f, 0x44, 0x24, 0x20, 0xf3, 0x0f, 0x7f, 0x4c, 0x24, 0x30, 0xf3,
            0x0f, 0x7f, 0x54, 0x24, 0x40, 0xf3, 0x0f, 0x7f, 0x5c, 0x24, 0x50, 0xf3, 0x0f,
            0x7f, 0x64, 0x24, 0x60, 0xf3, 0x0f, 0x7f, 0x6c, 0x24, 0x70}; /* movdqu [rsp+0x20..0x7f], xmm0..5 */
    static const unsigned char xback[] = {0xf3, 0x0f, 0x6f, 0x44, 0x24, 0x20, 0xf3, 0x0f, 0x6f,
                                          0x4c, 0x24, 0x30, 0xf3, 0x0f, 0x6f, 0x54, 0x24, 0x40,
                                          0xf3, 0x0f, 0x6f, 0x5c, 0x24, 0x50, 0xf3, 0x0f, 0x6f,
                                          0x64, 0x24, 0x60, 0xf3, 0x0f, 0x6f, 0x6c, 0x24, 0x70};
    static const unsigned char back[] = {0x9d, 0x41, 0x5b, 0x41, 0x5a, 0x41,
                                         0x59, 0x41, 0x58, 0x5a, 0x59, 0x58}; /* popfq, pop r11..rax */
    const uint32_t frame =
            at_entry ? 0x88u : 0x80u; /* the call with rsp 16-aligned, 0x20 of shadow, xmm0..5 above it */
    unsigned n = 0;
    if (load_size > 16 || tail_size > 16 || out < PSND_OUT_NONE || out > PSND_OUT_RAX ||
        sizeof(save) + 7 + sizeof(xsave) + load_size + 12 + 8 + sizeof(xback) + 7 + sizeof(back) + tail_size +
                        14 >
                room) {
        return 0;
    }
    memcpy(p + n, save, sizeof(save));
    n += sizeof(save);
    p[n++] = 0x48;
    p[n++] = 0x81;
    p[n++] = 0xec;
    memcpy(p + n, &frame, 4);
    n += 4; /* sub rsp, frame */
    memcpy(p + n, xsave, sizeof(xsave));
    n += sizeof(xsave);
    memcpy(p + n, load, load_size);
    n += load_size;
    p[n++] = 0x48;
    p[n++] = 0xb8;
    memcpy(p + n, &fn, 8);
    n += 8; /* mov rax, fn */
    p[n++] = 0xff;
    p[n++] = 0xd0; /* call rax */
    if (out == PSND_OUT_R12) {
        p[n++] = 0x49;
        p[n++] = 0x89;
        p[n++] = 0xc4;
    } /* mov r12, rax */
    /* mov [rsp+frame+0x18] (the saved r9) or [rsp+frame+0x38] (the saved rax), rax */
    if (out == PSND_OUT_R9 || out == PSND_OUT_RAX) {
        const uint32_t at = frame + (out == PSND_OUT_R9 ? 0x18u : 0x38u);
        p[n++] = 0x48;
        p[n++] = 0x89;
        p[n++] = 0x84;
        p[n++] = 0x24;
        memcpy(p + n, &at, 4);
        n += 4;
    }
    memcpy(p + n, xback, sizeof(xback));
    n += sizeof(xback);
    p[n++] = 0x48;
    p[n++] = 0x81;
    p[n++] = 0xc4;
    memcpy(p + n, &frame, 4);
    n += 4; /* add rsp, frame */
    memcpy(p + n, back, sizeof(back));
    n += sizeof(back);
    if (tail_size) {
        memcpy(p + n, tail, tail_size);
        n += tail_size;
    }
    n += pview_abs_jump(p + n, resume);
    return n;
}
/* A stub's unwind entry (x4/unwind.h): in the site's frame (at a function's entry: its caller's return
 * address on top), rax..r11 and the flags pushed, then the frame below them. */
static int psnd_unwind(unsigned site, const unsigned char *stub, unsigned n, int at_entry) {
    const unwind_op_t ops[9] = {
            UNWIND_PUSH(1, UW_RAX),  UNWIND_PUSH(2, UW_RCX), UNWIND_PUSH(3, UW_RDX),
            UNWIND_PUSH(5, UW_R8),   UNWIND_PUSH(7, UW_R9),  UNWIND_PUSH(9, UW_R10),
            UNWIND_PUSH(11, UW_R11), UNWIND_ALLOC(12, 8),    UNWIND_ALLOC(19, at_entry ? 0x88u : 0x80u)};
    return unwind_stub_add_in(pnat_base, "slots page sound stub", stub, n, site, ops, 9) != NULL;
}
/* A site of `size` (5..8) bytes in one 16-byte block becomes a jump to the stub at `offset` on the slots'
 * near page, and nops: the stub written first (the page writable for the write only), then the site by
 * CAS. 1 done. */
static int psnd_site_install(unsigned site, const unsigned char *original, unsigned size, unsigned offset,
                             const unsigned char *load, unsigned load_size, const void *fn, int out,
                             int at_entry, const unsigned char *tail, unsigned tail_size, unsigned resume,
                             unsigned char *patched) {
    DWORD old, ignored;
    unsigned char stub[PSND_STUB_ROOM];
    if (!pslot_page || size < 5 || size > 8 || offset + PSND_STUB_ROOM > PVIEW_PAGE ||
        memcmp(X4B(pnat_base, site), original, size) || ((site + size - 1u) & ~15u) != (site & ~15u)) {
        return 0;
    }
    const unsigned n = psnd_stub(stub, sizeof(stub), load, load_size, fn, out, at_entry, tail, tail_size,
                                 X4B(pnat_base, resume));
    if (!n || !VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(pslot_page + offset, 0xcc, PSND_STUB_ROOM);
    memcpy(pslot_page + offset, stub, n);
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    if (!psnd_unwind(site, pslot_page + offset, n, at_entry)) {
        return 0;
    }
    const int32_t rel = (int32_t)((intptr_t)(pslot_page + offset) - (intptr_t)(X4B(pnat_base, site) + 5));
    patched[0] = 0xe9;
    memcpy(patched + 1, &rel, 4);
    memset(patched + 5, 0x90, size - 5);
    return pview_cas(site, original, patched, size);
}
