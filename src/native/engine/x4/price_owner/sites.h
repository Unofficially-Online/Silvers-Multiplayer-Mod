/* Price owner's X4 facts and code writes (players/factions/price_owner.h): the loads of X4's player faction
 * where a player's price modifiers are filed, the instructions that keep that player in a register, and our
 * stubs. Checked on both supported images (the sites' bytes through the build table). */

/* ---- Facts ---- */

#define POWN_SITES 9u             /* the loads of X4's player faction rewritten */
#define POWN_KEEPS 3u             /* the pinned instructions that keep the player in a register */
#define POWN_SITE_SIZE 7u         /* each load: mov rdx, [rip + player faction] */
#define POWN_KEEP_SIZE 8u         /* the bytes pinned at each keep */
#define POWN_PAGE 0x1000u         /* the stub page's size */
#define POWN_STUB_R13 0x00u       /* the stub for the modifiers' update (its player in r13) */
#define POWN_STUB_R14 0x80u       /* the stub for a station's removal (its player in r14) */
#define POWN_STUB_RSI 0x100u      /* the stub for one modifier's removal (rsi = player + POWN_LISTS) */
#define POWN_LISTS 0x8a400u       /* the player's modifier lists: rsi points here in one modifier's removal */
#define POWN_FRAME_SITE 0x88u     /* a site stub's frame: the call and six pushes leave rsp 16-aligned */
#define POWN_UPDATE_RVA 0x724410u /* the modifiers' update (U::Player): the page is searched from here */
#define POWN_X4_FACTION 0x38f4bd0u /* X4's player faction (the global every site loads) */
#define POWN_STUB_LOOKUP 0x180u   /* the stub at the discount lookup's entry (S2) */
#define POWN_FRAME_ENTRY 0x80u    /* the entry stub's frame (rsp 16-aligned at its call) */
#define POWN_ENTRY_RCX 0xa8u      /* the saved rcx in the entry stub: the frame, then r11 .. r8 and rdx */
#define POWN_LOOKUP_MOVED 5u      /* the lookup's first instruction, moved into our stub: mov [rsp+8], rbx */
#define POWN_LOOKUP_SIZE 8u       /* the bytes pinned at the lookup's entry */
/* The discount lookup (0x722c00): a player's price modifier for a ware at a station; its first argument is
 * the player. Only the UI asks it (the trade menu's data, a build's ware price, the component data
 * getters). */
#define POWN_LOOKUP 0x722c00u
static const unsigned char pown_lookup_bytes[POWN_LOOKUP_SIZE] = {0x48, 0x89, 0x5c, 0x24,
                                                                   0x08, 0x48, 0x89, 0x6c};
/* The trade menu's unit prices (S3): the trade menu's data (0x2e8500) asks the trade's unit price (0x8918b0)
 * twice, each time with X4's player (player 1's object, loaded by mov r8, [rsi]; rsi = the universe's player
 * cell) as the buyer: the owner of that buyer keys the station's discount, the simulation's trade passes the
 * buying ship. Each load and the instruction after it become a call to a stub of ours. */
#define POWN_PRICES 2u            /* the menu's unit-price calls whose buyer is rewritten */
#define POWN_PRICE_SIZE 8u        /* the bytes pinned at each: the load and what follows it */
#define POWN_STUB_PRICE 0x200u    /* the first price stub's offset in the page; the next POWN_STUB_STEP on */
#define POWN_STUB_STEP 0x80u      /* the room each price stub has in the page */
#define POWN_PRICE_R8 0x98u       /* the saved r8 in a price stub: the frame, then r11 .. r9 */
#define POWN_PRICE_LOAD 3u        /* the load each price site starts with: mov r8, [rsi] */
/* One unit-price call of the trade menu: its buyer load and the instruction after it, moved into the stub. */
typedef struct pown_price {
    unsigned rva;                         /* the load's 9.00 RVA */
    unsigned moved;                       /* the bytes our call replaces: the load and the next instruction */
    unsigned char bytes[POWN_PRICE_SIZE]; /* X4's bytes there as 9.00 has them */
} pown_price;
/* The two calls: the price of one unit (mov edx, 1 follows the load), the price of the trade's amount (the
 * amount already in edx; mov rcx, r15 follows, then the call). */
