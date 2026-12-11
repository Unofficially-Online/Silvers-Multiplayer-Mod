/* Texture find, kept C part: the pins' byte compares (their bytes are in types.h), the stubs on our page
 * and the switch of a site with every other thread frozen. It stays C until the core offers a page whose
 * first 4 KiB are code and the rest data, and a plain VirtualProtect write of X4's code (RESHAPE
 * CORE-REQUESTS.md, lane render, texture_find); the C module includes it at this spot, the Rust module's
 * shell at its end. */

/* ---- Stubs ---- */

static unsigned char *txf_rel(unsigned char *p, const void *target) {
    const int32_t d = (int32_t)((intptr_t)target - (intptr_t)(p + 4));
    memcpy(p, &d, 4);
    return p + 4;
}
/* The look: rdi the hash, r15 the table's owner. The note: rdi the hash, ebx the place. */
static void txf_write_stubs(unsigned char *look, unsigned char *note) {
    unsigned char *p = look;
    memcpy(p, txf_look_head, 7);
    p += 7; /* ebp: the count */
    memcpy(p, "\x8b\xc7\x25\xff\x0f\x00\x00\x48\x8d\x0d", 10);
    p += 10;
    p = txf_rel(p, txf_live->place); /* eax=edi & 0xfff; rcx=place */
    memcpy(p, "\x8b\x1c\x81\x3b\xdd\x73\x21", 7);
    p += 7; /* ebx=place[eax]; not below the count: miss */
    memcpy(p, "\x49\x8b\x97\x20\x42\x10\x00\x48\x6b\xcb\x58\x48\x03\xca\x48\x39\x79\x10\x75\x0d", 20);
    p += 20; /* rcx=table+ebx*0x58; [rcx+0x10]!=rdi: miss */
    *p++ = 0x48;
    *p++ = 0xff;
    *p++ = 0x05;
    p = txf_rel(p, (const void *)&txf_live->hits); /* inc hits */
    *p++ = 0xff;
    *p++ = 0x25;
    p = txf_rel(p, &txf_live->hit);
    *p++ = 0x48;
    *p++ = 0xff;
    *p++ = 0x05;
    p = txf_rel(p, (const void *)&txf_live->misses); /* miss: inc misses */
    *p++ = 0xff;
    *p++ = 0x25;
    p = txf_rel(p, &txf_live->loop);
    p = note;
    memcpy(p, "\x8b\xc7\x25\xff\x0f\x00\x00\x48\x8d\x0d", 10);
    p += 10;
    p = txf_rel(p, txf_live->place);
    memcpy(p, "\x89\x1c\x81", 3);
    p += 3;
    memcpy(p, txf_note_head, 6);
    p += 6; /* place[eax]=ebx; X4's own compare */
    *p++ = 0x75;
    *p++ = 6;
    *p++ = 0xff;
    *p++ = 0x25;
    p = txf_rel(p, &txf_live->none);
    *p++ = 0xff;
    *p++ = 0x25;
    p = txf_rel(p, &txf_live->found);
}

/* ---- Near pages and the safe switch ---- */

