/* The controller asks the NPC for its current box even when the session uses a fixed point.
 * The hook verifies the original site, registers its unwind entry and restores only its own jump. */
typedef const float *(*tlook_box_fn)(void *);
typedef struct {
    uint64_t seq, tick, npc;
    float at[3], x4[6], yaw, pitch;
    unsigned char slot, empty, used;
} tlook_row;
static tlook_row tlook_ring[TLOOK_ROWS];
static uint64_t tlook_row_seq, tlook_row_tick;
static const void *tlook_row_fpc;
static unsigned char *tlook_page;
static unsigned char tlook_patched[5];
static int tlook_installed, tlook_mode, tlook_rows_on;
static const char *tlook_why = "-";
static const float *tlook_empty;
static unsigned char *const volatile *tlook_universe;
static volatile LONG64 tlook_calls, tlook_npc, tlook_empties, tlook_held, tlook_first, tlook_last;

static void tlook_angles(const unsigned char *fpc, float *yaw, float *pitch) {
    float z[3] = {0, 0, 0};
    *yaw = *pitch = 0;
    if (!fpc || !read_local(fpc + 0x50, z, 12)) {
        return;
    }
    *yaw = atan2f(z[0], z[2]);
    *pitch = asinf(z[1] < -1.0f ? -1.0f : z[1] > 1.0f ? 1.0f : z[1]);
}

static __attribute__((noinline)) const float *tlook_box_for(void *npc, const float *at,
                                                            const unsigned char *fpc) {
    const unsigned char *vtable = NULL;
    tlook_box_fn fn = NULL;
    const float *x4 = tlook_empty;
    if (npc && read_local(npc, &vtable, 8) && vtable && read_local(vtable + TLOOK_SLOT, &fn, 8) && fn) {
        x4 = fn(npc);
    }
    const LONG64 tick = (LONG64)stats.issued;
    InterlockedIncrement64(&tlook_calls);
    InterlockedIncrement64(&tlook_npc);
    InterlockedCompareExchange64(&tlook_first, tick, 0);
    InterlockedExchange64(&tlook_last, tick);
    static const float zero[8];
    float box[8] = {0};
    const int read = x4 && read_local(x4, box, 32);
    const int empty = x4 == tlook_empty || !read || !memcmp(box, zero, 32);
    if (empty) {
        InterlockedIncrement64(&tlook_empties);
    }
    const int ours = tlook_mode == TLOOK_ON;
    if (ours) {
        InterlockedIncrement64(&tlook_held);
    }
    if (tlook_rows_on && (tlook_row_tick != (uint64_t)tick || tlook_row_fpc != fpc) &&
        (tick % 5 == 0 || !tlook_row_seq)) {
        tlook_row *r = &tlook_ring[tlook_row_seq % TLOOK_ROWS];
        unsigned char *universe = NULL, *player = NULL, *own = NULL;
        memset(r, 0, sizeof(*r));
        r->seq = tlook_row_seq;
        r->tick = (uint64_t)tick;
        if (!read_local((const unsigned char *)npc + 8, &r->npc, 8)) {
            r->npc = 0;
        }
        if (!at || !read_local(at, r->at, 12)) {
            memset(r->at, 0, 12);
        }
        memcpy(r->x4, box, 12);
        memcpy(r->x4 + 3, box + 4, 12);
        r->empty = (unsigned char)empty;
        r->used = (unsigned char)ours;
        tlook_angles(fpc, &r->yaw, &r->pitch);
        r->slot = (unsigned char)(tlook_universe && (universe = *tlook_universe) &&
                                  read_local(universe + 0x230, &player, 8) && player &&
                                  read_local(player + 0x200, &own, 8) && own == fpc);
        tlook_row_tick = (uint64_t)tick;
        tlook_row_fpc = fpc;
        ++tlook_row_seq;
    }
    return ours ? tlook_box : x4;
}

