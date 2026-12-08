/* Company accounts: a player's own company keeps its ships' income, as player 1's does (factions mode).
 * X4 drops a ship's NPC account and pays the surplus to the owner only for its one player faction.
 * Here those owner tests also say yes for a player's own faction, and the money goes to that faction.
 * Turn on: native_gate_company_accounts (on by default; needs native_gate_faction_present).
 * Limits: Windows gate only. Coop changes nothing. A refused arming stops the session.
 * History: docs/native/history/company_accounts.md */

/* How it works.
 * X4 asks "is the owner the player faction" at three places: a container's owner update (A), its account's
 * hand-over (B) and the surplus hand-over after a sale (C). Each owner call is rewritten to call ours, which
 * answers X4's player faction when the owner is a player's own faction. The instruction after it that names
 * the player faction as the money's destination calls a stub that reads the owner instead. The answer
 * depends on the owner alone, so it is the same on every PC. */

/* Entry points (Lua methods in players/factions/lua/company_accounts_lua.h; other callers named).
 *   cacc_arm()                    gate.company_accounts(1): the probe, before the first tick
 *   cacc_restore()                 players/input/pilot_native.h: the restore at the session's end
 *   cacc_status(out, capacity)     gate.company_accounts_status(): the COMPANY_ACCOUNTS row
 *   cacc_owner(container)          called by X4: the owner calls at A and B, through the stub page
 *   cacc_owner_real(container)     called by X4: the owner call at C, through the stub page */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_company_accounts    on by default; needs native_gate_faction_present
 *   Stop reason: none of its own; the probe asserts on a refused arming, which stops the session.
 *   Status: cacc_status, one row: company = answers as a player's company, same = player 1's own;
 *   why = what refused arming or restore. */

/* ---- The three X4 places ---- */

/* A: the container's owner update. */
#define CACC_A 0x3f6464u
#define CACC_A_OWNER 0x3f646au
#define CACC_A_DEST 0x3f64a3u
/* B: the account's hand-over. */
#define CACC_B 0x412461u
#define CACC_B_OWNER 0x412464u
#define CACC_B_DEST 0x412474u
#define CACC_C 0x4123c9u       /* C: the surplus hand-over after a sale */
#define CACC_C_OWNER 0x4123cfu /* crosses a 16-byte block: written whole before the first tick (no CAS) */
#define CACC_C_DEST 0x4123d5u
/* Our stubs' offsets in the page. */
#define CACC_STUB_DEST_RDX 0x20u
#define CACC_STUB_DEST_RBX 0x40u
#define CACC_STUB_OWNER_REAL 0x60u
#define CACC_STUB_DEST_RCX 0x80u
static const unsigned char cacc_a_bytes[] = {
        0x48, 0x8b, 0x06, 0x48, 0x8b, 0xce, 0xff, 0x90, 0x20, 0x16, 0x00, 0x00, 0x48, 0x3b, 0x05,
        0x59, 0xe7, 0x4f, 0x03, 0x75, 0x36, 0x45, 0x33, 0xc0, 0x48, 0x8d, 0x94, 0x24, 0xb0, 0x00,
        0x00, 0x00, 0x48, 0x8b, 0xce, 0xe8, 0xb4, 0x20, 0x00, 0x00, 0x48, 0x8b, 0x94, 0x24, 0xb0,
        0x00, 0x00, 0x00, 0x48, 0x8b, 0xce, 0x48, 0x85, 0xd2, 0x74, 0x07, 0xe8, 0x3f, 0x24, 0x00,
        0x00, 0xeb, 0x0c, 0x48, 0x8b, 0x15, 0x26, 0xe7, 0x4f, 0x03, 0xe8, 0x51, 0x25, 0x00, 0x00};
static const unsigned char cacc_b_bytes[] = {0x48, 0x8b, 0x07, 0xff, 0x90, 0x20, 0x16, 0x00, 0x00, 0x48,
                                             0x3b, 0x05, 0x5f, 0x27, 0x4e, 0x03, 0x48, 0x8b, 0xcf, 0x48,
                                             0x0f, 0x44, 0x1d, 0x54, 0x27, 0x4e, 0x03, 0x48, 0x8b, 0xd3};
static const unsigned char cacc_c_bytes[] = {0x48, 0x8b, 0x17, 0x48, 0x8b, 0xcf, 0xff, 0x92,
                                             0x20, 0x16, 0x00, 0x00, 0x48, 0x8b, 0x0d, 0xf4,
                                             0x27, 0x4e, 0x03, 0x48, 0x3b, 0xc1, 0x75, 0x28};
