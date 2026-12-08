/* Gravidar shadow, part: the stub page near the image and X4's three sites (lookup call, create path,
 * lookup entry). */

/* The stub page: the lookup's jump, the create path's call (its frame described for the unwinder). */
static void gshadow_code(unsigned char *out) {
    memset(out, 0xcc, GSHADOW_CODE);
    static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
    void *read = (void *)gshadow_lookup, *replacing = (void *)gshadow_replacing;
    memcpy(out + GSHADOW_READ_STUB, jump, 6);
    memcpy(out + GSHADOW_READ_STUB + 6, &read, 8);
    /* sub rsp,0x28; mov rcx,[rsi+0x28]; mov rdx,r13; mov r8,r14; mov rax,imm64 */
    static const unsigned char head[16] = {0x48, 0x83, 0xec, 0x28, 0x48, 0x8b, 0x4e, 0x28,
                                           0x4c, 0x89, 0xea, 0x4d, 0x89, 0xf0, 0x48, 0xb8};
    /* call rax; add rsp,0x28; mov dword [rsp+0x28],0x10 (the displaced instruction, in the maker's frame);
     * ret */
    static const unsigned char tail[15] = {0xff, 0xd0, 0x48, 0x83, 0xc4, 0x28, 0xc7, 0x44,
                                           0x24, 0x28, 0x10, 0,    0,    0,    0xc3};
    unsigned char *c = out + GSHADOW_CREATE_STUB;
    memcpy(c, head, 16);
    memcpy(c + 16, &replacing, 8);
    memcpy(c + 24, tail, 15);
    void *entry = (void *)gshadow_entry_hook, *back = X4P(GSHADOW_LOOKUP) + 5;
    memcpy(out + GSHADOW_ENTRY_STUB, jump, 6);
    memcpy(out + GSHADOW_ENTRY_STUB + 6, &entry, 8);
    memcpy(out + GSHADOW_TRAMPOLINE, gshadow_entry_head, 5);
    memcpy(out + GSHADOW_TRAMPOLINE + 5, jump, 6);
    memcpy(out + GSHADOW_TRAMPOLINE + 11, &back, 8);
}
_Static_assert(GSHADOW_CREATE_STUB + 16 + 8 + 15 == GSHADOW_CREATE_STUB + GSHADOW_CREATE_STUB_SIZE &&
                       GSHADOW_CREATE_STUB + GSHADOW_CREATE_STUB_SIZE <= GSHADOW_ENTRY_STUB &&
                       GSHADOW_ENTRY_STUB + 14 <= GSHADOW_TRAMPOLINE &&
                       GSHADOW_TRAMPOLINE + 19 <= GSHADOW_CODE,
               "gshadow stub layout");
