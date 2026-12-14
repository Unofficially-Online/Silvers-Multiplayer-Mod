/* Pilot native, part: our code in X4's way: the vtable routers, the cursor trampoline and the five
 * 16-byte entry patches. */

/* ---- (2) Routers of three PlayerController vtable slots ---- */

/* Compare the controller, then a plain jump: every register and stack argument reaches the target. */
__attribute__((naked)) static void pnat_vf6(void) {
    __asm__ volatile("cmpq pnat_route_controller(%rip), %rcx\n\tjne 1f\n\tlock incq pnat_vf_hits(%rip)\n\t"
                     "jmpq *pnat_vf_base(%rip)\n1:\n\tjmpq *pnat_vf_orig(%rip)\n\t");
}
__attribute__((naked)) static void pnat_vf7(void) {
    __asm__ volatile("cmpq pnat_route_controller(%rip), %rcx\n\tjne 1f\n\tlock incq pnat_vf_hits+8(%rip)\n\t"
                     "jmpq *pnat_vf_base+8(%rip)\n1:\n\tjmpq *pnat_vf_orig+8(%rip)\n\t");
}
__attribute__((naked)) static void pnat_vf10(void) {
    __asm__ volatile("cmpq pnat_route_controller(%rip), %rcx\n\tjne 1f\n\tlock incq pnat_vf_hits+16(%rip)\n\t"
                     "jmpq *pnat_vf_base+16(%rip)\n1:\n\tjmpq *pnat_vf_orig+16(%rip)\n\t");
}
/* ---- (5) The cursor trampoline ---- */

/* X4's first 18 bytes of its cursor steering (pinned, position independent), then a jump to the rest of its
 * body, which runs with X4's own stack frame. */
__attribute__((naked)) static void pnat_cursor_trampoline(void) {
    __asm__ volatile(".byte 0x48,0x8b,0xc4,0x48,0x89,0x48,0x08,0x53,0x55,0x41,0x56\n\t"
                     ".byte 0x48,0x81,0xec,0xa0,0x00,0x00,0x00\n\tjmpq *pnat_cursor_resume(%rip)\n\t");
}
static const unsigned char pnat_cursor_prologue[18] = {0x48, 0x8b, 0xc4, 0x48, 0x89, 0x48, 0x08, 0x53, 0x55,
                                                       0x41, 0x56, 0x48, 0x81, 0xec, 0xa0, 0x00, 0x00, 0x00};

/* ---- (1), (4), (5): the 16-byte entry patches, with the bytes X4 has there ---- */

#ifndef X4MP_RUST_PILOT_NATIVE /* Rust: the hooks are the Rust exports (rust.h) */
static unsigned char pnat_authority(void *controller);
static void pnat_dispatch_action(unsigned char *map, int id);
static void pnat_dispatch_state(unsigned char *map, int id, unsigned char active);
static void pnat_dispatch_range(unsigned char *map, int id, float value);
static void pnat_cursor(void *controller);
#endif
static pnat_patch pnat_patches[] = {
        {PNAT_AUTHORITY_RVA,
         (void *)pnat_authority,
         {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x83, 0x3d, 0x7a, 0xda, 0x1b, 0x02, 0x00, 0x48, 0x8b},
         0,
         0,
         0},
        {0x1255cd0u,
         (void *)pnat_dispatch_action,
         {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48},
         0,
         0,
         0},
        {0x1255dd0u,
         (void *)pnat_dispatch_state,
         {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57},
         0,
         0,
         0},
        {0x1255ee0u,
         (void *)pnat_dispatch_range,
         {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x30, 0x48},
         0,
         0,
         0},
        {PNAT_CURSOR_RVA,
         (void *)pnat_cursor,
         {0x48, 0x8b, 0xc4, 0x48, 0x89, 0x48, 0x08, 0x53, 0x55, 0x41, 0x56, 0x48, 0x81, 0xec, 0xa0, 0x00},
         0,
         0,
         0}};
#define PNAT_PATCH_COUNT (sizeof(pnat_patches) / sizeof(*pnat_patches))