static unsigned tlook_stub_write(unsigned char *p, const unsigned char *back) {
    static const unsigned char head[11] = {0x48, 0x8b, 0xcb, 0x48, 0x8d, 0x55, 0x90, 0x4c, 0x8b, 0xc6, 0x48};
    static const unsigned char tail[5] = {0xff, 0xd0, 0x48, 0x8b, 0xf8};
    unsigned n = 0;
    const void *fn = (const void *)tlook_box_for;
    memset(p, 0xcc, TLOOK_STUB_SIZE);
    memcpy(p, head, 11);
    n = 11;
    p[n++] = 0xb8;
    memcpy(p + n, &fn, 8);
    n += 8;
    memcpy(p + n, tail, 5);
    n += 5;
    return n + pview_abs_jump(p + n, back);
}
static int tlook_pins(unsigned char *base) {
    return hash_ok(X4B(base, TLOOK_PIN), TLOOK_PIN_SIZE, TLOOK_PIN_SHA) &&
           !memcmp(X4B(base, TLOOK_PLACE_LEA), tlook_lea, 4) &&
           !memcmp(X4B(base, TLOOK_USE), tlook_use, sizeof(tlook_use)) &&
           !memcmp(X4B(base, TLOOK_SITE), tlook_original, 5);
}

static int tlook_site_set(const unsigned char *stub, int to_stub) {
    unsigned char jump[5];
    const int32_t rel = (int32_t)((intptr_t)stub - (intptr_t)(X4B(pnat_base, TLOOK_SITE) + 5));
    jump[0] = 0xe9;
    memcpy(jump + 1, &rel, 4);
    return pview_cas(TLOOK_SITE, to_stub ? tlook_original : jump, to_stub ? jump : tlook_original, 5);
}

static int tlook_arm(int mode) {
    DWORD old, ignored;
    if (tlook_installed) {
        if (mode == TLOOK_ON || mode == TLOOK_OBSERVE) {
            tlook_mode = mode;
        }
        return tlook_mode == mode;
    }
    if (mode != TLOOK_ON && mode != TLOOK_OBSERVE) {
        tlook_why = "mode";
        return 0;
    }
    if (stats.issued || !pnat_base) {
        tlook_why = stats.issued ? "late" : "no_image";
        return 0;
    }
    if (!tlook_pins(pnat_base)) {
        tlook_why = "pins";
        return 0;
    }
    if (!tlook_page && !(tlook_page = pslot_alloc_page())) {
        tlook_why = "page";
        return 0;
    }
    if (!VirtualProtect(tlook_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        tlook_why = "protect";
        return 0;
    }
    const unsigned size = tlook_stub_write(tlook_page, X4B(pnat_base, TLOOK_BACK));
    if (!VirtualProtect(tlook_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        tlook_why = "protect";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), tlook_page, PVIEW_PAGE);
    if (!unwind_stub_add_in(pnat_base, "talk_look", tlook_page, size, TLOOK_SITE, NULL, 0)) {
        tlook_why = "unwind";
        return 0;
    }
    tlook_empty = (const float *)(void *)(X4B(pnat_base, TLOOK_EMPTY));
    tlook_universe = (unsigned char *const volatile *)(void *)(X4B(pnat_base, VPL_UNIVERSE));
    tlook_mode = mode;
    if (!tlook_site_set(tlook_page, 1)) {
        tlook_mode = TLOOK_OFF;
        tlook_why = "site";
        return 0;
    }
    {
        const int32_t rel = (int32_t)((intptr_t)tlook_page - (intptr_t)(X4B(pnat_base, TLOOK_SITE) + 5));
        tlook_patched[0] = 0xe9;
        memcpy(tlook_patched + 1, &rel, 4);
    }
    tlook_installed = 1;
    tlook_why = "-";
    return 1;
}

static int tlook_rows_arm(void) {
    if (!tlook_installed) {
        return 0;
    }
    tlook_rows_on = 1;
    return 1;
}

static int tlook_intact(void) {
    return !tlook_installed || !memcmp(X4B(pnat_base, TLOOK_SITE), tlook_patched, 5);
}
static void tlook_restore(void) {
    if (tlook_installed && tlook_site_set(tlook_page, 0)) {
        tlook_installed = 0;
    }
    tlook_mode = TLOOK_OFF;
}
