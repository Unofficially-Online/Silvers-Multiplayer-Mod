/* UI trade, part: the hooked exports with their argument specs, the Lua globals, the pinned
 * functions; the state; the switch and the failure; the pin check at arming. */

/* ---- The hooked exports and the pins ---- */

/* The FFI exports, named as ffi.cdef and the guard table know them, and their arguments: I a UniverseID, the
 * subject, always the first; u a TradeRuleID (int32); s a string; z a string or NULL; b a bool; i an int32;
 * f a float in xmm1. */
static const struct {
    const char *name, *spec;
} uitrade_defs[UITRADE_HOOKS] = {{"SetContainerTradeRule", "Iuszb"},
                                 {"SetContainerWareIsBuyable", "Isb"},
                                 {"SetContainerWareIsSellable", "Isb"},
                                 {"SetContainerBuyLimitOverride", "Isi"},
                                 {"SetContainerSellLimitOverride", "Isi"},
                                 {"ClearContainerBuyLimitOverride", "Is"},
                                 {"ClearContainerSellLimitOverride", "Is"},
                                 {"AddTradeWare", "Is"},
                                 {"RemoveTradeWare", "Is"},
                                 {"SetContainerGlobalPriceFactor", "If"},
                                 {"SetContainerBuildPriceFactor", "If"},
                                 {"SetContainerBuildMethod", "Is"},
                                 {"SetContainerWorkforceFillCapacity", "Ib"},
                                 {"SetSupplyManual", "Isb"},
                                 {"SetShipTradeLoopCargoReservationOverride", "Ib"},
                                 {"RemoveShipTradeLoopCargoReservationOverride", "I"},
                                 {"UpdateProductionTradeOffers", "I"}};
/* The Lua C globals the Lua half wraps by name: the guard leaves them to this family too (their pins are
 * checked here). */
static const char *const uitrade_lua_names[] = {"AddTradeToShipQueue",
                                                "TransferPlayerMoneyTo",
                                                "TransferMoneyToPlayer",
                                                "SetContainerWarePriceOverride",
                                                "ClearContainerWarePriceOverride",
                                                "SetContainerStockLimitOverride",
                                                "ClearContainerStockLimitOverride",
                                                "SetMinBudget",
                                                "SetMaxBudget",
                                                "SetVirtualCargoMode"};
/* What the money model and the faction scope rely on: GetPlayerMoney's account walk, the handle resolver,
 * TransferPlayerMoneyTo's cores that read g_PlayerFaction, the faction's AddMoney, AddPlayerMoney,
 * GetTrueOwner. */
static const uitrade_pin uitrade_pin_table[] = {
        {0x288080u, 0x95,
         "777ca5a7bf111c37735f9af2d912859832a185d91e6c16119c9c471ea7d662a3"}, /* Lua GetPlayerMoney */
        {UITRADE_ACCOUNT_OF, 0xb3, "7cb7fe44dd2e4c1730bcdf14b1cf9f67c8d600d4764d6a2762b92b41d302c2b0"},
        {0x9f9be0u, 0x44,
         "fef31de40ad7b53f0ccccab49cbfa63a6af371bd9cbe182122ce6606268e2771"}, /* player faction -> container */
        {0x9f9c30u, 0x3e,
         "2bd70ef42d4a39f7fccdb671e1ff2f84fdc91a22af89c9a86ee74d4e2e26ce15"}, /* the same with a reason */
        {0x9dc550u, 0x9a,
         "d3ea64a723c5c5da1769beec18bb628842dfc3c8fc822fa62a794bf305454b14"}, /* FactionClass::AddMoney */
        {0x1762d0u, 0x2d,
         "111ec3e7e466d9d89336185fe1728fc75a2334c208e60098117590858e911586"}, /* AddPlayerMoney */
        {UITRADE_GET_TRUE_OWNER_PIN, 0x8,
         "7900022f876803a52ef0ebfca5f0f9ae79603c127b6ad4a32bc834758e27be53"}, /* GetTrueOwner: +0x348 */
        {UITRADE_ACCOUNT_NEW, 0x71,
         "d2c1da7531926ab1645fe1c8021ecfac8038aee5784a4b852939b4cf5c948c53"}, /* AccountClass constructor */
        {UITRADE_CONTAINER_ACCOUNT, 0x5d,
         "5fccfe8ff04baf3388701740e57c8f05ca02ff0b8ccc4c7cb9bab2ec6bda29e1"}, /* the pattern: a container's account */
        {UITRADE_ALLOCATE, 0x20,
         "2a99fd70a96b13fd197eb6fa60330ed30fb76e9d2567c07403d762064bb8f162"}, /* SMem::Allocate */
        {UITRADE_DUMMY_BALANCE, 0x10,
         "9f015d5b98167c4c2ab4a76da141af2a68998fc089bc2f40e6f4a6cad700639a"}, /* DummyAccount's getter */
};

/* ---- State ---- */

/* The pins and the hooks: the UI thread at arming, the frame thread in the pass and at the stop. */
static const uitrade_pin *uitrade_pin_tab = uitrade_pin_table; /* tests: stand-ins without the money walk */
static unsigned uitrade_pin_count = UITRADE_PIN_COUNT;
static const uiguard_entry *uitrade_entry[UITRADE_HOOKS];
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

/* The guard table's entry of this name and kind (FFI or Lua, group trade, covered by this family); NULL
 * none. */
static const uiguard_entry *uitrade_lookup(const char *name, unsigned char kind) {
    for (unsigned i = 0; i < uiguard_count; i++) {
        if (uiguard_tab[i].kind == kind && !strcmp(uiguard_tab[i].name, name)) {
            return &uiguard_tab[i];
        }
    }
    return NULL;
}
/* An entry this family can hook: a plain prefix of 5 to 16 bytes, as pinned. */
static int uitrade_entry_ok(const uiguard_entry *e) {
    return e && e->group == UIGUARD_G_TRADE && (e->covered & UIREP_FAMILY_TRADE) && e->prefix >= 5 &&
           e->prefix <= 16 && !e->tail && !e->rip[0] && !e->rip[1] && !e->jcc_len &&
           !memcmp(X4P(e->rva), UIGUARD_BYTES(e), e->prefix) && hash_ok(X4P(e->rva), e->pin, e->sha);
}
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
