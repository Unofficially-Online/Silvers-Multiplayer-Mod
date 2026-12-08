/* HUD weapons: every player's HUD weapon panel shows its active groups' weapons as selected, as X4 does.
 * X4's panel asks each weapon's shoot controller whether it is active, and in a session the guns carry the
 * gate's own controller (the lease that fires them on every client), so every weapon showed grey.
 * The panel's eight calls of the two tests go through this module: a no becomes X4's own active-group rule.
 * Turn on: native_gate_hud_weapons (on in every session; needs native_gate_pilot_fire). Stop 248.
 * Limits: presentation only, UI thread only; no Linux twin.
 * History: docs/native/history/hud_weapons.md */

/* Entry points (callers in core/gate.c; the Lua surface is presentation/ui/lua/hud_weapons_lua.h).
 *   hudw_arm()                       gate.hud_weapons: in a session (UI thread); a rerun after a UI reload: 1
 *   hudw_primary(w), hudw_secondary(w)
 *                                    called by X4: the eight redirected calls in the UI's five weapon readers
 *   hudw_check()                     every gate tick: a site lost stops the gate with HUDW_STOP_REASON
 *   hudw_uninstall()                 at the stop: X4's calls back
 *   hudw_status(out, capacity)       gate.hud_weapons_status: HUD_WEAPONS_STATUS and HUD_WEAPONS_STOP */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_hud_weapons   default on; needs native_gate_pilot_fire */

/* ---- X4's facts ---- */

#define HUDW_STOP_REASON 248u
/* the weapon's primary active test: controller class 5, or class 6 with +0xa1 */
#define HUDW_PRIMARY 0x81d530u
#define HUDW_SECONDARY 0x81d590u /* the secondary one: class 6 with +0xa2 */
#define HUDW_CONTROLLER 0x318u /* the weapon's shoot controller */
#define HUDW_PLAYER_VTABLE 0x2b7d1a8u /* U::PlayerShootController: its flags are X4's own answer */
#define HUDW_ID 0x08u /* a component's UniverseID */
#define HUDW_GROUPS 0x638u /* the ship's primary groups (vectors of UniverseIDs, 0x18 each) */
#define HUDW_ACTIVE 0x668u /* ... the active one (int32, < 0 none) */
#define HUDW_GROUPS2 0x650u /* the secondary groups */
#define HUDW_ACTIVE2 0x66cu
#define HUDW_UNIVERSE 0x3d198f8u /* g_Universe: +0x230 X4's player */
#define HUDW_PLAYER 0x230u
#define HUDW_PARENT 0x70u
#define HUDW_IS_CLASS 0x11e8u /* component vtable: of class? (this, class) */
#define HUDW_SHIP_CLASS 0x75u /* the readers' occupied ship: the player's first parent of this class */
#define HUDW_DEPTH 16u
#define HUDW_PAGE 0x1000u
#define HUDW_SITES 8u
static const struct {
    unsigned rva, target;
    const char *reader;
} hudw_sites[HUDW_SITES] = {
        {0xb0607fu, HUDW_PRIMARY, "GetPrimaryWeapon"},    {0xb06c9fu, HUDW_SECONDARY, "GetSecondaryWeapon"},
        {0xb07fd9u, HUDW_SECONDARY, "GetWeaponDetails"},  {0xb07fe0u, HUDW_PRIMARY, "GetWeaponDetails"},
        {0xb08479u, HUDW_SECONDARY, "GetWeaponDetails2"}, {0xb08480u, HUDW_PRIMARY, "GetWeaponDetails2"},
        {0xb08949u, HUDW_SECONDARY, "GetWeaponDetails3"}, {0xb08950u, HUDW_PRIMARY, "GetWeaponDetails3"}};
static const struct {
    unsigned rva, size;
    const char *sha;
} hudw_pins_list[] = {
        {HUDW_PRIMARY, 0x5fu, "369b33693045fe9914da4c91804955073a2725acb7ae048b952e685803fb9e8d"},
        {HUDW_SECONDARY, 0x44u, "d47bf016074ff9fb79ca3549380b57e2c6a02f19d0f2d5d04ccbe245b716e7dd"},
        {0xb087c4u, 0x5du,
         "274caa843980f5b1508d3f9faa78f2ea81f1d7d25962ccf73d2ff63b0a3bbcdb"}, /* GetWeaponDetails3: the ship walk */
        {0x4e4800u, 0x49u,
         "65fe5f9eeae964f687317af978ed99b3cf38d0d012abdfe1f213513b5f7a3e1c"}, /* the active primary group */
        {0x4e4850u, 0x49u,
         "32ca6f8c65b4f8e6b63335ef6847647e672a4689d4a9872812de0ce0f0cc0338"}}; /* the active secondary group */
