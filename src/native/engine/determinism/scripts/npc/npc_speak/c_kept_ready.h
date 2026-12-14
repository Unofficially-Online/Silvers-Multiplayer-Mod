/* NPC ready, part kept in C in both builds: the 16-byte patch at the audio length store, its stub (near-page
 * code with an unwind entry) and its unsigned __int128 swap. The Rust observer npc_ready_observe is the
 * stub's helper (x4/thunk_emit.h). */

static unsigned __int128 npc_ready_original, npc_ready_patched;
static int npc_ready_installed, npc_ready_restored;

/* ---- Stub and patch ---- */

static size_t npc_ready_stub(unsigned char *out, size_t capacity, void *helper, void *continuation) {
    if (capacity < 320) {
        return 0;
    }
    unsigned char *p = out;
#define R_EMIT(...)                                  \
    do {                                             \
        const unsigned char bytes[] = {__VA_ARGS__}; \
        memcpy(p, bytes, sizeof(bytes));             \
        p += sizeof(bytes);                          \
    } while (0)
    R_EMIT(0x9c, 0x50, 0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53);
    R_EMIT(0x48, 0x81, 0xec, 0x80, 0, 0, 0);
    for (unsigned i = 0; i < 6; i++) {
        R_EMIT(0xf3, 0x0f, 0x7f, 0x44 + (i << 3), 0x24, 0x20 + i * 16);
    }
    /* RCX=self; XMM1 is already the Windows ABI second double argument. */
    R_EMIT(0x48, 0x8b, 0xcf, 0x48, 0xb8);
    memcpy(p, &helper, 8);
    p += 8;
    R_EMIT(0xff, 0xd0);
    for (unsigned i = 0; i < 6; i++) {
        R_EMIT(0xf3, 0x0f, 0x6f, 0x44 + (i << 3), 0x24, 0x20 + i * 16);
    }
    R_EMIT(0x48, 0x81, 0xc4, 0x80, 0, 0, 0, 0x41, 0x5b, 0x41, 0x5a, 0x41, 0x59, 0x41, 0x58, 0x5a, 0x59, 0x58,
           0x9d);
    R_EMIT(0xf2, 0x0f, 0x11, 0x4f, 0x18); /* Original store exactly once, with restored XMM1. */
    R_EMIT(0xff, 0x25, 0, 0, 0, 0);
    memcpy(p, &continuation, 8);
    p += 8;
#undef R_EMIT
    return (size_t)(p - out);
}
static int npc_ready_swap(unsigned __int128 expected, unsigned __int128 value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(NPC_READY_WORD), 16, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 actual =
            __sync_val_compare_and_swap((unsigned __int128 *)(X4P(NPC_READY_WORD)), expected, value);
    VirtualProtect(X4P(NPC_READY_WORD), 16, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(NPC_READY_WORD), 16);
    return actual == expected;
}
static int npc_ready_restore(void) {
    if (!npc_ready_installed) {
        return 1;
    }
    npc_ready_restored = npc_ready_swap(npc_ready_patched, npc_ready_original);
    if (npc_ready_restored) {
        npc_ready_installed = 0;
    }
    return npc_ready_restored;
}
/* The stub's unwind entry (x4/unwind.h), in the ticker's frame: the flags and rax..r11 pushed, then 0x80. */
static int npc_ready_unwind(const unsigned char *stub) {
    static const unwind_op_t ops[9] = {
            UNWIND_ALLOC(1, 8),      UNWIND_PUSH(2, UW_RAX),  UNWIND_PUSH(3, UW_RCX),
            UNWIND_PUSH(4, UW_RDX),  UNWIND_PUSH(6, UW_R8),   UNWIND_PUSH(8, UW_R9),
            UNWIND_PUSH(10, UW_R10), UNWIND_PUSH(12, UW_R11), UNWIND_ALLOC(19, 0x80)};
    return unwind_stub_add("npc_ready", stub, 320, NPC_READY_WORD + 7u, ops, 9) != NULL;
}
static int npc_ready_install(void) {
    const unsigned char expected[16] = {0xc8, 0x0f, 0x86, 0x5d, 3,    0,    0,    0xf2,
                                        0x0f, 0x11, 0x4f, 0x18, 0x83, 0x7f, 0x10, 0};
    if (!npc_finish_installed || !IsProcessorFeaturePresent(PF_COMPARE_EXCHANGE128) ||
        !hash_ok(X4P(X4_RVA_ENTITY_SPEAK_DATA_TICK_HEAD), 1555,
                 "8567c0d7897abe3c839a6485e88f7330b1061d635d422a50ce9d8fce0c0ee576") ||
        memcmp(X4P(NPC_READY_WORD), expected, 16)) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + 1664) - (intptr_t)(X4P(0x563fbc));
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    if (!thunk_slot_ready(1664)) {
        return 0;
    }
    if (!npc_ready_unwind(thunk + 1664)) {
        return 0;
    }
    memcpy(&npc_ready_original, X4P(NPC_READY_WORD), 16);
    npc_ready_patched = npc_ready_original;
    unsigned char *patch = (unsigned char *)&npc_ready_patched;
    patch[7] = 0xe9;
    int32_t rel = (int32_t)distance;
    memcpy(patch + 8, &rel, 4);
    if (!npc_ready_swap(npc_ready_original, npc_ready_patched)) {
        return 0;
    }
    npc_ready_installed = 1;
    return 1;
}
