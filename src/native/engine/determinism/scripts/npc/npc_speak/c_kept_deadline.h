/* NPC deadline, part kept in C in both builds: the 16-byte patch at the audio-finished test, its stub
 * (near-page code with an unwind entry) and its unsigned __int128 swap. npc_deadline_route (Rust in the
 * Rust build) is the stub's helper (x4/thunk_emit.h). */

static unsigned __int128 npc_deadline_original, npc_deadline_patched;
static int npc_deadline_installed, npc_deadline_restored;

/* ---- Stub and patch ---- */

static size_t npc_deadline_stub(unsigned char *out, size_t capacity, void *helper, void *fallthrough,
                                void *immediate, void *deadline) {
    if (capacity < 320) {
        return 0;
    }
    unsigned char *p = out, *not_finished, *use_deadline;
#define NPC_EMIT(...)                                \
    do {                                             \
        const unsigned char bytes[] = {__VA_ARGS__}; \
        memcpy(p, bytes, sizeof(bytes));             \
        p += sizeof(bytes);                          \
    } while (0)
#define NPC_ABS_JUMP(target)              \
    do {                                  \
        NPC_EMIT(0xff, 0x25, 0, 0, 0, 0); \
        memcpy(p, &(target), 8);          \
        p += 8;                           \
    } while (0)
    NPC_EMIT(0x41, 0x83, 0xba, 0x28, 0x01, 0, 0, 0x0b); /* Original cmp [r10+128],11 exactly once. */
    NPC_EMIT(0x0f, 0x85);
    not_finished = p;
    memset(p, 0, 4);
    p += 4;
    NPC_EMIT(0x9c, 0x50, 0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53);
    NPC_EMIT(0x48, 0x81, 0xec, 0x80, 0, 0, 0); /* Aligned body RSP; 32 shadow + 96 XMM spills. */
    for (unsigned i = 0; i < 6; i++) {
        NPC_EMIT(0xf3, 0x0f, 0x7f, 0x44 + (i << 3), 0x24, 0x20 + i * 16);
    }
    NPC_EMIT(0x48, 0x8b, 0xcf, 0x49, 0x8b, 0xd2, 0x48, 0xb8);
    memcpy(p, &helper, 8);
    p += 8;
    NPC_EMIT(0xff, 0xd0, 0x84, 0xc0);
    NPC_EMIT(0x0f, 0x85);
    use_deadline = p;
    memset(p, 0, 4);
    p += 4;
    for (unsigned route = 0; route < 2; route++) {
        if (route) {
            int32_t rel = (int32_t)(p - (use_deadline + 4));
            memcpy(use_deadline, &rel, 4);
        }
        for (unsigned i = 0; i < 6; i++) {
            NPC_EMIT(0xf3, 0x0f, 0x6f, 0x44 + (i << 3), 0x24, 0x20 + i * 16);
        }
        NPC_EMIT(0x48, 0x81, 0xc4, 0x80, 0, 0, 0, 0x41, 0x5b, 0x41, 0x5a, 0x41, 0x59, 0x41, 0x58, 0x5a, 0x59,
                 0x58, 0x9d);
        void *target = route ? deadline : immediate;
        NPC_ABS_JUMP(target);
    }
    int32_t rel = (int32_t)(p - (not_finished + 4));
    memcpy(not_finished, &rel, 4);
    NPC_ABS_JUMP(fallthrough);
#undef NPC_ABS_JUMP
#undef NPC_EMIT
    return (size_t)(p - out);
}
static int npc_deadline_swap(unsigned __int128 expected, unsigned __int128 value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(NPC_DEADLINE_WORD), 16, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    unsigned __int128 actual =
            __sync_val_compare_and_swap((unsigned __int128 *)(X4P(NPC_DEADLINE_WORD)), expected, value);
    VirtualProtect(X4P(NPC_DEADLINE_WORD), 16, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(NPC_DEADLINE_WORD), 16);
    return actual == expected;
}
static int npc_deadline_restore(void) {
    if (!npc_deadline_installed) {
        return 1;
    }
    npc_deadline_restored = npc_deadline_swap(npc_deadline_patched, npc_deadline_original);
    if (npc_deadline_restored) {
        npc_deadline_installed = 0;
    }
    return npc_deadline_restored;
}
/* The stub's unwind entry (x4/unwind.h), in the ticker's frame: after the cmp and its jne, the flags and
 * rax..r11 pushed, then 0x80. */
static int npc_deadline_unwind(const unsigned char *stub) {
    static const unwind_op_t ops[9] = {
            UNWIND_ALLOC(15, 8),     UNWIND_PUSH(16, UW_RAX), UNWIND_PUSH(17, UW_RCX),
            UNWIND_PUSH(18, UW_RDX), UNWIND_PUSH(20, UW_R8),  UNWIND_PUSH(22, UW_R9),
            UNWIND_PUSH(24, UW_R10), UNWIND_PUSH(26, UW_R11), UNWIND_ALLOC(33, 0x80)};
    return unwind_stub_add("npc_deadline", stub, 320, NPC_DEADLINE_WORD + 5u, ops, 9) != NULL;
}
/* observers 1: the experiment with its readiness and finish observers; 0: speech time alone. */
static int npc_deadline_patch(int observers) {
    const unsigned char expected[16] = {0x84, 0xcb, 0, 0, 0,    0x41, 0x83, 0xba,
                                        0x28, 1,    0, 0, 0x0b, 0x0f, 0x84, 0xde};
    unsigned char original[1555];
    memcpy(original, X4P(X4_RVA_ENTITY_SPEAK_DATA_TICK_HEAD), sizeof(original));
    if (npc_ready_installed) {
        if (*(unsigned __int128 *)(X4P(NPC_READY_WORD)) != npc_ready_patched) {
            return 0;
        }
        memcpy(original + NPC_READY_WORD - 0x563d30, &npc_ready_original, 16);
    } else if (observers) {
        return 0;
    }
    if ((observers && !npc_finish_installed) || !IsProcessorFeaturePresent(PF_COMPARE_EXCHANGE128) ||
        !hash_ok(original, 1555, "8567c0d7897abe3c839a6485e88f7330b1061d635d422a50ce9d8fce0c0ee576") ||
        memcmp(X4P(NPC_DEADLINE_WORD), expected, 16)) {
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + 1344) - (intptr_t)(X4P(0x563e8a));
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    if (!thunk_slot_ready(1344)) {
        return 0;
    }
    if (!npc_deadline_unwind(thunk + 1344)) {
        return 0;
    }
    memcpy(&npc_deadline_original, X4P(NPC_DEADLINE_WORD), 16);
    npc_deadline_patched = npc_deadline_original;
    unsigned char *patch = (unsigned char *)&npc_deadline_patched;
    patch[5] = 0xe9;
    int32_t rel = (int32_t)distance;
    memcpy(patch + 6, &rel, 4);
    memset(patch + 10, 0x90, 3);
    if (!npc_deadline_swap(npc_deadline_original, npc_deadline_patched)) {
        return 0;
    }
    npc_deadline_installed = 1;
    return 1;
}
static int npc_deadline_install(void) {
    return npc_deadline_patch(1);
}