static const unsigned char cacc_owner_call[6] = {0xff, 0x90, 0x20, 0x16, 0x00, 0x00};
static const unsigned char cacc_c_owner_call[6] = {0xff, 0x92, 0x20, 0x16, 0x00, 0x00};
static const unsigned char cacc_c_dest_bytes[7] = {0x48, 0x8b, 0x0d, 0xf4, 0x27, 0x4e, 0x03};
static const unsigned char cacc_a_dest_bytes[7] = {0x48, 0x8b, 0x15, 0x26, 0xe7, 0x4f, 0x03};
static const unsigned char cacc_b_dest_bytes[8] = {0x48, 0x0f, 0x44, 0x1d, 0x54, 0x27, 0x4e, 0x03};
/* the running build's bytes (x4/builds.h X4EXPECT; the macro names the array inside itself) */
#define cacc_c_dest_bytes ((const unsigned char *)X4EXPECT(CACC_C_DEST, cacc_c_dest_bytes, 7))
#define cacc_a_dest_bytes ((const unsigned char *)X4EXPECT(CACC_A_DEST, cacc_a_dest_bytes, 7))
#define cacc_b_dest_bytes ((const unsigned char *)X4EXPECT(CACC_B_DEST, cacc_b_dest_bytes, 8))

/* ---- State ---- */

/* Arming and install (UI thread): the stub page and the bytes written at the six sites. */
static int cacc_armed, cacc_installed;
static const char *cacc_why = "-";
static unsigned char *cacc_page;
static unsigned char cacc_a_owner_patched[6], cacc_a_dest_patched[7], cacc_b_owner_patched[6],
        cacc_b_dest_patched[8], cacc_c_owner_patched[6], cacc_c_dest_patched[7];
/* The money's destination after an owner call: the owner when it is a player's own faction, else X4's player
 * faction. Written by every owner call (any simulation thread), read by the stubs. */
static void *volatile cacc_dest;
static volatile LONG64 cacc_company, cacc_same, cacc_asked; /* interlocked counters */
/* tests replace these: the owner, X4's player faction cell, a faction's "is a player's own" */
static void *(*cacc_owner_test)(void *container);
static void *volatile *(*cacc_cell_test)(void);
static int (*cacc_pool_test)(const unsigned char *faction);

/* ---- Owner answers ---- */

/* A and B's owner calls: X4's owner, or X4's player faction of the moment when the owner is a player's. */
static __attribute__((noinline)) void *cacc_owner(void *container) {
    void *owner = cacc_owner_test ? cacc_owner_test(container) : uitrade_owner(container);
    void *volatile *cell = cacc_cell_test ? cacc_cell_test() : uitrade_player_faction();
    void *now = cell ? *cell : NULL;
    InterlockedIncrement64(&cacc_asked);
    cacc_dest = now;
    if (!owner || !now) {
        return owner;
    }
    if (owner == now) {
        InterlockedIncrement64(&cacc_same);
        return owner;
    }
    if (!(cacc_pool_test ? cacc_pool_test((const unsigned char *)owner)
                         : fpres_pool_faction((const unsigned char *)owner))) {
        return owner;
    }
    cacc_dest = owner;
    InterlockedIncrement64(&cacc_company);
    return now;
}
/* C's owner call: X4's own owner. The faction X4 compares with and pays is then cacc_dest. */
static __attribute__((noinline)) void *cacc_owner_real(void *container) {
    void *now = NULL, *owner = cacc_owner(container);
    void *volatile *cell = cacc_cell_test ? cacc_cell_test() : uitrade_player_faction();
    now = cell ? *cell : NULL;
    return owner == now && cacc_dest != now ? cacc_dest : owner;
}

/* ---- Checking and writing X4's code ---- */

/* The three regions hold the running build's bytes. */
static int cacc_pins(void) {
    if (!pnat_base) {
        return 0;
    }
    return !memcmp(X4B(pnat_base, CACC_A), X4EXPECT(CACC_A, cacc_a_bytes, sizeof(cacc_a_bytes)),
                   sizeof(cacc_a_bytes)) &&
           !memcmp(X4B(pnat_base, CACC_B), X4EXPECT(CACC_B, cacc_b_bytes, sizeof(cacc_b_bytes)),
                   sizeof(cacc_b_bytes)) &&
           !memcmp(X4B(pnat_base, CACC_C), X4EXPECT(CACC_C, cacc_c_bytes, sizeof(cacc_c_bytes)),
                   sizeof(cacc_c_bytes));
}
/* A call from the site at rva to target, padded with nops to size bytes. */
static void cacc_call_bytes(unsigned char *out, unsigned rva, const unsigned char *target, unsigned size) {
    const int32_t rel = (int32_t)((intptr_t)target - (intptr_t)(X4B(pnat_base, rva) + 5));
    out[0] = 0xe8;
    memcpy(out + 1, &rel, 4);
    memset(out + 5, 0x90, size - 5);
}
/* A site across a 16-byte block: one write, before the first tick or at the end (nothing runs there). */
static int cacc_write(unsigned rva, const unsigned char *expected, const unsigned char *value, unsigned n) {
    unsigned char *at = X4B(pnat_base, rva);
    DWORD old, ignored;
    if (memcmp(at, expected, n) || !VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    memcpy(at, value, n);
    VirtualProtect(at, n, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), at, n);
    return 1;
}

