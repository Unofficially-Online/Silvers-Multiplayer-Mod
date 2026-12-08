/* Speech local, part: one comm line at a time per player. The cut of another line and the request's
 * first walk. */

/* ---- One comm line at a time, per player: the cut ---- */

/* A request to speak to the player first ends one other line in progress. X4 takes the first one in a tree
 * ordered by heap addresses, each client's own; here the requesting player's line with the lowest portable
 * key is ended, the same on every client. Another player's line goes on. */
/* call 0x562ba0: mov edx,0x7fffffff / mov rcx,r9 (the line the walk met) before it */
#define SPL_CUT_SITE 0x562212u
#define SPL_CUT 0x562ba0u /* (speak data, priority): ends its line unless its priority (+0x58) is above */
#define SPL_CUT_SIZE 0x4eu
#define SPL_CUT_SHA "0f1debda638d6ef1c1d95d71e8d8984fde0f2f46a184d4deae95bf2199255333"
/* the walk's empty test and its acceptance of a node, through the in-order step */
#define SPL_CUT_WALK 0x562098u
#define SPL_CUT_WALK_SIZE 0x79u
#define SPL_CUT_WALK_SHA "afaede0a3a0dc9c98d52a7ce43aed4fad733b846192d880cafa72318388cc7f9"
#define SPL_CUT_NEXT 0x5621e6u /* the step's climb, the loop's end, and the call (X4's bytes at the site) */
#define SPL_CUT_NEXT_SIZE 0x31u
#define SPL_CUT_NEXT_SHA "7375360b9537aa148ea5e81ad3315ec0e511bbfa47edbd3dc4380167ecab3146"
#define SPL_CUT_STUB 0xaa0u /* on the slots' near page (free from 0xaa0 to 0xbff) */
typedef unsigned char (*spl_cut_fn)(void *, int);
static spl_cut_fn spl_cut_original; /* tests: in place of X4's cut */
static unsigned char *spl_cut_begin,
        *spl_cut_end; /* tests: the set's first node and its header (NULL: X4's) */
