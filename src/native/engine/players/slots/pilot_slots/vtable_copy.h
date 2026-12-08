/* Pilot slots, part: the pieces of C_k's vtable copy: the routes of slots 6/7/10, the PlayerController
 * branches, and the counting thunks of every other slot. */

/* ---- Routes ---- */
/* vfunc 6/7/10: the route of the controller's own copy (vptr-0x28/-0x20/-0x18). */
__attribute__((naked)) static void pslot_route6(void) {
    __asm__ volatile("lock incq pslot_route_hits(%rip)\n\tmovq (%rcx), %rax\n\tjmpq *-0x28(%rax)\n\t");
}
__attribute__((naked)) static void pslot_route7(void) {
    __asm__ volatile("lock incq pslot_route_hits+8(%rip)\n\tmovq (%rcx), %rax\n\tjmpq *-0x20(%rax)\n\t");
}
__attribute__((naked)) static void pslot_route10(void) {
    __asm__ volatile("lock incq pslot_route_hits+16(%rip)\n\tmovq (%rcx), %rax\n\tjmpq *-0x18(%rax)\n\t");
}

/* ---- PlayerController branches ---- */

/* The PlayerController branch of 6/7/10: the stock prologue without the global
 * test (cmp [0x2f4b7d8],0 and its jne), continuing where flight control 1 goes
 * (d8a6ee / d8b45a / d8b7e4: the +0xd1 test, then the controller's own state). */
static const unsigned char pslot_pro6a[27] = {0x48, 0x89, 0x5c, 0x24, 0x20, 0xf2, 0x0f, 0x11, 0x54,
                                              0x24, 0x18, 0x55, 0x56, 0x41, 0x57, 0x48, 0x8d, 0x6c,
                                              0x24, 0x80, 0x48, 0x81, 0xec, 0x80, 0x01, 0x00, 0x00};
static const unsigned char pslot_pro6b[23] = {0x45, 0x0f, 0xb6, 0xf9, 0x44, 0x0f, 0x29, 0xa4,
                                              0x24, 0x10, 0x01, 0x00, 0x00, 0x48, 0x8b, 0xf2,
                                              0x44, 0x0f, 0x28, 0xe2, 0x48, 0x8b, 0xd9};
static const unsigned char pslot_pro7a[24] = {0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x6c,
                                              0x24, 0x20, 0xf2, 0x0f, 0x11, 0x54, 0x24, 0x18,
                                              0x57, 0x48, 0x81, 0xec, 0x80, 0x00, 0x00, 0x00};
static const unsigned char pslot_pro7b[10] = {0x41, 0x0f, 0xb6, 0xe9, 0x48, 0x8b, 0xfa, 0x48, 0x8b, 0xd9};
static const unsigned char pslot_pro10a[15] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74,
                                               0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x30};
static const unsigned char pslot_pro10b[18] = {0x41, 0x0f, 0xb6, 0xf1, 0x0f, 0x29, 0x74, 0x24, 0x20,
                                               0x48, 0x8b, 0xda, 0x0f, 0x28, 0xf2, 0x48, 0x8b, 0xf9};
static const struct {
    unsigned a, a_len, b, b_len, resume;
    const unsigned char *pa, *pb;
} pslot_branches[3] = {{0xd8a680u, 27, 0xd8a6a3u, 23, 0xd8a6eeu, pslot_pro6a, pslot_pro6b},
                       {0xd8b3e0u, 24, 0xd8b400u, 10, 0xd8b45au, pslot_pro7a, pslot_pro7b},
                       {0xd8b790u, 15, 0xd8b7a7u, 18, 0xd8b7e4u, pslot_pro10a, pslot_pro10b}};
