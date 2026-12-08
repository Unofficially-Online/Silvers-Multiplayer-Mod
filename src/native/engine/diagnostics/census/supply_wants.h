/* Supply wants: what a station's wanted supply orders are, call by call, in a window of ticks.
 * It was built to name the ware that one station wanted on one client alone.
 * Use it when stations' restock wishes differ between two clients; compare the rows of both.
 * Turn on: native_gate_supply_wants = {from, to} in ticks, at most 600 (diagnostic, off by default).
 * Limits: up to three orders per row, a ring of 8192 rows. Patches four call sites while armed.
 * History: docs/native/history/supply_wants.md */

/* How it works.
 * The four calls of X4's GetWantedSupplyOrders are pointed at stubs on a private page near the image, which
 * jump to sw_entry0..3 here. Each runs X4's function natively, then in an admitted frame of the window keeps
 * a row: tick, site, the station's portable key, the third and fourth arguments, the number of wanted orders
 * and up to three of them as ware ID and amount. X4 stores each list entry masked; sw_note unmasks it. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in diagnostics/census/lua/supply_wants_lua.h.
 *   sw_arm(from, to)       gate.supply_wants(from, to): the probe, before the first admitted frame, UI thread
 *   sw_entry0..3(...)      called by X4 through the stubs, on the calling thread
 *   sw_check()             every gate tick while armed: sites and pins unchanged, else stop
 *   sw_owned()             the gate's ownership check of all sites
 *   sw_restore()           at the stop: the four calls back
 *   sw_row(i, out, size)   gate.supply_wants_row(i): the probe's drain (SUPPLY_WANTS_ROW)
 *   sw_status(out, size)   gate.supply_wants_status(): at the stop (SUPPLY_WANTS_STOP)
 *   sw_ware_id_cap(...)    a ware's ID text; also determinism/scripts/loadout_order.h and
 *                          players/factions/research_owner.h */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_supply_wants       diagnostic, off: {from, to}
 *   native_gate_world_identities   needed (on by default): a row names the station by its portable key
 *   Stop reason: SW_STOP_REASON, when a site or a pinned block changed.
 *   Status: sw_status, one row; sw_row, one row per call. Tools parse their keys. */

/* ---- The four call sites ---- */

#define SW_SITES 4u
#define SW_TARGET 0x429ad0u /* U::Container::GetWantedSupplyOrders(container, list, a3, a4) */
#define SW_STOP_REASON 171u /* 170 is the UI lazy module's */
#define SW_RING 8192u /* rows kept */
#define SW_SHOWN 3u   /* wanted orders shown per row */
#define SW_STUB 0x20u /* bytes per stub on the page */
typedef void *(*sw_fn)(void *, void *, uint64_t, uint64_t);
static const struct {
    uint32_t site;
    const char *sha, *name;
} sw_sites[SW_SITES] = {
        {0x1e836fu, "95957f0fbcd1f620d94d0af57296d89a3b13a8d95bf0599088df93aa0e089b15", "ui"},
        {0x42ae87u, "2321311f49d10860431b17c8f67471eee8d8a88882480984c92b72695ca9085c", "trade"},
        {0x42b98au, "8a024b8182479b006466a38546a63cc634b8b575b188a910b73616efbc09542c", "listener"},
        {0x42bd9au, "1fc63596ec1f371e16e6a7dcaffd144d97647ae019ca1c3cd438c47814125732", "listener2"},
};

/* ---- State ---- */

/* One call. ready is the row's index once it is complete, -1 while it is written. */
typedef struct {
    volatile LONG64 ready;
    uint64_t tick, key, a3, a4;
    uint32_t count;
    int32_t amount[SW_SHOWN];
    char ware[SW_SHOWN][24];
    uint8_t site, klass, other;
} sw_row_t;
/* Set on the UI thread at arming and at the stop. The calling threads write rows and sw_rows, sw_failures
 * with interlocked operations; sw_calls is a plain count. */
static int sw_installed, sw_restored;
static unsigned sw_done; /* bit i: site i points at its stub */
static unsigned char *sw_page;
static sw_row_t *sw_ring;
static volatile LONG64 sw_rows, sw_failures;
static uint64_t sw_from, sw_to, sw_calls; /* the window in ticks; calls seen */
static const char *sw_stage = "idle";     /* the last step of arming, or why the check failed */
static sw_fn sw_native = NULL; /* tests substitute */
/* The call displacement at site i that reaches target. */
static int32_t sw_rel(unsigned i, const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(sw_sites[i].site) + 5));
}