static const pown_price pown_prices[POWN_PRICES] = {
        {0x2e8705u, 8u, {0x4c, 0x8b, 0x06, 0xba, 0x01, 0x00, 0x00, 0x00}},
        {0x2e884eu, 6u, {0x4c, 0x8b, 0x06, 0x49, 0x8b, 0xcf, 0xe8, 0x57}},
};

/* One load of X4's player faction. */
typedef struct pown_site {
    unsigned rva;                        /* the load's 9.00 RVA */
    unsigned stub;                       /* our stub's offset in the page: which register holds the player */
    unsigned char bytes[POWN_SITE_SIZE]; /* X4's instruction as 9.00 has it */
} pown_site;
/* One instruction that puts the player in the register a stub reads (pinned, never written). */
typedef struct pown_keep {
    unsigned rva;                        /* the instruction's 9.00 RVA */
    unsigned char bytes[POWN_KEEP_SIZE]; /* its bytes and the next ones as 9.00 has them */
} pown_keep;

/* The update (0x724410) keeps the player in r13 from its start; a station's removal (0x723a50) in r14; one
 * modifier's removal (0x723e40) in rsi, as the player + POWN_LISTS. */
static const pown_keep pown_keeps[POWN_KEEPS] = {
        {0x724469u, {0x4c, 0x8b, 0xe9, 0x45, 0x33, 0xff, 0x44, 0x89}},
        {0x723a81u, {0x4c, 0x8b, 0xf1, 0x45, 0x85, 0xc0, 0x0f, 0x85}},
        {0x723e5bu, {0x48, 0x8d, 0xb1, 0x00, 0xa4, 0x08, 0x00, 0x48}},
};
/* The nine loads: five in the update (two faction-wide lists, three of the station), two in a station's
 * removal, two in one modifier's removal. The flags are dead after each (a test, a xor or a call follows). */
static const pown_site pown_sites[POWN_SITES] = {
        {0x724775u, POWN_STUB_R13, {0x48, 0x8b, 0x15, 0x54, 0x04, 0x1d, 0x03}},
        {0x7247f1u, POWN_STUB_R13, {0x48, 0x8b, 0x15, 0xd8, 0x03, 0x1d, 0x03}},
        {0x724b44u, POWN_STUB_R13, {0x48, 0x8b, 0x15, 0x85, 0x00, 0x1d, 0x03}},
        {0x724b63u, POWN_STUB_R13, {0x48, 0x8b, 0x15, 0x66, 0x00, 0x1d, 0x03}},
        {0x724bccu, POWN_STUB_R13, {0x48, 0x8b, 0x15, 0xfd, 0xff, 0x1c, 0x03}},
        {0x723a98u, POWN_STUB_R14, {0x48, 0x8b, 0x15, 0x31, 0x11, 0x1d, 0x03}},
        {0x723adau, POWN_STUB_R14, {0x48, 0x8b, 0x15, 0xef, 0x10, 0x1d, 0x03}},
        {0x723eedu, POWN_STUB_RSI, {0x48, 0x8b, 0x15, 0xdc, 0x0c, 0x1d, 0x03}},
        {0x723f81u, POWN_STUB_RSI, {0x48, 0x8b, 0x15, 0x48, 0x0c, 0x1d, 0x03}},
};

/* X4's player faction as it stands (a slot's faction scope may hold another slot's there). */
static unsigned char *pown_x4_faction_now(void) {
    void *volatile *cell = uitrade_player_faction();
    return cell ? (unsigned char *)*cell : NULL;
}

/* ---- Stubs ---- */

/* Appends the bytes given to p (a macro so that no byte list of ours reads as a pinned literal). */
#define POWN_EMIT(p, ...)                                  \
    do {                                                   \
        const unsigned char pown_bytes_[] = {__VA_ARGS__}; \
        memcpy((p), pown_bytes_, sizeof(pown_bytes_));     \
        (p) += sizeof(pown_bytes_);                        \
    } while (0)

