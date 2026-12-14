/* UI faction, part: the claimed entries and X4's struct layouts. */

/* ---- Claims ---- */

/* What X4's function returns, and what the menu is answered at the capture. */
static const uifac_claim uifac_claims[] = {
        /* blacklists (menu_playerinfo.lua buttonBlacklistConfirm / Remove; menu_map.lua the behaviour panel) */
        {"CreateBlacklist2", "B", UIFAC_RET_ID, UIFAC_PRED_TOKEN, UIFAC_K_BLACKLIST, 0, -1},
        {"UpdateBlacklist2", "B", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_BLACKLIST, 0, -1},
        {"RemoveBlacklist", "r", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_BLACKLIST, 0, -1},
        {"SetPlayerBlacklistDefault", "rssb", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_BLACKLIST, 0, -1},
        {"SetControllableBlacklist", "Irsb", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_BLACKLIST, 0, 0},
        /* fight rules */
        {"CreateFightRule", "G", UIFAC_RET_ID, UIFAC_PRED_TOKEN, UIFAC_K_FIGHT, 0, -1},
        {"UpdateFightRule", "G", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_FIGHT, 0, -1},
        {"RemoveFightRule", "r", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_FIGHT, 0, -1},
        {"SetPlayerFightRuleDefault", "rsb", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_FIGHT, 0, -1},
        {"SetControllableFightRule", "Irsb", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_FIGHT, 0, 0},
        /* trade rules (the trade family applies existing ones to stations: SetContainerTradeRule) */
        {"CreateTradeRule", "T", UIFAC_RET_ID, UIFAC_PRED_TOKEN, UIFAC_K_TRADE, 0, -1},
        {"UpdateTradeRule", "T", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_TRADE, 0, -1},
        {"RemoveTradeRule", "r", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_TRADE, 0, -1},
        {"SetPlayerTradeRuleDefault", "rsb", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_TRADE, 0, -1},
        /* default responses to signals: the faction's (faction ID, purpose) and a controllable's override */
        {"SetDefaultResponseToSignalForFaction2", "sbsFs", UIFAC_RET_BOOL, UIFAC_PRED_TRUE, UIFAC_K_NONE, 0,
         -1},
        {"ResetDefaultResponseToSignalForFaction", "sFs", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 0,
         -1},
        {"SetDefaultResponseToSignalForControllable", "sbsI", UIFAC_RET_BOOL, UIFAC_PRED_TRUE, UIFAC_K_NONE,
         0, 3},
        {"ResetResponseToSignalForControllable", "sI", UIFAC_RET_BOOL, UIFAC_PRED_TRUE, UIFAC_K_NONE, 0, 1},
        /* faction-wide settings of the player information menu: by faction ID, or g_PlayerFaction's */
        {"SetFactionBuildMethod", "Fs", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 0, -1},
        {"SetFactionDefaultWeaponMode", "Fs", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 0, -1},
        {"SetPlayerFactionName", "s", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 0, -1},
        /* the player entity's settings (coop every slot; factions mode the player faction's slot only) */
        {"SetPlayerShipsWaitForPlayer", "b", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 1, -1},
        {"SetPlayerTaxiWaitsForPlayer", "b", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 1, -1},
        {"SetPlayerGlobalLoadoutLevel", "f", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 1, -1},
        {"SetPlayerTradeLoopCargoReservationSetting", "b", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 1,
         -1},
        {"SetPlayerIllegalWare", "sb", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 1, -1},
        {"SetPlayerLogo", "L", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 1, -1},
        {"SetPlayerPaintTheme", "s", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 1, -1},
        {"SetPlayerClothingTheme", "s", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 1, -1},
        /* station settings the trade family left refused (menu_station_overview.lua) and the behaviour panel's resupply level */
        {"UpdateSupplyOverrides", "IOn", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 0, 0},
        {"PauseProcessingModule", "Ib", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 0, 0},
        {"PauseProductionModule", "Ib", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 0, 0},
        {"SetDefensibleLoadoutLevel", "If", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 0, 0},
        /* a ship leaves its commander ("Remove Assignment" of the interact menu and of the map's subordinate list; the
         * default Wait order that follows is the queue family's). New claims go below: the claim's index goes over the wire. */
        {"RemoveCommander2", "I", UIFAC_RET_BOOL, UIFAC_PRED_TRUE, UIFAC_K_NONE, 0, 0},
        /* a wing's groups (the commander, the group 1..10): the role of the map's subordinate list and of the interact
         * menu's "Change assignment", the five switches of the behaviour page's subordinate rows; a fleet's name (the
         * map's rename of a fleet). The commander is the subject: the slot faction's own. */
        {"SetSubordinateGroupAssignment", "Iis", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 0, 0},
        {"SetSubordinateGroupAttackOnSight", "Iib", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 0, 0},
        {"SetSubordinateGroupDockAtCommander", "Iib", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 0, 0},
        {"SetSubordinateGroupReinforceFleet", "Iib", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 0, 0},
        {"SetSubordinateGroupRespondToDistressCalls", "Iib", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 0,
         0},
        {"SetSubordinateGroupResupplyAtFleet", "Iib", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 0, 0},
        {"SetFleetName", "Is", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 0, 0},
        /* "Mark as hostile" (the interact menu and the map, behind the user question menu): a relation boost of another
         * faction's object towards the slot's faction. The component is not the slot faction's: the Lua half's authority
         * check lets this claim's subject be anybody's (F.FOREIGN). */
        {"SetRelationBoostToFaction", "IFsffd", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 0, 0},
        /* The scripts consult these shared flags when a ship requests orders. */
        {"SetNotificationTypeEnabled", "sb", UIFAC_RET_VOID, UIFAC_PRED_VOID, UIFAC_K_NONE, 0, -1},
};

/* ---- The stock struct layouts ---- */

/* As menu_playerinfo.lua, helper.lua and menu_station_overview.lua declare them; the Lua half compares them
 * with ffi.offsetof at the arming. */
_Static_assert(sizeof(uifac_blacklist) == 72 && __builtin_offsetof(uifac_blacklist, nummacros) == 28 &&
                       __builtin_offsetof(uifac_blacklist, factions) == 48 &&
                       __builtin_offsetof(uifac_blacklist, hazardous) == 64,
               "BlacklistInfo2");
_Static_assert(sizeof(uifac_fsetting) == 24 && sizeof(uifac_fightrule) == 32 &&
                       __builtin_offsetof(uifac_fightrule, factions) == 24,
               "FightRuleInfo");
_Static_assert(sizeof(uifac_traderule) == 40 && __builtin_offsetof(uifac_traderule, iswhitelist) == 32,
               "TradeRuleInfo");
_Static_assert(sizeof(uifac_logo) == 24 && sizeof(uifac_supply) == 16, "UILogo, SupplyOverride");