static unsigned char spl_cut_patched[5];
static int spl_cut_installed;
static volatile LONG64 spl_cut_calls, spl_cut_ended, spl_cut_none, spl_cut_plain;
static int spl_cut_pins(const unsigned char *base) {
    unsigned char next[SPL_CUT_NEXT_SIZE];
    memcpy(next, X4B(base, SPL_CUT_NEXT), sizeof(next));
    const int32_t rel = X4D(SPL_CUT, SPL_CUT_SITE + 5u);
    next[SPL_CUT_SITE - SPL_CUT_NEXT] = 0xe8;
    memcpy(next + (SPL_CUT_SITE - SPL_CUT_NEXT) + 1, &rel, 4); /* X4's call, also while ours */
    return hash_ok(X4B(base, SPL_CUT), SPL_CUT_SIZE, SPL_CUT_SHA) &&
           hash_ok(X4B(base, SPL_CUT_WALK), SPL_CUT_WALK_SIZE, SPL_CUT_WALK_SHA) &&
           hash_ok(next, sizeof(next), SPL_CUT_NEXT_SHA);
}
/* X4's acceptance in its walk. */
static int spl_cut_accepts(const unsigned char *sd, const void *self) {
    if (!sd || sd == self || sd[0x5e] || !*(const uint32_t *)(sd + 0x10)) {
        return 0;
    }
    const uintptr_t begin = *(const uintptr_t *)(sd + 0x38), end = *(const uintptr_t *)(sd + 0x40);
    return end >= begin && *(const uint32_t *)(sd + 0x50) < (uint64_t)((end - begin) / 0x30u);
}
/* The tree's in-order step (X4's own: right then leftmost, else up while coming from the right). */
static unsigned char *spl_set_next(unsigned char *node) {
    unsigned char *next = *(unsigned char **)(node + 0x10);
    if (next) {
        while (*(unsigned char **)(next + 8)) {
            next = *(unsigned char **)(next + 8);
        }
        return next;
    }
    unsigned char *child = node;
    next = *(unsigned char **)node;
    for (unsigned up = 0; next && *(unsigned char **)(next + 8) != child && up < 64u; up++) {
        child = next;
        next = *(unsigned char **)next;
    }
    return next;
}
static uint64_t spl_data_speaker(const void *data) {
    uint64_t id = 0;
    if (!data || !read_local((const unsigned char *)data + 8, &id, 8)) {
        id = 0;
    }
    return id;
}
static void spl_cut_row(void *self, const void *first, const void *chosen, unsigned all, unsigned same) {
    const unsigned at = spl_row(2, self, NULL, spl_request_owner, -1) % SPL_ROWS;
    spl_rows[at].first = spl_data_speaker(first);
    spl_rows[at].chosen = spl_data_speaker(chosen);
    spl_rows[at].all = all;
    spl_rows[at].same = same;
}
static unsigned char spl_cut(void *first, int priority) {
    const spl_cut_fn cut = spl_cut_original ? spl_cut_original : (spl_cut_fn)(void *)(X4P(SPL_CUT));
    if (!spl_armed || !stats.active || GetCurrentThreadId() != ui_thread || !spl_request_data) {
        InterlockedIncrement64(&spl_cut_plain);
        return cut(first, priority);
    }
    InterlockedIncrement64(&spl_cut_calls);
    unsigned char *node = spl_cut_begin ? spl_cut_begin : *(unsigned char **)(X4P(SPL_PICK_BEGIN)),
                  *const end = spl_cut_end ? spl_cut_end : X4P(SPL_PICK_END);
    unsigned char *best = NULL;
    unsigned best_class = 0, all = 0, same = 0;
    uint64_t best_key = 0;
    for (unsigned guard = 0; node && node != end && guard < 4096u; guard++, node = spl_set_next(node)) {
        unsigned char *const sd = *(unsigned char **)(node + 0x20);
        if (!spl_cut_accepts(sd, spl_request_data)) {
            continue;
        }
        ++all;
        const unsigned owner = spl_speaker_owner(sd);
        if ((owner ? owner : 1u) != spl_request_owner) {
            continue;
        }
        ++same;
        const uint64_t runtime = *(const uint64_t *)(sd + 8);
        unsigned klass = WORLD_KEY_NONE;
        uint64_t key = runtime ? world_identity_key(runtime, &klass) : 0;
        if (!key) {
            key = runtime;
            klass = WORLD_KEY_NONE;
        }
        if (!best || klass < best_class || (klass == best_class && key < best_key)) {
            best = sd;
            best_class = klass;
            best_key = key;
        }
    }
    spl_cut_row(spl_request_data, first, best, all, same);
    if (!best) {
        InterlockedIncrement64(&spl_cut_none);
        return 1;
    } /* nothing of this player's: another player's line goes on */
    InterlockedIncrement64(&spl_cut_ended);
    return cut(best, priority);
}
static void spl_cut_install(void) {
    if (spl_cut_installed || !spl_queue_installed || !pslot_page || !spl_cut_pins(image)) {
        return;
    }
    if (pres_site_install(SPL_CUT_SITE, SPL_CUT, SPL_CUT_STUB, (void *)spl_cut, spl_cut_patched)) {
        spl_cut_installed = 1;
    }
}
static void spl_cut_restore(void) {
    if (spl_cut_installed && pres_site_uninstall(SPL_CUT_SITE, SPL_CUT, spl_cut_patched)) {
        spl_cut_installed = 0;
    }
}

/* ---- The request's first walk, per player too ---- */

/* X4 refuses a new line while any line in progress has a higher priority, whoever's it is. Here another
 * player's line never holds a request back; the requesting player's lines meet X4's own compare. */
#define SPL_FIRST_WALK 0x561fcdu
#define SPL_FIRST_WALK_SIZE 0x73u
#define SPL_FIRST_WALK_SHA "9377ac67e64743948fb533650cc4a162a548b1e2fc6ac4aa2160e2d7a7eaeab4"
#define SPL_FIRST_SITE 0x562028u /* cmp r10d,7 / je 0x562040: 41 83 fa 07 74 (one 16-byte block) */
#define SPL_FIRST_COMPARE 0x562032u /* X4's jl 0x561e87 after its cmp r11d,[r9+0x58] */
#define SPL_FIRST_NEXT 0x562040u /* the walk's in-order step */
#define SPL_FIRST_STUB 0x9c0u /* on the slots' near page (0x9a0..0xa3f free) */
#define SPL_FIRST_STUB_SIZE 0x60u
static const unsigned char spl_first_head[5] = {0x41, 0x83, 0xfa, 0x07, 0x74};
static unsigned char spl_first_patched[5];
static int spl_first_installed;
static volatile LONG64 spl_first_same_n, spl_first_other, spl_first_plain;
static int spl_first_pins(const unsigned char *base) {
    return hash_ok(X4B(base, SPL_FIRST_WALK), SPL_FIRST_WALK_SIZE, SPL_FIRST_WALK_SHA);
}
/* 1: X4's compare decides (the requesting player's line, or no request of ours); 0: another player's line
 * goes on. */