/* Saves rax, rcx, (rdx,) r8-r11 and xmm0-5, then a frame of `frame` bytes with the call's shadow space. */
static unsigned char *pown_save(unsigned char *p, int with_rdx, unsigned char frame) {
    POWN_EMIT(p, 0x50, 0x51); /* push rax; push rcx */
    if (with_rdx) {
        POWN_EMIT(p, 0x52); /* push rdx */
    }
    POWN_EMIT(p, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53); /* push r8 .. r11 */
    POWN_EMIT(p, 0x48, 0x81, 0xec, frame, 0x00, 0x00, 0x00);     /* sub rsp, frame */
    for (unsigned i = 0; i < 6; i++) { /* movups [rsp + 0x20 + 16 i], xmm i */
        POWN_EMIT(p, 0x0f, 0x11, (unsigned char)(0x44u + (i << 3)), 0x24, (unsigned char)(0x20u + 16u * i));
    }
    return p;
}
/* Calls answer (rcx already holds its argument); its answer stays in rax. */
static unsigned char *pown_call(unsigned char *p, unsigned char *(*answer)(unsigned char *)) {
    POWN_EMIT(p, 0x48, 0xb8); /* mov rax, answer */
    memcpy(p, &answer, 8);
    p += 8;
    POWN_EMIT(p, 0xff, 0xd0); /* call rax */
    return p;
}
/* The reverse of pown_save. */
static unsigned char *pown_load(unsigned char *p, int with_rdx, unsigned char frame) {
    for (unsigned i = 0; i < 6; i++) { /* movups xmm i, [rsp + 0x20 + 16 i] */
        POWN_EMIT(p, 0x0f, 0x10, (unsigned char)(0x44u + (i << 3)), 0x24, (unsigned char)(0x20u + 16u * i));
    }
    POWN_EMIT(p, 0x48, 0x81, 0xc4, frame, 0x00, 0x00, 0x00);     /* add rsp, frame */
    POWN_EMIT(p, 0x41, 0x5b, 0x41, 0x5a, 0x41, 0x59, 0x41, 0x58); /* pop r11 .. r8 */
    if (with_rdx) {
        POWN_EMIT(p, 0x5a); /* pop rdx */
    }
    POWN_EMIT(p, 0x59, 0x58); /* pop rcx; pop rax */
    return p;
}
/* A site's stub: rdx = answer(the player), every other register as X4 left it. */
static void pown_site_stub(unsigned char *p, unsigned stub, unsigned char *(*answer)(unsigned char *)) {
    p = pown_save(p, 0, POWN_FRAME_SITE);
    if (stub == POWN_STUB_R13) {
        POWN_EMIT(p, 0x4c, 0x89, 0xe9); /* mov rcx, r13 */
    } else if (stub == POWN_STUB_R14) {
        POWN_EMIT(p, 0x4c, 0x89, 0xf1); /* mov rcx, r14 */
    } else {
        const int32_t back = -(int32_t)POWN_LISTS;
        POWN_EMIT(p, 0x48, 0x8d, 0x8e); /* lea rcx, [rsi - POWN_LISTS] */
        memcpy(p, &back, 4);
        p += 4;
    }
    p = pown_call(p, answer);
    POWN_EMIT(p, 0x48, 0x89, 0xc2); /* mov rdx, rax */
    p = pown_load(p, 0, POWN_FRAME_SITE);
    POWN_EMIT(p, 0xc3); /* ret */
}
/* The lookup's entry stub: rcx = lookup(the player X4 passed), every other register as the caller left
 * it, then X4's moved first instruction and a jump back past it. */