/* ---- Ware IDs and the wanted list ---- */

/* The first MSVC std::string in the ware object (+0 .. +0x100) that reads as an identifier; "?" when none. */
static void sw_ware_id_cap(const void *ware, char *out, size_t room) {
    strcpy(out, "?");
    if (!ware) {
        return;
    }
    unsigned char obj[0x100];
    if (!read_local(ware, obj, sizeof(obj))) {
        return;
    }
    for (unsigned at = 0; at + 0x20 <= sizeof(obj); at += 8) {
        uint64_t size, cap;
        memcpy(&size, obj + at + 0x10, 8);
        memcpy(&cap, obj + at + 0x18, 8);
        if (size < 2 || size > 63 || cap < size || cap > 4096) {
            continue;
        }
        char text[64];
        const void *src = cap < 16 ? (const void *)(obj + at) : NULL;
        if (!src) {
            uint64_t p;
            memcpy(&p, obj + at, 8);
            src = (const void *)(uintptr_t)p;
        }
        if (cap < 16) {
            memcpy(text, src, (size_t)size);
        } else if (!read_local(src, text, (size_t)size)) {
            continue;
        }
        int ok = 1;
        for (uint64_t k = 0; k < size && ok; k++) {
            ok = (text[k] >= 'a' && text[k] <= 'z') || (text[k] >= '0' && text[k] <= '9') || text[k] == '_';
        }
        if (!ok) {
            continue;
        }
        size_t n = size < room - 1 ? (size_t)size : room - 1;
        memcpy(out, text, n);
        out[n] = 0;
        return;
    }
}
static void sw_ware_id(const void *ware, char *out) {
    sw_ware_id_cap(ware, out, 24);
}
/* One call's row, in an admitted frame of the window. */
static void sw_note(unsigned site, const void *container, const unsigned char *list, uint64_t a3,
                    uint64_t a4) {
    if (!sw_ring || !sw_to || !(stats.active && boot_phase == 3) || stats.issued < sw_from ||
        stats.issued > sw_to || !list) {
        return;
    }
    uint64_t runtime = 0, key = 0, capacity = 0, count = 0;
    unsigned klass = WORLD_KEY_NONE;
    if (container && read_local((const unsigned char *)container + 8, &runtime, 8) && runtime) {
        key = world_identity_key(runtime, &klass);
    }
    if (!read_local(list + 0x20, &capacity, 8) || !read_local(list + 0x28, &count, 8)) {
        return;
    }
    const unsigned char *data = list;
    /* a capacity of 2 keeps the entries inside the list itself */
    if (capacity != 2) {
        uint64_t p = 0;
        read_local(list, &p, 8);
        data = (const unsigned char *)(uintptr_t)p;
    }
    LONG64 index = InterlockedIncrement64(&sw_rows) - 1;
    sw_row_t *r = &sw_ring[(uint64_t)index % SW_RING];
    InterlockedExchange64(&r->ready, -1);
    memset(r->amount, 0, sizeof(r->amount));
    memset(r->ware, 0, sizeof(r->ware));
    r->tick = stats.issued;
    r->key = key;
    r->a3 = a3;
    r->a4 = a4;
    r->count = (uint32_t)count;
    r->site = (uint8_t)site;
    r->klass = (uint8_t)klass;
    r->other = GetCurrentThreadId() != ui_thread;
    for (unsigned k = 0; k < SW_SHOWN && k < count && data; k++) {
        const unsigned char *entry = data + 16u * k;
        uint64_t q = 0;
        uint32_t d = 0;
        if (!read_local(entry, &q, 8) || !read_local(entry + 8, &d, 4)) {
            break;
        }
        /* X4 masks each entry: amount with the dword at +8, ware with the entry's address */
        r->amount[k] = (int32_t)(((uint32_t)q & 0x7fffffffu) ^ d);
        sw_ware_id((const void *)(uintptr_t)(q ^ (uint64_t)(uintptr_t)entry), r->ware[k]);
    }
    InterlockedExchange64(&r->ready, index);
}

/* ---- The call wrapper ---- */