static int gshadow_page_ok(void) {
    unsigned char want[GSHADOW_CODE];
    if (!gshadow_page) {
        return 0;
    }
    gshadow_code(want);
    return !memcmp(gshadow_page, want, GSHADOW_CODE);
}
static int gshadow_reach(const unsigned char *page) {
    const intptr_t a = (intptr_t)page - (intptr_t)(X4P(GSHADOW_READ_SITE) + 5),
                   b = (intptr_t)page - (intptr_t)(X4P(GSHADOW_CREATE_SITE) + 5),
                   c = (intptr_t)page - (intptr_t)(X4P(GSHADOW_LOOKUP) + 5);
    return a > INT32_MIN + 0x2000 && a < INT32_MAX - 0x2000 && b > INT32_MIN + 0x2000 &&
           b < INT32_MAX - 0x2000 && c > INT32_MIN + 0x2000 && c < INT32_MAX - 0x2000;
}
static unsigned char *gshadow_alloc_near(void) {
    const uintptr_t at = (uintptr_t)(X4P(GSHADOW_READ_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), GSHADOW_PAGE,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            if (gshadow_reach(p)) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int gshadow_write_page(void) {
    DWORD old, ignored;
    if (!VirtualProtect(gshadow_page, GSHADOW_PAGE, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(gshadow_page, 0xcc, GSHADOW_PAGE);
    gshadow_code(gshadow_page);
    if (!VirtualProtect(gshadow_page, GSHADOW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), gshadow_page, GSHADOW_PAGE);
    return 1;
}
static int gshadow_unwind_added;
static int gshadow_unwind(void) {
    if (gshadow_unwind_added) {
        return 1;
    }
    static const unwind_op_t ops[] = {UNWIND_ALLOC(4, 0x28)};
    if (!unwind_stub_add("gravidar_shadow create", gshadow_page + GSHADOW_CREATE_STUB,
                         GSHADOW_CREATE_STUB_SIZE, 0, ops, 1)) {
        return 0;
    }
    gshadow_unwind_added = 1;
    return 1;
}
static void gshadow_read_bytes(int ours, unsigned char out[4]) {
    const int32_t d = ours ? (int32_t)((intptr_t)(gshadow_page + GSHADOW_READ_STUB) -
                                       (intptr_t)(X4P(GSHADOW_READ_SITE) + 5))
                           : X4D(GSHADOW_LOOKUP, GSHADOW_READ_SITE + 5);
    memcpy(out, &d, 4);
}
static void gshadow_create_bytes(int ours, unsigned char out[8]) {
    if (!ours) {
        memcpy(out, gshadow_create_original, 8);
        return;
    }
    const int32_t d = (int32_t)((intptr_t)(gshadow_page + GSHADOW_CREATE_STUB) -
                                (intptr_t)(X4P(GSHADOW_CREATE_SITE) + 5));
    out[0] = 0xe8;
    memcpy(out + 1, &d, 4);
    out[5] = 0x0f;
    out[6] = 0x1f;
    out[7] = 0x00; /* call; nop dword [rax] */
}
static void gshadow_entry_bytes(int ours, unsigned char out[5]) {
    if (!ours) {
        memcpy(out, gshadow_entry_head, 5);
        return;
    }
    const int32_t d =
            (int32_t)((intptr_t)(gshadow_page + GSHADOW_ENTRY_STUB) - (intptr_t)(X4P(GSHADOW_LOOKUP) + 5));
    out[0] = 0xe9;
    memcpy(out + 1, &d, 4); /* jmp */
}
/* 0: X4's bytes at the three sites; 1: ours at all three; -1: anything else. */
static int gshadow_sites_state(void) {
    unsigned char r[5], c[8], e[5], want_r[4], want_c[8], want_e[5];
    memcpy(r, X4P(GSHADOW_READ_SITE), 5);
    memcpy(c, X4P(GSHADOW_CREATE_SITE), 8);
    memcpy(e, X4P(GSHADOW_LOOKUP), 5);
    if (r[0] != 0xe8) {
        return -1;
    }
    gshadow_read_bytes(0, want_r);
    gshadow_create_bytes(0, want_c);
    gshadow_entry_bytes(0, want_e);
    if (!memcmp(r + 1, want_r, 4) && !memcmp(c, want_c, 8) && !memcmp(e, want_e, 5)) {
        return 0;
    }
    if (!gshadow_page || !gshadow_reach(gshadow_page)) {
        return -1;
    }
    gshadow_read_bytes(1, want_r);
    gshadow_create_bytes(1, want_c);
    gshadow_entry_bytes(1, want_e);
    return !memcmp(r + 1, want_r, 4) && !memcmp(c, want_c, 8) && !memcmp(e, want_e, 5) ? 1 : -1;
}
/* hash_ok and read_local see X4's bytes at the sites (the refresh's and the maker's pins hold them). */
static int gshadow_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&gshadow_patched || !source || !bytes) {
        return 0;
    }
    const unsigned char *s = source;
    return (gshadow_read_at + 1 < s + bytes && gshadow_read_at + 5 > s) ||
           (gshadow_create_at < s + bytes && gshadow_create_at + 8 > s) ||
           (gshadow_entry_at < s + bytes && gshadow_entry_at + 5 > s);
}
static void gshadow_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!gshadow_overlaps(source, bytes)) {
        return;
    }
    unsigned char r[4], c[8], e[5];
    gshadow_read_bytes(0, r);
    gshadow_create_bytes(0, c);
    gshadow_entry_bytes(0, e);
    const unsigned char *s = source;
    for (unsigned j = 0; j < 4; j++) {
        const unsigned char *p = gshadow_read_at + 1 + j;
        if (p >= s && p < s + bytes) {
            ((unsigned char *)copy)[p - s] = r[j];
        }
    }
    for (unsigned j = 0; j < 8; j++) {
        const unsigned char *p = gshadow_create_at + j;
        if (p >= s && p < s + bytes) {
            ((unsigned char *)copy)[p - s] = c[j];
        }
    }
    for (unsigned j = 0; j < 5; j++) {
        const unsigned char *p = gshadow_entry_at + j;
        if (p >= s && p < s + bytes) {
            ((unsigned char *)copy)[p - s] = e[j];
        }
    }
}
/* The code the copies stand on: the refresh (its lookup, slot 2 call, unit lock and reads), its contacts
 * copy, the lookup, the maker, the list apply's flag writer, and the scan with its list apply (gwide_pinned).
 * Run, PublishResults and slot 7 are pinned by gravidar_install. */
