/* Texture find: X4's search for a UI texture by name starts where it found that name last.
 * Every UI element asks for its texture by path in every UI update, and X4 walks its texture table from the
 * start each time: about 0.6 ms of the simulation thread's step with no menu open.
 * Two small stubs remember the place per hash; anything unexpected falls back to X4's own search.
 * Turn on: native_gate_texture_find (on in every session; Windows gate; this client's speed only).
 * Limits: a changed site is counted (failures) and nothing stops; the stub pages stay after the restore.
 * History: docs/native/history/texture_find.md */

/* Entry points (callers in core/gate.c; the Lua surface is presentation/render/lua/texture_find_lua.h).
 *   txf_arm()                          gate.texture_find: at arming (UI thread)
 *   txf_check()                        every gate tick: a changed site is counted
 *   txf_restore()                      at the stop
 *   txf_overlaps(), txf_unpatch_copy() other modules' pin checks: X4's own bytes under our sites
 *   txf_status(out, capacity)          gate.texture_find_status: the TEXTURE_FIND row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_texture_find   default on (Windows gate) */

/* ---- X4 code relied on ---- */

#define TXF_FN 0xfef2f0u /* the search */
#define TXF_LOOK 0xfef4c7u /* mov ebp,[r15+0x104350] (7 bytes) */
#define TXF_LOOP 0xfef4d0u /* the search from the start */
#define TXF_HIT 0xfef522u /* an entry with the hash: rcx the entry, ebx its place */
#define TXF_NOTE 0xfef558u /* the names agree: cmp ebx,0xffffff (6 bytes); je */
#define TXF_NONE 0xfef4f5u
#define TXF_FOUND 0xfef560u
#define TXF_PLACES 4096u /* power of two */
#define TXF_PAGE 0x1000u
#define TXF_PAGES 8u /* the stubs; then the places, the counters and the ways back */
/* The code relied on, the same bytes in both X4 builds: the look to the end of the loop, the hit's start,
 * the names' disagreement and the note. */
static const unsigned char txf_code_look[46] = {
        0x41, 0x8b, 0xaf, 0x50, 0x43, 0x10, 0x00, 0x90, 0x90, 0x41, 0x8b, 0xdd, 0x85, 0xed, 0x74, 0x1e,
        0x49, 0x8b, 0x97, 0x20, 0x42, 0x10, 0x00, 0x66, 0x90, 0x8b, 0xc3, 0x48, 0x6b, 0xc8, 0x58, 0x48,
        0x03, 0xca, 0x48, 0x39, 0x79, 0x10, 0x74, 0x33, 0xff, 0xc3, 0x3b, 0xdd, 0x72, 0xeb};
static const unsigned char txf_code_hit[7] = {0x48, 0x83, 0xc1, 0x28, 0x48, 0x8b, 0xd6};
static const unsigned char txf_code_note[16] = {0x48, 0xff, 0xc7, 0xe9, 0x78, 0xff, 0xff, 0xff,
                                                0x81, 0xfb, 0xff, 0xff, 0xff, 0x00, 0x74, 0x95};
static const unsigned char txf_look_head[7] = {0x41, 0x8b, 0xaf, 0x50, 0x43, 0x10, 0x00};
static const unsigned char txf_note_head[6] = {0x81, 0xfb, 0xff, 0xff, 0xff, 0x00};

/* ---- State ---- */

/* The places, the counters and the ways back, on our page after the stubs (the stubs write places and
 * counts). */
typedef struct {
    uint32_t place[TXF_PLACES];
    volatile uint64_t hits, misses;
    void *hit, *loop, *none, *found;
} txf_data;
/* The patch: the UI thread at arming, the main thread at the check and the stop. */
static unsigned char *txf_page;
static txf_data *txf_live;
static unsigned char txf_patched[2][7];
static volatile LONG txf_any;
static int txf_installed, txf_restored, txf_intact;
static unsigned txf_busy;
static uint64_t txf_failures;
static const char *txf_stage = "idle";
static const struct {
    unsigned rva, size;
    const unsigned char *head;
} txf_sites[2] = {{TXF_LOOK, 7, txf_look_head}, {TXF_NOTE, 6, txf_note_head}};

/* ---- Other modules' pins: the original bytes ---- */

static int txf_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&txf_any || !image || !source || !bytes) {
        return 0;
    }
    const unsigned char *p = source;
    for (unsigned i = 0; i < 2; i++) {
        const unsigned char *at = X4P(txf_sites[i].rva);
        if (p < at + txf_sites[i].size && p + bytes > at) {
            return 1;
        }
    }
    return 0;
}
static void txf_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!txf_overlaps(source, bytes)) {
        return;
    }
    const unsigned char *p = source;
    for (unsigned i = 0; i < 2; i++) {
        const unsigned char *at = X4P(txf_sites[i].rva);
        const size_t size = txf_sites[i].size;
        if (!(p < at + size && p + bytes > at)) {
            continue;
        }
        const size_t lo = at < p ? (size_t)(p - at) : 0,
                     hi = at + size > p + bytes ? (size_t)(p + bytes - at) : size;
        unsigned char *c = (unsigned char *)copy + (at + lo - p);
        if (!memcmp(c, txf_patched[i] + lo, hi - lo)) {
            memcpy(c, txf_sites[i].head + lo, hi - lo);
        }
    }
}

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