/* X4's own call first, then the row. */
static __attribute__((noinline)) void *sw_call(unsigned site, void *container, void *list, uint64_t a3,
                                               uint64_t a4) {
    sw_fn f = sw_native ? sw_native : (sw_fn)(void *)(X4P(SW_TARGET));
    void *result = f(container, list, a3, a4);
    ++sw_calls;
    sw_note(site, container, list, a3 & 0xff, a4 & 0xff);
    return result;
}
static void *sw_entry0(void *c, void *l, uint64_t a, uint64_t b) {
    return sw_call(0, c, l, a, b);
}
static void *sw_entry1(void *c, void *l, uint64_t a, uint64_t b) {
    return sw_call(1, c, l, a, b);
}
static void *sw_entry2(void *c, void *l, uint64_t a, uint64_t b) {
    return sw_call(2, c, l, a, b);
}
static void *sw_entry3(void *c, void *l, uint64_t a, uint64_t b) {
    return sw_call(3, c, l, a, b);
}
static const sw_fn sw_entries[SW_SITES] = {sw_entry0, sw_entry1, sw_entry2, sw_entry3};

/* ---- Stubs ---- */

/* jmp [rip]; abs64 entry */
static void sw_write_stub(unsigned char *p, unsigned site) {
    static const unsigned char code[6] = {0xff, 0x25, 0, 0, 0, 0};
    void *t = (void *)sw_entries[site];
    memcpy(p, code, 6);
    memcpy(p + 6, &t, 8);
}
static int sw_stub_ok(const unsigned char *p, unsigned site) {
    unsigned char want[14];
    sw_write_stub(want, site);
    return p && !memcmp(p, want, 14);
}

/* ---- Site state and pins ---- */

/* Site i: 0 calls X4's function, 1 calls its stub, -1 neither. */
static int sw_state(unsigned i) {
    unsigned char now[5];
    if (!read_local(X4P(sw_sites[i].site), now, 5) || now[0] != 0xe8) {
        return -1;
    }
    int32_t d;
    memcpy(&d, now + 1, 4);
    if (d == sw_rel(i, X4P(SW_TARGET))) {
        return 0;
    }
    if (sw_page && d == sw_rel(i, sw_page + SW_STUB * i)) {
        return 1;
    }
    return -1;
}
/* 1 when the 32 bytes around each call hash as pinned, with the original displacement put back. */
static int sw_pins(void) {
    for (unsigned i = 0; i < SW_SITES; i++) {
        unsigned char copy[0x20];
        if (sw_state(i) < 0 || !read_local(X4P(sw_sites[i].site) - 0x10, copy, sizeof(copy))) {
            return 0;
        }
        int32_t d = sw_rel(i, X4P(SW_TARGET));
        memcpy(copy + 0x11, &d, 4);
        if (!hash_ok(copy, sizeof(copy), sw_sites[i].sha)) {
            return 0;
        }
    }
    return 1;
}

/* ---- The stub page ---- */

