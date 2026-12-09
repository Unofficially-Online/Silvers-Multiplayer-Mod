/* UI trade, part: the hooked exports with their argument specs, the Lua globals, the pinned
 * functions; the state; the switch and the failure; the pin check at arming. */

/* ---- The hooked exports and the pins ---- */

#include "presentation/ui/menus/ui_trade/c_shared.h" /* specs, pins, the hooks' entries: C in both builds */
static int uitrade_installed, uitrade_restored = 1, uitrade_pins_checked;
static const char *uitrade_stage = "off", *uitrade_why_text = "-";
static unsigned char *uitrade_page;
static unsigned char uitrade_patched[UITRADE_HOOKS][5];
static void *uitrade_tramp[UITRADE_HOOKS]; /* the trampolines (tests: stand-ins) */
/* Test seams: X4's owner, account resolver and account constructor when set. */
static void *(*uitrade_owner_fn)(void *object); /* tests: the owner */
static void *(*uitrade_account_fn)(void *handle); /* tests: the resolver */
static void *(*uitrade_new_account_fn)(void); /* tests: a constructed account (+8 = its handle) */
/* Accounts made for pool factions: the frame thread, in the probe's frame. */
static int64_t uitrade_accounts_made;
/* Counters of the status row: interlocked. */
static volatile LONG64 uitrade_captured, uitrade_passed, uitrade_refused, uitrade_runs, uitrade_skipped,
        uitrade_scopes, uitrade_scope_same, uitrade_scope_refused;
/* The faction scope: the frame thread, during an apply only. */
static int uitrade_scope_open;
static void *uitrade_scope_saved, *uitrade_scope_faction;
static unsigned uitrade_scope_slot;

/* ---- Switch and failure ---- */

/* The trade family is on in this session. */
static int uitrade_wanted(void) {
    return uirep_armed && (uirep_families & UIREP_FAMILY_TRADE);
}
/* The first failure's reason stays; the stage says failed. */
static int uitrade_fail(const char *why) {
    uitrade_stage = "failed";
    if (!strcmp(uitrade_why_text, "-")) {
        uitrade_why_text = why;
    }
    return 0;
}

/* ---- Pins ---- */

#include "presentation/ui/menus/ui_trade/c_kept.h" /* the guard table walk, g_PlayerFaction: C always */
/* 1 when every export, Lua global and money-walk function is the pinned one; checked once. */
static int uitrade_pins(void) {
    if (!uitrade_pins_checked) {
        int ok = 1;
        for (unsigned i = 0; ok && i < UITRADE_HOOKS; i++) {
            const uiguard_entry *e = uitrade_lookup(uitrade_defs[i].name, UIGUARD_FFI);
            if (!(ok = uitrade_entry_ok(e))) {
                pin_failed_rva = e ? e->rva : 0;
            }
            uitrade_entry[i] = ok ? e : NULL;
        }
        for (unsigned i = 0; ok && i < UITRADE_LUA_NAMES; i++) {
            const uiguard_entry *e = uitrade_lookup(uitrade_lua_names[i], UIGUARD_LUA);
            if (!(ok = uitrade_entry_ok(e))) {
                pin_failed_rva = e ? e->rva : 0;
            }
        }
        for (unsigned i = 0; ok && i < uitrade_pin_count; i++) {
            if (!(ok = hash_ok(X4P(uitrade_pin_tab[i].rva), uitrade_pin_tab[i].size,
                               uitrade_pin_tab[i].sha))) {
                pin_failed_rva = uitrade_pin_tab[i].rva;
            }
        }
        /* The owner every slot ship answers: its vtable slot 708 is the pinned GetTrueOwner. */
        if (ok && uitrade_pin_count) {
            unsigned char *slot = NULL;
            memcpy(&slot, X4P(UITRADE_SHIP_VTABLE) + 8u * UITRADE_OWNER_SLOT, 8);
            if (!(ok = slot == X4P(UITRADE_GET_TRUE_OWNER))) {
                pin_failed_rva = UITRADE_SHIP_VTABLE;
            }
        }
        uitrade_pins_checked = ok ? 1 : -1;
    }
    return uitrade_pins_checked == 1;
}