#define HUDW_PIN_COUNT (sizeof(hudw_pins_list) / sizeof(*hudw_pins_list))
typedef unsigned char (*hudw_test_fn)(void *);

/* ---- State ---- */

/* The hook: the UI thread at arming, the main thread at the check and the stop. */
static int hudw_armed, hudw_installed;
static const char *hudw_why = "-", *hudw_check_why = "-";
static unsigned char *hudw_page;
static unsigned char hudw_patched[HUDW_SITES][5];
static struct {
    hudw_test_fn primary, secondary;
} hudw_fn; /* X4's (hudw_pins), or a test's */
static unsigned char *(*hudw_ship_test)(void); /* tests: in place of the universe's player and its walk */
static int hudw_thread_any; /* tests: any thread asks */
/* The readers' counters: the UI thread (interlocked). */
static volatile LONG64 hudw_asks, hudw_yes, hudw_own, hudw_answered[2], hudw_unlisted, hudw_no_ship,
        hudw_elsewhere, hudw_slots[PILOT_SLOTS + 1];

/* ---- The occupied ship and its groups ---- */

static unsigned char *hudw_load(const unsigned char *at) {
    unsigned char *p = NULL;
    return at && read_local(at, &p, 8) ? p : NULL;
}
/* X4's player's occupied ship as the readers find it: the universe's player, up its parents to the first of
 * class HUDW_SHIP_CLASS. */
static unsigned char *hudw_player_ship(void) {
    if (hudw_ship_test) {
        return hudw_ship_test();
    }
    unsigned char *universe = hudw_load(X4P(HUDW_UNIVERSE)),
                  *player = universe ? hudw_load(universe + HUDW_PLAYER) : NULL;
    unsigned char *p = player ? hudw_load(player + HUDW_PARENT) : NULL;
    for (unsigned depth = 0; p && depth < HUDW_DEPTH; depth++) {
        unsigned char *vtable = hudw_load(p), *of_class = vtable ? hudw_load(vtable + HUDW_IS_CLASS) : NULL;
        if (!of_class) {
            return NULL;
        }
        if (((unsigned char (*)(void *, unsigned))(void *)of_class)(p, HUDW_SHIP_CLASS)) {
            return p;
        }
        unsigned char *up = hudw_load(p + HUDW_PARENT);
        if (up == p) {
            return NULL;
        }
        p = up;
    }
    return NULL;
}
/* Is the ID in the ship's active group (0x4e4800 / 0x4e4850's vector)? */
static int hudw_listed(const unsigned char *ship, unsigned groups_at, unsigned active_at, uint64_t id) {
    unsigned char *groups[2] = {NULL, NULL}, *ids[2] = {NULL, NULL};
    int32_t active = -1;
    if (!id || !ship || !read_local(ship + groups_at, groups, 16) ||
        !read_local(ship + active_at, &active, 4) || active < 0 || !groups[0] || groups[1] < groups[0] ||
        (size_t)(groups[1] - groups[0]) % 0x18u ||
        (size_t)active >= (size_t)(groups[1] - groups[0]) / 0x18u ||
        !read_local(groups[0] + (size_t)active * 0x18u, ids, 16) || !ids[0] || ids[1] < ids[0] ||
        (size_t)(ids[1] - ids[0]) % 8u) {
        return 0;
    }
    for (unsigned char *at = ids[0]; at < ids[1]; at += 8) {
        uint64_t listed = 0;
        if (read_local(at, &listed, 8) && listed == id) {
            return 1;
        }
    }
    return 0;
}

/* ---- The rule ---- */

/* X4's answer x4 for the weapon, or X4's group rule for a no under another controller than X4's player one.
 */