/* A page within a call displacement's reach of all four sites. */
static unsigned char *sw_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(0x300000u)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int ok = 1;
            for (unsigned i = 0; i < SW_SITES && ok; i++) {
                intptr_t d = (intptr_t)p - (intptr_t)(X4P(sw_sites[i].site) + 5);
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

/* ---- Arming, checking, restoring ---- */

static int sw_cas(unsigned i, int32_t expected, int32_t value) {
    unsigned char e[4], v[4];
    memcpy(e, &expected, 4);
    memcpy(v, &value, 4);
    return view_cas_bytes(sw_sites[i].site + 1, e, v, 4);
}
static void sw_restore(void) {
    if (!sw_installed) {
        return;
    }
    for (unsigned i = 0; i < SW_SITES; i++) {
        if ((sw_done >> i) & 1u && sw_state(i) == 1 &&
            sw_cas(i, sw_rel(i, sw_page + SW_STUB * i), sw_rel(i, X4P(SW_TARGET)))) {
            sw_done &= ~(1u << i);
        }
    }
    if (!sw_done) {
        sw_installed = 0;
        sw_restored = 1;
    }
}
/* Before the first admitted frame, UI thread; a rerun with the same window is accepted. */
static int sw_arm(uint64_t from, uint64_t to) {
    if (sw_installed) {
        return stats.active && sw_from == from && sw_to == to;
    }
    if (from < 1 || to < from || to - from > 600) {
        sw_stage = "window";
        return 0;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    if (!world_identity_installed) {
        sw_stage = "needs";
        return 0;
    }
    for (unsigned i = 0; i < SW_SITES; i++) {
        if (sw_state(i) != 0) {
            sw_stage = "pins";
            return 0;
        }
    }
    if (!sw_pins()) {
        sw_stage = "pins";
        return 0;
    }
    if (!sw_ring) {
        sw_ring = VirtualAlloc(NULL, sizeof(sw_row_t) * SW_RING, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }
    if (!sw_page) {
        sw_page = sw_alloc_page();
    }
    if (!sw_ring || !sw_page) {
        sw_stage = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(sw_page, 0x1000, PAGE_READWRITE, &old)) {
        sw_stage = "page";
        return 0;
    }
    for (unsigned i = 0; i < SW_SITES; i++) {
        sw_write_stub(sw_page + SW_STUB * i, i);
    }
    if (!VirtualProtect(sw_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        sw_stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), sw_page, 0x1000);
    sw_from = from;
    sw_to = to;
    sw_rows = 0;
    sw_calls = 0;
    sw_failures = 0;
    sw_restored = 0;
    sw_installed = 1;
    for (unsigned i = 0; i < SW_SITES; i++) {
        if (!sw_cas(i, sw_rel(i, X4P(SW_TARGET)), sw_rel(i, sw_page + SW_STUB * i))) {
            sw_stage = "cas";
            sw_restore();
            sw_installed = 0;
            return 0;
        }
        sw_done |= 1u << i;
    }
    sw_stage = "armed";
    return 1;
}
static int sw_owned(void) {
    for (unsigned i = 0; i < SW_SITES; i++) {
        if ((sw_done >> i) & 1u && (sw_state(i) != 1 || !sw_stub_ok(sw_page + SW_STUB * i, i))) {
            return 0;
        }
    }
    return 1;
}
static int sw_check(void) {
    if (InterlockedCompareExchange64(&sw_failures, 0, 0)) {
        return 0;
    }
    const char *why = !sw_owned() ? "site_changed" : !sw_pins() ? "block_changed" : NULL;
    if (why) {
        sw_stage = why;
        InterlockedIncrement64(&sw_failures);
        return 0;
    }
    return 1;
}

/* ---- Rows and status ---- */

/* Row index of the ring; "evicted=1" when the ring has passed it, 0 when it is not written yet. */
static int sw_row(uint64_t index, char *out, size_t cap) {
    LONG64 count = InterlockedCompareExchange64(&sw_rows, 0, 0);
    status_row row = status_begin(out, cap);
    if (!sw_ring || (LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)SW_RING && index < (uint64_t)(count - (LONG64)SW_RING)) {
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    const sw_row_t *r = &sw_ring[index % SW_RING];
    if (InterlockedCompareExchange64((volatile LONG64 *)&r->ready, 0, 0) != (LONG64)index) {
        return 0;
    }
    static const char *const classes[3] = {"saved", "created", "none"};
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r->tick);
    status_text(&row, "site", sw_sites[r->site < SW_SITES ? r->site : 0].name);
    status_text(&row, "class", classes[r->klass < 3 ? r->klass : 2]);
    status_hex64(&row, "key", r->key);
    status_hex_u64(&row, "a3", r->a3);
    status_hex_u64(&row, "a4", r->a4);
    status_uint(&row, "count", r->count);
    status_key(&row, "wants");
    status_append_text(&row, r->ware[0][0] ? r->ware[0] : "-");
    status_append_text(&row, ":");
    status_append_int(&row, r->amount[0]);
    status_append_text(&row, ",");
    status_append_text(&row, r->ware[1][0] ? r->ware[1] : "-");
    status_append_text(&row, ":");
    status_append_int(&row, r->amount[1]);
    status_append_text(&row, ",");
    status_append_text(&row, r->ware[2][0] ? r->ware[2] : "-");
    status_append_text(&row, ":");
    status_append_int(&row, r->amount[2]);
    status_uint(&row, "other", r->other);
    return status_end(&row);
}
static int sw_status(char *out, size_t cap) {
    status_row row = status_begin(out, cap);
    status_int(&row, "installed", sw_installed);
    status_u64(&row, "frame", stats.issued);
    status_u64(&row, "calls", sw_calls);
    status_i64(&row, "rows", sw_rows);
    status_key(&row, "window");
    status_append_u64(&row, sw_from);
    status_append_text(&row, "-");
    status_append_u64(&row, sw_to);
    status_int(&row, "restored", sw_restored);
    status_text(&row, "stage", sw_stage);
    status_i64(&row, "failures", sw_failures);
    return status_end(&row);
}