/* ---- Arm, check, restore ---- */

static int txf_arm(void) {
    if (txf_installed) {
        return 1;
    }
    if (!stats.active || !image || GetCurrentThreadId() != ui_thread) {
        txf_stage = "state";
        return 0;
    }
    if (memcmp(X4P(TXF_LOOK), txf_code_look, sizeof(txf_code_look)) ||
        memcmp(X4P(TXF_HIT), txf_code_hit, sizeof(txf_code_hit)) ||
        memcmp(X4P(TXF_NOTE) - 8, txf_code_note, sizeof(txf_code_note)) ||
        X4P(TXF_LOOP) != X4P(TXF_LOOK) + 9 || X4P(TXF_NONE) != X4P(TXF_LOOK) + 46 ||
        X4P(TXF_HIT) != X4P(TXF_LOOK) + 91 || X4P(TXF_FOUND) != X4P(TXF_NOTE) + 8) {
        pin_failed_rva = TXF_FN;
        txf_stage = "pins";
        return 0;
    }
    DWORD old;
    if (!txf_page && !(txf_page = txf_alloc())) {
        txf_stage = "page";
        return 0;
    }
    _Static_assert(sizeof(txf_data) <= (TXF_PAGES - 1u) * TXF_PAGE, "the texture places fit their pages");
    txf_live = (txf_data *)(txf_page + TXF_PAGE);
    memset(txf_live->place, 0xff, sizeof(txf_live->place)); /* no place: above any count */
    txf_live->hits = txf_live->misses = 0;
    txf_live->hit = X4P(TXF_HIT);
    txf_live->loop = X4P(TXF_LOOP);
    txf_live->none = X4P(TXF_NONE);
    txf_live->found = X4P(TXF_FOUND);
    if (!VirtualProtect(txf_page, TXF_PAGE, PAGE_READWRITE, &old)) {
        txf_stage = "page";
        return 0;
    }
    memset(txf_page, 0xcc, 0x100);
    txf_write_stubs(txf_page, txf_page + 0x80);
    if (!VirtualProtect(txf_page, TXF_PAGE, PAGE_EXECUTE_READ, &old)) {
        txf_stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), txf_page, 0x100);
    for (unsigned i = 0; i < 2; i++) {
        memset(txf_patched[i], 0x90, 7);
        txf_patched[i][0] = 0xe9;
        const int32_t d = (int32_t)((intptr_t)(txf_page + 0x80u * i) - (intptr_t)(X4P(txf_sites[i].rva) + 5));
        memcpy(txf_patched[i] + 1, &d, 4);
    }
    txf_failures = 0;
    txf_restored = 0;
    InterlockedExchange(&txf_any, 1);
    /* the note first: a look without places misses, which is X4's search */
    if (!txf_switch(1, txf_note_head, txf_patched[1]) || !txf_switch(0, txf_look_head, txf_patched[0])) {
        const int back =
                !memcmp(X4P(TXF_NOTE), txf_note_head, 6) || txf_switch(1, txf_patched[1], txf_note_head);
        if (back) {
            InterlockedExchange(&txf_any, 0);
        }
        txf_stage = "busy";
        return 0;
    }
    txf_installed = txf_intact = 1;
    txf_stage = "armed";
    return 1;
}
static void txf_check(void) {
    if (!txf_installed || !txf_intact) {
        return;
    }
    for (unsigned i = 0; i < 2; i++) {
        if (memcmp(X4P(txf_sites[i].rva), txf_patched[i], txf_sites[i].size)) {
            txf_intact = 0;
            txf_stage = "site_changed";
            ++txf_failures;
            return;
        }
    }
}
/* The stop: X4's code back; the pages stay (a thread may be in a stub). */
static void txf_restore(void) {
    if (!txf_installed) {
        return;
    }
    int clean = 1;
    for (unsigned i = 0; i < 2; i++) {
        if (!memcmp(X4P(txf_sites[i].rva), txf_sites[i].head, txf_sites[i].size)) {
            continue;
        }
        if (!txf_switch(i, txf_patched[i], txf_sites[i].head)) {
            clean = 0;
        }
    }
    if (!clean) {
        txf_stage = "restore_foreign";
        txf_intact = 0;
        return;
    }
    InterlockedExchange(&txf_any, 0);
    txf_installed = 0;
    txf_restored = 1;
    txf_stage = "restored";
}

/* ---- Status ---- */

static int txf_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", txf_installed);
    status_int(&row, "intact", txf_intact);
    status_text(&row, "stage", txf_stage);
    status_u64(&row, "hits", txf_live ? (unsigned long long)txf_live->hits : 0ull);
    status_u64(&row, "misses", txf_live ? (unsigned long long)txf_live->misses : 0ull);
    status_u64(&row, "failures", txf_failures);
    status_uint(&row, "busy", txf_busy);
    status_int(&row, "restored", txf_restored);
    return status_end(&row);
}