static unsigned char hudw_rule(unsigned char *weapon, int secondary, unsigned char x4) {
    InterlockedIncrement64(&hudw_asks);
    if (x4) {
        InterlockedIncrement64(&hudw_yes);
        return x4;
    }
    if (!hudw_installed || !weapon) {
        return x4;
    }
    if (!hudw_thread_any && GetCurrentThreadId() != ui_thread) {
        InterlockedIncrement64(&hudw_elsewhere);
        return x4;
    }
    unsigned char *controller = hudw_load(weapon + HUDW_CONTROLLER),
                  *vtable = controller ? hudw_load(controller) : NULL;
    if (vtable == X4P(HUDW_PLAYER_VTABLE)) {
        InterlockedIncrement64(&hudw_own);
        return x4;
    } /* X4's own flags */
    unsigned char *ship = hudw_player_ship();
    if (!ship) {
        InterlockedIncrement64(&hudw_no_ship);
        return x4;
    }
    uint64_t id = 0;
    if (!read_local(weapon + HUDW_ID, &id, 8) || !hudw_listed(ship, secondary ? HUDW_GROUPS2 : HUDW_GROUPS,
                                                              secondary ? HUDW_ACTIVE2 : HUDW_ACTIVE, id)) {
        InterlockedIncrement64(&hudw_unlisted);
        return x4;
    }
    InterlockedIncrement64(&hudw_answered[secondary != 0]);
    const unsigned own = pstk_capture_slot;
    InterlockedIncrement64(&hudw_slots[own <= PILOT_SLOTS ? own : 0]);
    return 1;
}
static unsigned char hudw_primary(void *weapon) {
    return hudw_rule((unsigned char *)weapon, 0, hudw_fn.primary(weapon));
}
static unsigned char hudw_secondary(void *weapon) {
    return hudw_rule((unsigned char *)weapon, 1, hudw_fn.secondary(weapon));
}

/* ---- The trampolines and the sites ---- */

/* The page: two trampolines, jmp [rip]; abs64 (hudw_primary at +0, hudw_secondary at +0x20). */
static void hudw_write_trampolines(unsigned char *p) {
    static const unsigned char jmp[6] = {0xff, 0x25, 0, 0, 0, 0};
    void *t[2] = {(void *)hudw_primary, (void *)hudw_secondary};
    for (unsigned i = 0; i < 2; i++) {
        memcpy(p + i * 0x20u, jmp, 6);
        memcpy(p + i * 0x20u + 6, &t[i], 8);
    }
}
static unsigned char *hudw_trampoline(unsigned target) {
    return hudw_page + (target == HUDW_SECONDARY ? 0x20u : 0u);
}
static void hudw_call(unsigned rva, const unsigned char *to, unsigned char out[5]) {
    const int32_t rel = (int32_t)((intptr_t)to - (intptr_t)(X4P(rva) + 5));
    out[0] = 0xe8;
    memcpy(out + 1, &rel, 4);
}
static int hudw_pins(void) {
    for (unsigned i = 0; i < HUDW_PIN_COUNT; i++) {
        if (!hash_ok(X4P(hudw_pins_list[i].rva), hudw_pins_list[i].size, hudw_pins_list[i].sha)) {
            pin_failed_rva = hudw_pins_list[i].rva;
            return 0;
        }
    }
    for (unsigned i = 0; i < HUDW_SITES; i++) {
        unsigned char want[5], now[5];
        hudw_call(hudw_sites[i].rva, X4P(hudw_sites[i].target), want);
        if (!read_local(X4P(hudw_sites[i].rva), now, 5) || memcmp(now, want, 5)) {
            pin_failed_rva = hudw_sites[i].rva;
            return 0;
        }
    }
    hudw_fn.primary = (hudw_test_fn)(void *)(X4P(HUDW_PRIMARY));
    hudw_fn.secondary = (hudw_test_fn)(void *)(X4P(HUDW_SECONDARY));
    return 1;
}
static unsigned char *hudw_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(hudw_sites[0].rva)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), HUDW_PAGE,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int reach = 1;
            for (unsigned i = 0; i < HUDW_SITES; i++) {
                const intptr_t d = (intptr_t)p - (intptr_t)(X4P(hudw_sites[i].rva) + 5);
                if (!(d > INT32_MIN + 0x10000 && d < INT32_MAX - 0x10000)) {
                    reach = 0;
                }
            }
            if (reach) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static void hudw_uninstall(void);