__attribute__((naked)) static void pslot_player6(void) {
    __asm__ volatile(
            ".byte 0x48,0x89,0x5c,0x24,0x20,0xf2,0x0f,0x11,0x54,0x24,0x18,0x55,0x56,0x41,0x57,0x48,0x8d,0x6c,0x24\n\t"
            ".byte 0x80,0x48,0x81,0xec,0x80,0x01,0x00,0x00\n\t"
            ".byte 0x45,0x0f,0xb6,0xf9,0x44,0x0f,0x29,0xa4,0x24,0x10,0x01,0x00,0x00,0x48,0x8b,0xf2,0x44,0x0f,0x28\n\t"
            ".byte 0xe2,0x48,0x8b,0xd9\n\tjmpq *pslot_player_resume(%rip)\n\t");
}
__attribute__((naked)) static void pslot_player7(void) {
    __asm__ volatile(
            ".byte 0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x20,0xf2,0x0f,0x11,0x54,0x24,0x18,0x57,0x48,0x81\n\t"
            ".byte 0xec,0x80,0x00,0x00,0x00\n\t"
            ".byte 0x41,0x0f,0xb6,0xe9,0x48,0x8b,0xfa,0x48,0x8b,0xd9\n\tjmpq *pslot_player_resume+8(%rip)\n\t");
}
__attribute__((naked)) static void pslot_player10(void) {
    __asm__ volatile(
            ".byte 0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x30\n\t"
            ".byte 0x41,0x0f,0xb6,0xf1,0x0f,0x29,0x74,0x24,0x20,0x48,0x8b,0xda,0x0f,0x28,0xf2,0x48,0x8b,0xf9\n\t"
            "jmpq *pslot_player_resume+16(%rip)\n\t");
}

/* ---- Counting thunks ---- */

/* Every other slot: count (inside a scope, rendering or simulating; the last with its caller,
 * rax, r10 and r11 are free at a call) and jump to the stock entry. */
#define PSLOT_THUNK(i)                                                                                             \
    __attribute__((naked)) static void pslot_thunk_##i(void) {                                                     \
        __asm__ volatile(                                                                                          \
                "cmpl $0, pslot_in_scope(%rip)\n\tjne 1f\n\tcmpl $0, render_rng_in_slot(%rip)\n\tjne 2f\n\t"       \
                "lock incq pslot_getter_out+8*" #i                                                                 \
                "(%rip)\n\tmovl $1, %eax\n\tlock xaddl %eax, pslot_caller_head(%rip)\n\t"                          \
                "andl $1023, %eax\n\tshlq $4, %rax\n\tleaq pslot_caller_ring(%rip), %r11\n\tmovq (%rsp), %r10\n\t" \
                "movq %r10, (%r11,%rax)\n\tmovq $" #i ", 8(%r11,%rax)\n\tjmpq *pslot_getter_orig+8*" #i            \
                "(%rip)\n"                                                                                         \
                "1:\n\tlock incq pslot_getter_in+8*" #i "(%rip)\n\tjmpq *pslot_getter_orig+8*" #i "(%rip)\n"       \
                "2:\n\tlock incq pslot_getter_render+8*" #i "(%rip)\n\tjmpq *pslot_getter_orig+8*" #i              \
                "(%rip)\n\t");                                                                                     \
    }
#define PSLOT_THUNKS(X) \
    X(0)                \
    X(1)                \
    X(2)                \
    X(3)                \
    X(4)                \
    X(5)                \
    X(6)                \
    X(7)                \
    X(8)                \
    X(9)                \
    X(10)               \
    X(11)               \
    X(12)               \
    X(13)               \
    X(14)               \
    X(15)               \
    X(16)               \
    X(17)               \
    X(18)               \
    X(19)               \
    X(20)               \
    X(21)               \
    X(22)               \
    X(23)               \
    X(24)               \
    X(25)               \
    X(26)               \
    X(27)               \
    X(28)               \
    X(29)               \
    X(30)               \
    X(31)               \
    X(32)               \
    X(33)               \
    X(34)               \
    X(35)               \
    X(36)               \
    X(37)               \
    X(38)               \
    X(39)               \
    X(40)               \
    X(41)               \
    X(42)               \
    X(43)               \
    X(44)               \
    X(45)               \
    X(46)               \
    X(47)               \
    X(48)               \
    X(49)               \
    X(50)               \
    X(51)               \
    X(52)               \
    X(53)               \
    X(54)               \
    X(55)               \
    X(56)               \
    X(57)               \
    X(58)               \
    X(59)               \
    X(60)               \
    X(61)               \
    X(62)               \
    X(63)               \
    X(64)               \
    X(65)               \
    X(66)               \
    X(67)               \
    X(68)               \
    X(69)               \
    X(70)
PSLOT_THUNKS(PSLOT_THUNK)
#define PSLOT_THUNK_PTR(i) (void *)pslot_thunk_##i,
static void *const pslot_thunks[PSLOT_VT_SLOTS] = {PSLOT_THUNKS(PSLOT_THUNK_PTR)};