/* ---- Install and restore ---- */

/* X4's bytes back at every site that still holds ours; cacc_why says when one was refused. */
static void cacc_uninstall(void) {
    if (!cacc_installed) {
        return;
    }
    int ok = 1;
    if (!memcmp(X4B(pnat_base, CACC_C_OWNER), cacc_c_owner_patched, 6) &&
        !cacc_write(CACC_C_OWNER, cacc_c_owner_patched, cacc_c_owner_call, 6)) {
        ok = 0;
    }
    if (!memcmp(X4B(pnat_base, CACC_C_DEST), cacc_c_dest_patched, 7) &&
        !pview_cas(CACC_C_DEST, cacc_c_dest_patched, cacc_c_dest_bytes, 7)) {
        ok = 0;
    }
    if (!memcmp(X4B(pnat_base, CACC_A_OWNER), cacc_a_owner_patched, 6) &&
        !pview_cas(CACC_A_OWNER, cacc_a_owner_patched, cacc_owner_call, 6)) {
        ok = 0;
    }
    if (!memcmp(X4B(pnat_base, CACC_B_OWNER), cacc_b_owner_patched, 6) &&
        !pview_cas(CACC_B_OWNER, cacc_b_owner_patched, cacc_owner_call, 6)) {
        ok = 0;
    }
    if (!memcmp(X4B(pnat_base, CACC_A_DEST), cacc_a_dest_patched, 7) &&
        !pview_cas(CACC_A_DEST, cacc_a_dest_patched, cacc_a_dest_bytes, 7)) {
        ok = 0;
    }
    if (!memcmp(X4B(pnat_base, CACC_B_DEST), cacc_b_dest_patched, 8) &&
        !pview_cas(CACC_B_DEST, cacc_b_dest_patched, cacc_b_dest_bytes, 8)) {
        ok = 0;
    }
    if (ok) {
        cacc_installed = 0;
    } else {
        cacc_why = "restore_refused";
    }
}
/* The stub page within reach of the sites, then the six sites. On the frame thread before the first tick,
 * so no simulation code runs inside the regions. */
