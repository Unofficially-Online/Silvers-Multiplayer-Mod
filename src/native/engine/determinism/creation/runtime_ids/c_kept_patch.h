/* Runtime IDs, part: the Remove entry's patch (an 8-byte compare-and-swap of X4's entry word under
 * VirtualProtect). It stays C while the core has no entry-jump site kind (CORE-REQUESTS.md "runtime_ids");
 * with the module in Rust the generated rust.h includes this file and Rust calls rid_swap and rid_install
 * by C name. The clang-format-off line is read by tools/dev/x4_build_table.py. */

static int rid_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(RID_REMOVE_ENTRY), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(RID_REMOVE_ENTRY)),
                                                             (LONG64)value, (LONG64)expected);
    // clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
    VirtualProtect(X4P(RID_REMOVE_ENTRY),8,old,&ignored);FlushInstructionCache(GetCurrentProcess(),X4P(RID_REMOVE_ENTRY),8);return actual==expected;
}
static int rid_install(void) {
    static const unsigned char native[8]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c};
    if(!thunk || !thunk_slot_ready(RID_REMOVE_THUNK)) {rid_stage="thunk";return 0;}
    // clang-format on
    if (!hash_ok(X4P(RID_REMOVE_ENTRY), 414,
                 "2ace935f514d696f4be0acbcb538baa81c82ebd95c2839d0f3906a73b340a921")) {
        rid_stage = "pins";
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + RID_REMOVE_THUNK + 32) - (intptr_t)(X4P(RID_REMOVE_ENTRY) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        rid_stage = "distance";
        return 0;
    }
    memcpy(&rid_original_word, X4P(RID_REMOVE_ENTRY), 8);
    if (memcmp(&rid_original_word, native, 8)) {
        rid_stage = "entry";
        return 0;
    }
    rid_patched_word = rid_original_word;
    unsigned char *patch = (unsigned char *)&rid_patched_word;
    patch[0] = 0xe9;
    int32_t rel = (int32_t)distance;
    memcpy(patch + 1, &rel, 4);
    if (!rid_swap(rid_original_word, rid_patched_word)) {
        rid_stage = "swap";
        return 0;
    }
    rid_installed = 1;
    return 1;
}