/* The trampolines and the eight sites (CAS of each call). 0 refused: nothing left written. */
static int hudw_install(void) {
    if (hudw_installed) {
        return 1;
    }
    if (!hudw_page) {
        hudw_page = hudw_alloc_page();
    }
    if (!hudw_page) {
        hudw_why = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(hudw_page, HUDW_PAGE, PAGE_READWRITE, &old)) {
        hudw_why = "page";
        return 0;
    }
    memset(hudw_page, 0xcc, 0x40);
    hudw_write_trampolines(hudw_page);
    if (!VirtualProtect(hudw_page, HUDW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        hudw_why = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), hudw_page, HUDW_PAGE);
    hudw_installed = 1; /* before the sites: a reader that reaches one already answers */
    for (unsigned i = 0; i < HUDW_SITES; i++) {
        unsigned char original[5];
        hudw_call(hudw_sites[i].rva, X4P(hudw_sites[i].target), original);
        hudw_call(hudw_sites[i].rva, hudw_trampoline(hudw_sites[i].target), hudw_patched[i]);
        if (!view_cas_bytes(hudw_sites[i].rva, original, hudw_patched[i], 5)) {
            for (unsigned j = 0; j < i; j++) {
                unsigned char back[5];
                hudw_call(hudw_sites[j].rva, X4P(hudw_sites[j].target), back);
                (void)view_cas_bytes(hudw_sites[j].rva, hudw_patched[j], back, 5);
            }
            hudw_installed = 0;
            hudw_why = "site";
            return 0;
        }
    }
    return 1;
}
static void hudw_uninstall(void) {
    if (!hudw_installed) {
        return;
    }
    hudw_installed = 0; /* the rule answers X4's from here on */
    for (unsigned i = 0; i < HUDW_SITES; i++) {
        unsigned char original[5];
        hudw_call(hudw_sites[i].rva, X4P(hudw_sites[i].target), original);
        if (!view_cas_bytes(hudw_sites[i].rva, hudw_patched[i], original, 5)) {
            hudw_why = "restore";
        }
    }
}
/* Every gate tick (core/gate.c, stop HUDW_STOP_REASON). */
static int hudw_check(void) {
    if (!hudw_installed) {
        return 1;
    }
    for (unsigned i = 0; i < HUDW_SITES; i++) {
        unsigned char now[5];
        if (!read_local(X4P(hudw_sites[i].rva), now, 5) || memcmp(now, hudw_patched[i], 5)) {
            if (!strcmp(hudw_check_why, "-")) {
                hudw_check_why = "site_lost";
            }
            return 0;
        }
    }
    return 1;
}

/* ---- Arming and status ---- */

/* gate.hud_weapons(): in a session, on the UI thread; 1 armed (an identical rerun after a UI reload too). */
static int hudw_arm(void) {
    if (hudw_installed) {
        return 1;
    }
    if (!stats.active || GetCurrentThreadId() != ui_thread) {
        hudw_why = "late";
        return 0;
    }
    if (!hudw_pins()) {
        hudw_why = "pins";
        return 0;
    }
    if (!hudw_install()) {
        return 0;
    }
    hudw_armed = 1;
    hudw_why = "armed";
    return 1;
}
static int hudw_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", hudw_installed);
    status_text(&row, "why", hudw_why);
    status_text(&row, "check", hudw_check_why);
    status_i64(&row, "asks", hudw_asks);
    status_i64(&row, "yes", hudw_yes);
    status_i64(&row, "own", hudw_own);
    status_key(&row, "answered");
    status_append_i64(&row, hudw_answered[0]);
    status_append_text(&row, "/");
    status_append_i64(&row, hudw_answered[1]);
    status_i64(&row, "unlisted", hudw_unlisted);
    status_i64(&row, "no_ship", hudw_no_ship);
    status_i64(&row, "elsewhere", hudw_elsewhere);
    status_key(&row, "slots");
    for (unsigned k = 1; status_fits(&row) && k <= PILOT_SLOTS; k++) {
        status_append_text(&row, k > 1 ? "/" : "");
        status_append_i64(&row, hudw_slots[k]);
    }
    return status_end(&row);
}
