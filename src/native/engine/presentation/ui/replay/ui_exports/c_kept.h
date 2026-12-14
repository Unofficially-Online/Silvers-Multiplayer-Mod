/* UI exports, kept C part (the Rust build includes it too): the decision's address for our page, the common
 * handler and the stubs, its unwind entry, the page near the image. Needs: ux_record and ux_target. */

static uint32_t (*const ux_record_ptr)(uint32_t, const unsigned char *) = ux_record;

/* ---- The common handler and the stubs ---- */

/* The common handler: entry rsp = 8 mod 16 (return address), eax = the export's index. */
static const unsigned char ux_common_code[] = {
        0x51, 0x52, 0x41, 0x50, 0x41, 0x51, /* push rcx; push rdx; push r8; push r9 */
        0x48, 0x83, 0xec, 0x68, /* sub rsp,0x68: shadow 0x20, xmm 0x40, index +0x60; rsp = 0 mod 16 */
        0xf3, 0x0f, 0x7f, 0x44, 0x24, 0x20, /* movdqu [rsp+0x20],xmm0 */
        0xf3, 0x0f, 0x7f, 0x4c, 0x24, 0x30, /* movdqu [rsp+0x30],xmm1 */
        0xf3, 0x0f, 0x7f, 0x54, 0x24, 0x40, /* movdqu [rsp+0x40],xmm2 */
        0xf3, 0x0f, 0x7f, 0x5c, 0x24, 0x50, /* movdqu [rsp+0x50],xmm3 */
        0x48, 0x89, 0x44, 0x24, 0x60, /* mov [rsp+0x60],rax */
        0x89, 0xc1, /* mov ecx,eax */
        0x48, 0x89, 0xe2, /* mov rdx,rsp: the frame */
        0x48, 0xb8, 0,    0,    0,    0,    0,    0,    0,    0, /* mov rax,imm64 (ux_record) at +0x2e */
        0xff, 0xd0, /* call rax */
        0x41, 0x89, 0xc2, /* mov r10d,eax: the decision */
        0x48, 0x8b, 0x44, 0x24, 0x60, /* mov rax,[rsp+0x60] */
        0xf3, 0x0f, 0x6f, 0x44, 0x24, 0x20, /* movdqu xmm0,[rsp+0x20] */
        0xf3, 0x0f, 0x6f, 0x4c, 0x24, 0x30, 0xf3, 0x0f, 0x6f, 0x54, 0x24,
        0x40, 0xf3, 0x0f, 0x6f, 0x5c, 0x24, 0x50, 0x48, 0x83, 0xc4, 0x68, /* add rsp,0x68 */
        0x41, 0x59, 0x41, 0x58, 0x5a, 0x59, /* pop r9; pop r8; pop rdx; pop rcx */
        0x45, 0x85, 0xd2, /* test r10d,r10d */
        0x74, 0x10, /* jz refuse */
        0x49, 0xbb, 0,    0,    0,    0,    0,    0,    0,    0, /* mov r11,imm64 (ux_target) at +0x69 */
        0x89, 0xc0, /* mov eax,eax (zero-extend the index) */
        0x41, 0xff, 0x24, 0xc3, /* jmp [r11+rax*8] */
        0x31, 0xc0, 0xc3, /* refuse: xor eax,eax; ret */
};
#define UX_COMMON_RECORD 0x2eu
#define UX_COMMON_TARGET 0x69u
/* Page layout: common handler at 0, stubs from 0x1000 (16 bytes each). */
static void ux_write_code(unsigned char *page, unsigned count) {
    memset(page, 0xcc, UX_PAGE_BYTES);
    memcpy(page, ux_common_code, sizeof(ux_common_code));
    void *record = (void *)ux_record_ptr, *targets = (void *)ux_target;
    memcpy(page + UX_COMMON_RECORD, &record, 8);
    memcpy(page + UX_COMMON_TARGET, &targets, 8);
    for (unsigned i = 0; i < count; i++) {
        unsigned char *s = page + 0x1000u + i * UX_STUB;
        s[0] = 0xb8;
        memcpy(s + 1, &i, 4); /* mov eax,i */
        int32_t rel = (int32_t)((intptr_t)page - (intptr_t)(s + 10));
        s[5] = 0xe9;
        memcpy(s + 6, &rel, 4); /* jmp common */
    }
}
/* The common handler's unwind entry (x4/unwind.h): reached from an export's call (through its stub's jmp), so
 * its caller's return address on top; rcx, rdx, r8, r9 pushed, then sub rsp,0x68. The stubs only jump. */
static int ux_unwind(unsigned char *page) {
    static const unwind_op_t ops[5] = {UNWIND_PUSH(1, UW_RCX), UNWIND_PUSH(2, UW_RDX), UNWIND_PUSH(4, UW_R8),
                                       UNWIND_PUSH(6, UW_R9), UNWIND_ALLOC(10, 0x68)};
    return unwind_stub_add("ui_exports common", page, sizeof(ux_common_code), 0, ops, 5) != NULL;
}
/* A page within 4 GB above the image: the table's entries are 32-bit RVAs. */
static unsigned char *ux_alloc_page(unsigned char *base, size_t size) {
    uintptr_t start = ((uintptr_t)base + size + 0xffffu) & ~(uintptr_t)0xffff;
    for (uintptr_t at = start; at + UX_PAGE_BYTES - (uintptr_t)base < 0xffff0000u; at += 0x10000u) {
        unsigned char *p = VirtualAlloc((void *)at, UX_PAGE_BYTES, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (p) {
            return p;
        }
    }
    return NULL;
}