static unsigned char spl_first_same(const unsigned char *sd) {
    if (!spl_armed || !stats.active || GetCurrentThreadId() != ui_thread || !spl_request_data) {
        InterlockedIncrement64(&spl_first_plain);
        return 1;
    }
    const unsigned owner = spl_speaker_owner((void *)sd);
    if ((owner ? owner : 1u) == spl_request_owner) {
        InterlockedIncrement64(&spl_first_same_n);
        return 1;
    }
    InterlockedIncrement64(&spl_first_other);
    return 0;
}
/* The stub inside X4's walk: X4's state-7 skip, then spl_first_same with the walk's registers kept; the
 * requester's player goes on to X4's compare, another player's gets equal flags, so X4's refusal is not
 * taken. */
static void spl_first_stub_write(unsigned char *p, const void *fn, const void *compare, const void *next) {
    static const unsigned char code[70] = {
            0x41, 0x83, 0xfa, 0x07, /*  0 cmp r10d,7 */
            0x74, 0x3a, /*  4 je next (64) */
            0x51, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53, /*  6 push rcx, r8, r9, r10, r11 */
            0x48, 0x83, 0xec, 0x28, /* 15 sub rsp,0x28 */
            0x4c, 0x89, 0xc9, /* 19 mov rcx,r9 */
            0xff, 0x15, 0x2c, 0x00, 0x00, 0x00, /* 22 call [rip+44]: fn at 72 */
            0x48, 0x83, 0xc4, 0x28, /* 28 add rsp,0x28 */
            0x41, 0x5b, 0x41, 0x5a, 0x41, 0x59, 0x41, 0x58, 0x59, /* 32 pop r11, r10, r9, r8, rcx */
            0x84, 0xc0, /* 41 test al,al */
            0x74, 0x0a, /* 43 jz other (55) */
            0x45, 0x3b, 0x59, 0x58, /* 45 cmp r11d,[r9+0x58] (X4's) */
            0xff, 0x25, 0x19, 0x00, 0x00, 0x00, /* 49 jmp [rip+25]: compare at 80 */
            0x45, 0x39, 0xdb, /* 55 other: cmp r11d,r11d */
            0xff, 0x25, 0x10, 0x00, 0x00, 0x00, /* 58 jmp [rip+16]: compare at 80 */
            0xff, 0x25, 0x12, 0x00, 0x00, 0x00}; /* 64 next: jmp [rip+18]: next at 88 */
    memset(p, 0xcc, SPL_FIRST_STUB_SIZE);
    memcpy(p, code, sizeof(code));
    memcpy(p + 72, &fn, 8);
    memcpy(p + 80, &compare, 8);
    memcpy(p + 88, &next, 8);
}
static void spl_first_install(void) {
    DWORD old, ignored;
    if (spl_first_installed || !spl_queue_installed || !pslot_page || !spl_first_pins(image) ||
        memcmp(X4B(pnat_base, SPL_FIRST_SITE), spl_first_head, 5)) {
        return;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return;
    }
    spl_first_stub_write(pslot_page + SPL_FIRST_STUB, (const void *)spl_first_same,
                         X4B(pnat_base, SPL_FIRST_COMPARE), X4B(pnat_base, SPL_FIRST_NEXT));
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    const int32_t rel = (int32_t)((intptr_t)(pslot_page + SPL_FIRST_STUB) -
                                  (intptr_t)(X4B(pnat_base, SPL_FIRST_SITE) + 5));
    spl_first_patched[0] = 0xe9;
    memcpy(spl_first_patched + 1, &rel, 4);
    if (pview_cas(SPL_FIRST_SITE, spl_first_head, spl_first_patched, 5)) {
        spl_first_installed = 1;
    }
}
static void spl_first_restore(void) {
    if (spl_first_installed && pview_cas(SPL_FIRST_SITE, spl_first_patched, spl_first_head, 5)) {
        spl_first_installed = 0;
    }
}