/* Pages within reach of a rel32 jump from the search. */
static unsigned char *txf_alloc(void) {
    const uintptr_t base = (uintptr_t)(X4P(TXF_FN)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? base - distance : base + distance),
                                            TXF_PAGES * TXF_PAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            const intptr_t d = (intptr_t)p - (intptr_t)(X4P(TXF_FN));
            if (d > INT32_MIN + 0x20000 && d < INT32_MAX - 0x20000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
/* One site from `from` to `to`, with every other thread frozen and none inside the site. */
static int txf_switch(unsigned i, const unsigned char *from, const unsigned char *to) {
    const size_t size = txf_sites[i].size;
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        if (!pmath_freeze()) {
            return 0;
        }
        unsigned char *at = X4P(txf_sites[i].rva);
        int clear = 1;
        for (unsigned t = 0; t < pmath_frozen_count && clear; t++) {
            CONTEXT c;
            memset(&c, 0, sizeof(c));
            c.ContextFlags = CONTEXT_CONTROL;
            clear = GetThreadContext(pmath_frozen[t], &c) &&
                    !(c.Rip > (uintptr_t)at && c.Rip < (uintptr_t)at + size);
        }
        if (!clear) {
            pmath_thaw();
            ++txf_busy;
            Sleep(1);
            continue;
        }
        DWORD old, ignored;
        int ok = 0;
        if (!memcmp(at, from, size) && VirtualProtect(at, size, PAGE_EXECUTE_READWRITE, &old)) {
            memcpy(at, to, size);
            ok = VirtualProtect(at, size, old, &ignored) &&
                 FlushInstructionCache(GetCurrentProcess(), at, size);
        }
        pmath_thaw();
        return ok;
    }
    return 0;
}

/* X4's bytes where the module relies on them, and the search's layout: true when one differs. One text
 * for the C module's arm (inline there, as it always was) and the Rust arming's txf_pins_ok below. */
#define TXF_PINS_BAD()                                                            \
    (memcmp(X4P(TXF_LOOK), txf_code_look, sizeof(txf_code_look)) ||               \
     memcmp(X4P(TXF_HIT), txf_code_hit, sizeof(txf_code_hit)) ||                  \
     memcmp(X4P(TXF_NOTE) - 8, txf_code_note, sizeof(txf_code_note)) ||           \
     X4P(TXF_LOOP) != X4P(TXF_LOOK) + 9 || X4P(TXF_NONE) != X4P(TXF_LOOK) + 46 || \
     X4P(TXF_HIT) != X4P(TXF_LOOK) + 91 || X4P(TXF_FOUND) != X4P(TXF_NOTE) + 8)

/* Our page, its data (no places, no counts, the ways back) and the stubs; each failure (no page, no
 * protection change) runs the statements given, then returns 0. One text for the C module's arm and
 * txf_page_write below. */
#define TXF_PAGE_WRITE(...)                                                                                \
    DWORD old;                                                                                             \
    if (!txf_page && !(txf_page = txf_alloc())) {                                                          \
        __VA_ARGS__ return 0;                                                                              \
    }                                                                                                      \
    _Static_assert(sizeof(txf_data) <= (TXF_PAGES - 1u) * TXF_PAGE, "the texture places fit their pages"); \
    txf_live = (txf_data *)(txf_page + TXF_PAGE);                                                          \
    memset(txf_live->place, 0xff, sizeof(txf_live->place)); /* no place: above any count */                \
    txf_live->hits = txf_live->misses = 0;                                                                 \
    txf_live->hit = X4P(TXF_HIT);                                                                          \
    txf_live->loop = X4P(TXF_LOOP);                                                                        \
    txf_live->none = X4P(TXF_NONE);                                                                        \
    txf_live->found = X4P(TXF_FOUND);                                                                      \
    if (!VirtualProtect(txf_page, TXF_PAGE, PAGE_READWRITE, &old)) {                                       \
        __VA_ARGS__ return 0;                                                                              \
    }                                                                                                      \
    memset(txf_page, 0xcc, 0x100);                                                                         \
    txf_write_stubs(txf_page, txf_page + 0x80);                                                            \
    if (!VirtualProtect(txf_page, TXF_PAGE, PAGE_EXECUTE_READ, &old)) {                                    \
        __VA_ARGS__ return 0;                                                                              \
    }                                                                                                      \
    FlushInstructionCache(GetCurrentProcess(), txf_page, 0x100);

#ifdef X4_RUST_BRIDGE /* the Rust arming's two (their imports are in every bridge build); C: inline */

/* X4's bytes where the module relies on them, and the search's layout. */
static int txf_pins_ok(void) {
    return !TXF_PINS_BAD();
}

/* Our page, its data (no places, no counts, the ways back) and the stubs: 1 written, 0 not (no page). */
static int txf_page_write(void) {
    TXF_PAGE_WRITE()
    return 1;
}
#endif