static void pown_entry_stub(unsigned char *p, unsigned char *(*lookup)(unsigned char *)) {
    const unsigned char *x4 = X4EXPECT(POWN_LOOKUP, pown_lookup_bytes, POWN_LOOKUP_SIZE);
    p = pown_save(p, 1, POWN_FRAME_ENTRY);
    p = pown_call(p, lookup);
    POWN_EMIT(p, 0x48, 0x89, 0x84, 0x24, POWN_ENTRY_RCX, 0x00, 0x00, 0x00); /* mov [rsp + saved rcx], rax */
    p = pown_load(p, 1, POWN_FRAME_ENTRY);
    memcpy(p, x4, POWN_LOOKUP_MOVED);
    p += POWN_LOOKUP_MOVED;
    const unsigned char *back = X4B(pnat_base, POWN_LOOKUP) + POWN_LOOKUP_MOVED;
    const int32_t rel = (int32_t)((intptr_t)back - (intptr_t)(p + 5));
    POWN_EMIT(p, 0xe9); /* jmp back */
    memcpy(p, &rel, 4);
}
/* Price site i's stub: r8 = buyer(the player in [rsi]), every other register as X4 left it, then X4's
 * instruction that followed the load. */
static void pown_price_stub(unsigned char *p, unsigned i, unsigned char *(*buyer)(unsigned char *)) {
    const pown_price *c = &pown_prices[i];
    const unsigned char *x4 = X4EXPECT(c->rva, c->bytes, POWN_PRICE_SIZE);
    p = pown_save(p, 1, POWN_FRAME_ENTRY);
    POWN_EMIT(p, 0x48, 0x8b, 0x0e); /* mov rcx, [rsi] */
    p = pown_call(p, buyer);
    POWN_EMIT(p, 0x48, 0x89, 0x84, 0x24, POWN_PRICE_R8, 0x00, 0x00, 0x00); /* mov [rsp + saved r8], rax */
    p = pown_load(p, 1, POWN_FRAME_ENTRY);
    memcpy(p, x4 + POWN_PRICE_LOAD, c->moved - POWN_PRICE_LOAD);
    p += c->moved - POWN_PRICE_LOAD;
    POWN_EMIT(p, 0xc3); /* ret */
}
/* The page's stubs, then the page executable. 1 = written. */
static int pown_stubs_write(unsigned char *page, unsigned char *(*filing)(unsigned char *),
                            unsigned char *(*lookup)(unsigned char *),
                            unsigned char *(*buyer)(unsigned char *)) {
    DWORD old, ignored;
    if (!VirtualProtect(page, POWN_PAGE, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(page, 0xcc, POWN_PAGE);
    pown_site_stub(page + POWN_STUB_R13, POWN_STUB_R13, filing);
    pown_site_stub(page + POWN_STUB_R14, POWN_STUB_R14, filing);
    pown_site_stub(page + POWN_STUB_RSI, POWN_STUB_RSI, filing);
    pown_entry_stub(page + POWN_STUB_LOOKUP, lookup);
    for (unsigned i = 0; i < POWN_PRICES; i++) {
        pown_price_stub(page + POWN_STUB_PRICE + i * POWN_STUB_STEP, i, buyer);
    }
    if (!VirtualProtect(page, POWN_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), page, POWN_PAGE);
    return 1;
}

/* ---- Checking and writing X4's code ---- */

/* The keeps and the sites hold the running build's bytes. */
static int pown_pins(void) {
    if (!pnat_base) {
        return 0;
    }
    for (unsigned i = 0; i < POWN_KEEPS; i++) {
        if (memcmp(X4B(pnat_base, pown_keeps[i].rva),
                   X4EXPECT(pown_keeps[i].rva, pown_keeps[i].bytes, POWN_KEEP_SIZE), POWN_KEEP_SIZE)) {
            return 0;
        }
    }
    if (memcmp(X4B(pnat_base, POWN_LOOKUP), X4EXPECT(POWN_LOOKUP, pown_lookup_bytes, POWN_LOOKUP_SIZE),
               POWN_LOOKUP_SIZE)) {
        return 0;
    }
    for (unsigned i = 0; i < POWN_SITES; i++) {
        if (memcmp(X4B(pnat_base, pown_sites[i].rva),
                   X4EXPECT(pown_sites[i].rva, pown_sites[i].bytes, POWN_SITE_SIZE), POWN_SITE_SIZE)) {
            return 0;
        }
    }
    for (unsigned i = 0; i < POWN_PRICES; i++) {
        if (memcmp(X4B(pnat_base, pown_prices[i].rva),
                   X4EXPECT(pown_prices[i].rva, pown_prices[i].bytes, POWN_PRICE_SIZE), POWN_PRICE_SIZE)) {
            return 0;
        }
    }
    return 1;
}
/* A page within a rel32 of the functions, searched outward in 64 KB steps. */
static unsigned char *pown_alloc_page(void) {
    const uintptr_t at = (uintptr_t)(X4B(pnat_base, POWN_UPDATE_RVA)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((LPVOID)(sign < 0 ? at - distance : at + distance), POWN_PAGE,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            const intptr_t d = (intptr_t)p - (intptr_t)(X4B(pnat_base, POWN_UPDATE_RVA));
            if (d > INT32_MIN + 0x1000000 && d < INT32_MAX - 0x1000000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
/* The call site i writes: a call to its stub on page, padded with nops. */
static void pown_site_call(unsigned i, const unsigned char *page, unsigned char out[POWN_SITE_SIZE]) {
    const unsigned char *target = page + pown_sites[i].stub;
    const int32_t rel = (int32_t)((intptr_t)target - (intptr_t)(X4B(pnat_base, pown_sites[i].rva) + 5));
    out[0] = 0xe8;
    memcpy(out + 1, &rel, 4);
    memset(out + 5, 0x90, POWN_SITE_SIZE - 5);
}
/* n bytes at rva from expected to value; before the first tick or at the end (nothing runs there). */
static int pown_write(unsigned rva, const unsigned char *expected, const unsigned char *value, unsigned n) {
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
/* Site i: ours (X4's bytes there) or X4's back (only where ours still are; elsewhere nothing to do). */
static int pown_site_swap(unsigned i, const unsigned char patched[POWN_SITE_SIZE], int ours) {
    const pown_site *s = &pown_sites[i];
    const unsigned char *x4 = X4EXPECT(s->rva, s->bytes, POWN_SITE_SIZE);
    if (ours) {
        return pown_write(s->rva, x4, patched, POWN_SITE_SIZE);
    }
    return memcmp(X4B(pnat_base, s->rva), patched, POWN_SITE_SIZE) ||
           pown_write(s->rva, patched, x4, POWN_SITE_SIZE);
}
/* The lookup's entry: a jump to our stub (ours) or X4's first instruction back (only where ours still is). */
static int pown_entry_swap(const unsigned char *page, int ours) {
    const unsigned char *x4 = X4EXPECT(POWN_LOOKUP, pown_lookup_bytes, POWN_LOOKUP_SIZE);
    const unsigned char *entry = X4B(pnat_base, POWN_LOOKUP);
    const int32_t rel = (int32_t)((intptr_t)(page + POWN_STUB_LOOKUP) - (intptr_t)(entry + 5));
    unsigned char jump[POWN_LOOKUP_MOVED];
    jump[0] = 0xe9;
    memcpy(jump + 1, &rel, 4);
    if (ours) {
        return pown_write(POWN_LOOKUP, x4, jump, POWN_LOOKUP_MOVED);
    }
    return memcmp(X4B(pnat_base, POWN_LOOKUP), jump, POWN_LOOKUP_MOVED) ||
           pown_write(POWN_LOOKUP, jump, x4, POWN_LOOKUP_MOVED);
}
/* Price site i: a call to its stub padded with nops (ours) or X4's bytes back (only where ours still are). */
static int pown_price_swap(const unsigned char *page, unsigned i, int ours) {
    const pown_price *c = &pown_prices[i];
    const unsigned char *x4 = X4EXPECT(c->rva, c->bytes, POWN_PRICE_SIZE);
    const unsigned char *target = page + POWN_STUB_PRICE + i * POWN_STUB_STEP;
    const int32_t rel = (int32_t)((intptr_t)target - (intptr_t)(X4B(pnat_base, c->rva) + 5));
    unsigned char call[POWN_PRICE_SIZE];
    call[0] = 0xe8;
    memcpy(call + 1, &rel, 4);
    memset(call + 5, 0x90, POWN_PRICE_SIZE - 5);
    if (ours) {
        return pown_write(c->rva, x4, call, c->moved);
    }
    return memcmp(X4B(pnat_base, c->rva), call, c->moved) || pown_write(c->rva, call, x4, c->moved);
}
