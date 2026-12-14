/* Join sref, kept C part: X4's four calls, their pins, the hook X4 calls through thunk slot
 * JOIN_SREF_THUNK and the redirect (install, restore). Included by session/join/join_sref.h at this
 * spot, and at the end of join_sref/rust.h. */

/* write a rotation, write a position, read a rotation, read a position: the call and what it calls */
static const uint32_t join_sref_site[4] = {0xcbee23u, 0xcbede9u, 0xcc08b0u, 0xcc089fu};
static const uint32_t join_sref_entry[4] = {0x136bc0u, 0x1369c0u, 0x49cbb0u, 0x492ce0u};
static int32_t join_sref_original[4], join_sref_patched[4];
static unsigned char join_sref_taken[4];
static void *join_sref_call(unsigned i, void *a, void *b, void *c) {
    return join_sref_test[i] ? join_sref_test[i](a, b, c)
                             : ((join_sref_fn)(void *)(X4P(join_sref_entry[i])))(a, b, c);
}

/* ---- The hook ---- */

/* Which of the four calls by its return address: the writers note, the readers take. */
static __attribute__((noinline)) void *join_sref_hook(void *a, void *b, void *c) {
    const uintptr_t ret = (uintptr_t)__builtin_return_address(0);
    unsigned i = 0;
    while (i < 4u && ret != (uintptr_t)X4P(join_sref_site[i]) + 5u) {
        ++i;
    }
    if (i >= 4u) {
        return NULL; /* no other call reaches the slot */
    }
    if (i < 2u) {
        join_sref_note(i ? JOIN_SREF_POS : JOIN_SREF_ROT, a);
        return join_sref_call(i, a, b, c);
    }
    void *result = join_sref_call(i, a, b, c);
    if (join_sref_reading) {
        join_sref_take(i == 2u ? JOIN_SREF_ROT : JOIN_SREF_POS, a);
    }
    return result;
}

/* ---- Install and restore ---- */

#ifndef JOIN_OWN_PLATFORM
static const char *const join_sref_pin[4] = {
        "43ffddd58f49658d4cec1ce59d69de57e15bc0c3016200be6040922a13246c58", /* 0x136bc0, 0x1da: a rotation's attributes written */
        "e7c6a711dee60b0087ab3c1964e0e828fc81f1e99322ded62e9c865f58b5cd58", /* 0x1369c0, 0xd2: a position's attributes written */
        "d47d33dc9251df096f60846c4ec43f75e1718d3233b1335d3c37f893efec251b", /* 0x49cbb0, 0x22b: a rotation read */
        "38d5ffd77229abb224c2ffaa0843c05af5426361e150787082f10a2dab647a9b"}; /* 0x492ce0, 0x74: a position read */
static const uint32_t join_sref_pin_size[4] = {0x1dau, 0xd2u, 0x22bu, 0x74u};
/* Take the writers' calls (side 0) or the readers' (side 1); 1: both taken. */
static int join_sref_install(unsigned side) {
    if (!thunk || !thunk_slot_ready(JOIN_SREF_THUNK)) {
        return 0;
    }
    for (unsigned i = 2u * side; i < 2u * side + 2u; i++) {
        if (!hash_ok(X4P(join_sref_entry[i]), join_sref_pin_size[i], join_sref_pin[i])) {
            return 0;
        }
        if (!join_precise_take(&join_sref_site[i], 1u, join_sref_entry[i], JOIN_SREF_THUNK,
                               &join_sref_original[i], &join_sref_patched[i], &join_sref_taken[i], 0)) {
            join_precise_give(&join_sref_site[2u * side], 2u, &join_sref_original[2u * side],
                              &join_sref_patched[2u * side], &join_sref_taken[2u * side]);
            return 0;
        }
    }
    return 1;
}
static void join_sref_restore(void) {
    join_precise_give(join_sref_site, 4u, join_sref_original, join_sref_patched, join_sref_taken);
}
#else
static int join_sref_install(unsigned side) {
    (void)side;
    return 0;
}   /* the Linux gate: its own entries (not yet) */
static void join_sref_restore(void) {
}
#endif