static int cacc_install(void) {
    DWORD old, ignored;
    if (cacc_installed) {
        return 1;
    }
    if (GetCurrentThreadId() != ui_thread) {
        cacc_why = "thread";
        return 0;
    }
    if (!cacc_pins()) {
        cacc_why = "pins";
        return 0;
    }
    if (!cacc_page) {
        const uintptr_t at = (uintptr_t)(X4B(pnat_base, CACC_A)) & ~(uintptr_t)65535;
        for (uintptr_t distance = 65536; distance < 0x70000000 && !cacc_page; distance += 65536) {
            for (int sign = -1; sign <= 1 && !cacc_page; sign += 2) {
                unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), 0x1000,
                                                MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
                if (!p) {
                    continue;
                }
                const intptr_t d = (intptr_t)p - (intptr_t)(X4B(pnat_base, CACC_A)),
                               e = (intptr_t)p - (intptr_t)(X4B(pnat_base, CACC_B)); /* C lies beside B */
                if (d > INT32_MIN + 0x1000000 && d < INT32_MAX - 0x1000000 && e > INT32_MIN + 0x1000000 &&
                    e < INT32_MAX - 0x1000000) {
                    cacc_page = p;
                } else {
                    VirtualFree(p, 0, MEM_RELEASE);
                }
            }
        }
        if (!cacc_page) {
            cacc_why = "page";
            return 0;
        }
    }
    if (!VirtualProtect(cacc_page, 0x1000, PAGE_READWRITE, &old)) {
        cacc_why = "page_protect";
        return 0;
    }
    memset(cacc_page, 0xcc, 0xa0);
    /* A and B's owner calls: a call site, so X4 expects the call's registers gone. */
    pview_abs_jump(cacc_page, (void *)cacc_owner);
    pview_abs_jump(cacc_page + CACC_STUB_OWNER_REAL, (void *)cacc_owner_real);
    { /* C: rcx = cacc_dest, the player faction X4 compares with and pays */
        unsigned char *s = cacc_page + CACC_STUB_DEST_RCX;
        void *volatile *cell = &cacc_dest;
        s[0] = 0x48;
        s[1] = 0xb9;
        memcpy(s + 2, &cell, 8);
        s[10] = 0x48;
        s[11] = 0x8b;
        s[12] = 0x09;
        s[13] = 0xc3;
    }
    { /* A: rdx = cacc_dest, the destination X4 passed as its player faction */
        unsigned char *s = cacc_page + CACC_STUB_DEST_RDX;
        void *volatile *cell = &cacc_dest;
        s[0] = 0x48;
        s[1] = 0xba;
        memcpy(s + 2, &cell, 8);
        s[10] = 0x48;
        s[11] = 0x8b;
        s[12] = 0x12;
        s[13] = 0xc3;
    }
    { /* B: rbx = cacc_dest only when the compare said equal, as X4's conditional move */
        unsigned char *s = cacc_page + CACC_STUB_DEST_RBX;
        void *volatile *cell = &cacc_dest;
        s[0] = 0x75;
        s[1] = 0x0d;
        s[2] = 0x48;
        s[3] = 0xbb;
        memcpy(s + 4, &cell, 8);
        s[12] = 0x48;
        s[13] = 0x8b;
        s[14] = 0x1b;
        s[15] = 0xc3;
    }
    if (!VirtualProtect(cacc_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        cacc_why = "page_protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), cacc_page, 0x1000);
    cacc_call_bytes(cacc_a_owner_patched, CACC_A_OWNER, cacc_page, 6);
    cacc_call_bytes(cacc_b_owner_patched, CACC_B_OWNER, cacc_page, 6);
    cacc_call_bytes(cacc_a_dest_patched, CACC_A_DEST, cacc_page + CACC_STUB_DEST_RDX, 7);
    cacc_call_bytes(cacc_b_dest_patched, CACC_B_DEST, cacc_page + CACC_STUB_DEST_RBX, 8);
    cacc_call_bytes(cacc_c_owner_patched, CACC_C_OWNER, cacc_page + CACC_STUB_OWNER_REAL, 6);
    cacc_call_bytes(cacc_c_dest_patched, CACC_C_DEST, cacc_page + CACC_STUB_DEST_RCX, 7);
    cacc_installed = 1;
    /* Destinations first: with only them in, the destination is still X4's player faction. */
    if (!pview_cas(CACC_A_DEST, cacc_a_dest_bytes, cacc_a_dest_patched, 7) ||
        !pview_cas(CACC_B_DEST, cacc_b_dest_bytes, cacc_b_dest_patched, 8) ||
        !pview_cas(CACC_C_DEST, cacc_c_dest_bytes, cacc_c_dest_patched, 7) ||
        !pview_cas(CACC_A_OWNER, cacc_owner_call, cacc_a_owner_patched, 6) ||
        !pview_cas(CACC_B_OWNER, cacc_owner_call, cacc_b_owner_patched, 6) ||
        !cacc_write(CACC_C_OWNER, cacc_c_owner_call, cacc_c_owner_patched, 6)) {
        cacc_why = "site_write";
        cacc_uninstall();
        return 0;
    }
    return 1;
}

/* ---- Arming ---- */

/* gate.company_accounts(1): before the first tick, once the trade family's helpers can read owners. 1 = armed. */
static int cacc_arm(void) {
    if (cacc_armed) {
        return 1;
    }
    if (!pnat_base) {
        cacc_why = "no_image";
        return 0;
    }
    cacc_company = cacc_same = cacc_asked = 0;
    if (!cacc_install()) {
        return 0;
    }
    cacc_armed = 1;
    cacc_why = "-";
    return 1;
}
/* At the session's end: X4's bytes back; stays armed when a site was refused. */
static void cacc_restore(void) {
    if (!cacc_armed) {
        return;
    }
    cacc_uninstall();
    if (!cacc_installed) {
        cacc_armed = 0;
    }
}

/* ---- Status ---- */

static int cacc_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", cacc_armed);
    status_int(&row, "installed", cacc_installed);
    status_i64(&row, "company", cacc_company);
    status_i64(&row, "same", cacc_same);
    status_i64(&row, "asked", cacc_asked);
    status_text(&row, "why", cacc_why);
    return status_end(&row);
}
