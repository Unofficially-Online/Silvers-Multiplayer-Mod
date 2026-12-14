/* UI trade, part kept in C in both builds: the hooked exports' specs, the Lua globals, the pinned
 * functions, the pin seams and the hooks' guard table entries (presentation/ui/menus/tests/test_ui_trade.h
 * reads and sets them; uitrade_entry holds ui_guard's uiguard_entry pointers). C owns them while the
 * module is in Rust too. */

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