static int gshadow_pinned(void) {
    return hash_ok(X4P(0xeaf660), 3671, "36298ef739653940d9d234e26cd1250fac0fc0a700b5c85ca955ba685a3ba54b") &&
           hash_ok(X4P(0x10ac970), 391, "ffcdf95f78eb05d0a4930ededcb31daa737ea807ca02d4cc57026c16a1f94f45") &&
           hash_ok(X4P(0x10b2dc0), 181, "43ced4fa9f55c0b96d47b6f3252a10fe3fcf3c7d6b9d95042f242ff9d9671840") &&
           hash_ok(X4P(0x10b2aa0), 555, "3a4635c46f9ca1a6aeb62d46cd02ceed6e7a9fa05b437e7cb80b3768928d3248") &&
           hash_ok(X4P(0x10abc70), 1093,
                   "500a4debc45a6fca1121f2ba69393931aa2e397f17955d278ecf0038da5b82d8") &&
           gwide_pinned();
}
/* The active unit's slot 2 (what the refresh calls on the stand-in): mov al,1; ret. */
static int gshadow_vtable_ok(void) {
    const unsigned char *slot2 = NULL;
    memcpy(&slot2, X4P(GSHADOW_ACTIVE_VT) + 0x10, 8);
    return slot2 == X4P(GSHADOW_ALWAYS_TRUE) && !memcmp(slot2, "\xb0\x01\xc3", 3);
}
/* In: the census entry, the refresh's call, the create path; out in the reverse order. */
static int gshadow_patch(int ours) {
    unsigned char r0[4], r1[4], c0[8], c1[8], e0[5], e1[5];
    gshadow_read_bytes(0, r0);
    gshadow_read_bytes(1, r1);
    gshadow_create_bytes(0, c0);
    gshadow_create_bytes(1, c1);
    gshadow_entry_bytes(0, e0);
    gshadow_entry_bytes(1, e1);
    if (ours) {
        if (!view_cas_bytes(GSHADOW_LOOKUP, e0, e1, 5)) {
            return 0;
        }
        if (!view_cas_bytes(GSHADOW_READ_SITE + 1, r0, r1, 4)) {
            view_cas_bytes(GSHADOW_LOOKUP, e1, e0, 5);
            return 0;
        }
        if (!view_cas_bytes(GSHADOW_CREATE_SITE, c0, c1, 8)) {
            view_cas_bytes(GSHADOW_READ_SITE + 1, r1, r0, 4);
            view_cas_bytes(GSHADOW_LOOKUP, e1, e0, 5);
            return 0;
        }
        return 1;
    }
    return view_cas_bytes(GSHADOW_CREATE_SITE, c1, c0, 8) &&
           view_cas_bytes(GSHADOW_READ_SITE + 1, r1, r0, 4) && view_cas_bytes(GSHADOW_LOOKUP, e1, e0, 5);
}
