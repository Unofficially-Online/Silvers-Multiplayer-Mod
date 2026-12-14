/* Pick order, kept C part (included by pick_order.h in the C build and by rust.h in the Rust build): the
 * entry the stubs call (its site from the return address), the stubs written as machine code on a near
 * page, their unwind entries, the site states, pins, the page search and the restore. They call the Rust
 * po_pick by its C name. RESHAPE CORE-REQUESTS: pick_order. */

static uint64_t po_entry(unsigned char *map, uint64_t back, uint32_t target, void *state) {
    uintptr_t base = (uintptr_t)image;
    return po_pick(target,
                   back >= base + 5 && back < X4B(base, X4_RVA_IMAGE_END) ? (uint32_t)(X4RB(base, back) - 5)
                                                                          : 0,
                   map, state);
}

/* ---- Stubs and install ---- */

/* Entered by jmp from the function's first byte: return address on the stack, map in rcx, state in r9. */
static void po_write_stub(unsigned char *p, unsigned target) {
    static const unsigned char save[] = {
            0x41, 0x51, 0x41, 0x52, 0x41, 0x53,                         /* push r9, r10, r11 */
            0x48, 0x81, 0xec, 0x80, 0,    0,    0,                             /* sub rsp,0x80 */
            0x0f, 0x11, 0x44, 0x24, 0x20, 0x0f, 0x11, 0x4c,
            0x24, 0x30,     /* movups [rsp+0x20],xmm0; [rsp+0x30],xmm1 */
            0x0f, 0x11, 0x54, 0x24, 0x40, 0x0f, 0x11, 0x5c,
            0x24, 0x50,     /* xmm2, xmm3 */
            0x0f, 0x11, 0x64, 0x24, 0x60, 0x0f, 0x11, 0x6c,
            0x24, 0x70,     /* xmm4, xmm5 */
            0x48, 0x8b, 0x94, 0x24, 0x98, 0,    0,    0, /* mov rdx,[rsp+0x98]: the return address */
    };
    static const unsigned char load[] = {
            0x48, 0x81, 0xc4, 0x80, 0,    0,    0,
            0x41, 0x5b, 0x41, 0x5a, 0x41, 0x59, 0xc3, /* add rsp,0x80; pop r11, r10, r9; ret */
    };
    static const unsigned char restore[] = {
            0x0f, 0x10, 0x44, 0x24, 0x20, 0x0f, 0x10, 0x4c, 0x24, 0x30, 0x0f, 0x10, 0x54, 0x24, 0x40,
            0x0f, 0x10, 0x5c, 0x24, 0x50, 0x0f, 0x10, 0x64, 0x24, 0x60, 0x0f, 0x10, 0x6c, 0x24, 0x70,
    };
    unsigned n = 0;
    int32_t d;
    void *entry = (void *)po_entry;
    memset(p, 0xcc, PO_STUB);
    memcpy(p, save, sizeof(save));
    n = sizeof(save);
    p[n++] = 0x41;
    p[n++] = 0xb8;
    p[n++] = (unsigned char)target;
    p[n++] = 0;
    p[n++] = 0;
    p[n++] = 0; /* mov r8d,target */
    p[n++] = 0xff;
    p[n++] = 0x15;
    d = (int32_t)(0x78 - (n + 4));
    memcpy(p + n, &d, 4);
    n += 4; /* call [rip] -> +0x78 */
    memcpy(p + n, restore, sizeof(restore));
    n += sizeof(restore);
    memcpy(p + n, load, sizeof(load));
    n += sizeof(load);
    memcpy(p + 0x78, &entry, 8);
}
/* The stubs' unwind entries (x4/unwind.h): entered at their function's first byte (its caller's return
 * address on top), push r9, r10, r11; sub rsp,0x80. */
static int po_unwind(void) {
    static const unwind_op_t ops[4] = {UNWIND_PUSH(2, UW_R9), UNWIND_PUSH(4, UW_R10), UNWIND_PUSH(6, UW_R11),
                                       UNWIND_ALLOC(13, 0x80)};
    for (unsigned i = 0; i < PO_TARGETS; i++) {
        if (!unwind_stub_add("pick_order", po_page + PO_STUB * i, PO_STUB, po_targets[i].rva, ops, 4)) {
            return 0;
        }
    }
    return 1;
}
static int32_t po_rel(unsigned i) {
    return (int32_t)((intptr_t)(po_page + PO_STUB * i) - (intptr_t)(X4P(po_targets[i].rva) + 5));
}
/* 0 original, 1 ours, -1 anything else. */
static int po_state_of(unsigned i) {
    unsigned char now[5];
    if (!read_local(X4P(po_targets[i].rva), now, 5)) {
        return -1;
    }
    if (!memcmp(now, po_targets[i].orig, 5)) {
        return 0;
    }
    if (po_page && now[0] == 0xe9) {
        int32_t d;
        memcpy(&d, now + 1, 4);
        if (d == po_rel(i)) {
            return 1;
        }
    }
    return -1;
}
static int po_pins(void) {
    for (unsigned i = 0; i < PO_TARGETS; i++) {
        unsigned char copy[0x200];
        unsigned size = po_targets[i].end - po_targets[i].rva;
        if (po_state_of(i) < 0 || size > sizeof(copy) || !read_local(X4P(po_targets[i].rva), copy, size)) {
            return 0;
        }
        memcpy(copy, po_targets[i].orig, 5);
        if (!hash_ok(copy, size, po_targets[i].sha)) {
            return 0;
        }
    }
    return 1;
}
/* A page within rel32 reach of every target, searched outward from a point between them. */
static unsigned char *po_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(0x700000u)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int ok = 1;
            for (unsigned i = 0; i < PO_TARGETS && ok; i++) {
                intptr_t d = (intptr_t)p - (intptr_t)(X4P(po_targets[i].rva) + 5);
                ok = d > INT32_MIN + 0x1000 && d < INT32_MAX - 0x1000;
            }
            if (ok) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static void po_restore(void) {
    if (!po_installed) {
        return;
    }
    for (unsigned i = 0; i < PO_TARGETS; i++) {
        if (!((po_done >> i) & 1u) || po_state_of(i) != 1) {
            continue;
        }
        unsigned char now[5];
        memcpy(now, X4P(po_targets[i].rva), 5);
        if (view_cas_bytes(po_targets[i].rva, now, po_targets[i].orig, 5)) {
            po_done &= ~(1u << i);
        }
    }
    if (!po_done) {
        po_installed = 0;
        po_restored = 1;
        po_mode = PO_OFF;
    }
}
