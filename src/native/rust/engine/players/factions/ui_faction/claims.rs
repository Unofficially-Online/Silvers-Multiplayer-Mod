//! The claimed UI entries: what X4's function returns and what the menu is answered at the capture (C's
//! uifac_claims). The claim's index goes over the wire: new claims go at the end.
use super::types::{
    Claim, KIND_BLACKLIST as B, KIND_FIGHT as G, KIND_NONE as N, KIND_TRADE as T, PRED_TOKEN, PRED_TRUE,
    PRED_VOID, RET_BOOL, RET_ID, RET_VOID,
};

/// Claims in the table (UIFAC_CLAIMS).
pub const COUNT: usize = 43;

/// The table, in C's order.
pub const CLAIMS: [Claim; COUNT] = [
    // blacklists (menu_playerinfo.lua buttonBlacklistConfirm / Remove; menu_map.lua the behaviour panel)
    Claim::new(c"CreateBlacklist2", c"B", RET_ID, PRED_TOKEN, B, 0, -1),
    Claim::new(c"UpdateBlacklist2", c"B", RET_VOID, PRED_VOID, B, 0, -1),
    Claim::new(c"RemoveBlacklist", c"r", RET_VOID, PRED_VOID, B, 0, -1),
    Claim::new(c"SetPlayerBlacklistDefault", c"rssb", RET_VOID, PRED_VOID, B, 0, -1),
    Claim::new(c"SetControllableBlacklist", c"Irsb", RET_VOID, PRED_VOID, B, 0, 0),
    // fight rules
    Claim::new(c"CreateFightRule", c"G", RET_ID, PRED_TOKEN, G, 0, -1),
    Claim::new(c"UpdateFightRule", c"G", RET_VOID, PRED_VOID, G, 0, -1),
    Claim::new(c"RemoveFightRule", c"r", RET_VOID, PRED_VOID, G, 0, -1),
    Claim::new(c"SetPlayerFightRuleDefault", c"rsb", RET_VOID, PRED_VOID, G, 0, -1),
    Claim::new(c"SetControllableFightRule", c"Irsb", RET_VOID, PRED_VOID, G, 0, 0),
    // trade rules (the trade family applies existing ones to stations: SetContainerTradeRule)
    Claim::new(c"CreateTradeRule", c"T", RET_ID, PRED_TOKEN, T, 0, -1),
    Claim::new(c"UpdateTradeRule", c"T", RET_VOID, PRED_VOID, T, 0, -1),
    Claim::new(c"RemoveTradeRule", c"r", RET_VOID, PRED_VOID, T, 0, -1),
    Claim::new(c"SetPlayerTradeRuleDefault", c"rsb", RET_VOID, PRED_VOID, T, 0, -1),
    // default responses to signals: the faction's (faction ID, purpose) and a controllable's override
    Claim::new(c"SetDefaultResponseToSignalForFaction2", c"sbsFs", RET_BOOL, PRED_TRUE, N, 0, -1),
    Claim::new(c"ResetDefaultResponseToSignalForFaction", c"sFs", RET_VOID, PRED_VOID, N, 0, -1),
    Claim::new(c"SetDefaultResponseToSignalForControllable", c"sbsI", RET_BOOL, PRED_TRUE, N, 0, 3),
    Claim::new(c"ResetResponseToSignalForControllable", c"sI", RET_BOOL, PRED_TRUE, N, 0, 1),
    // faction-wide settings of the player information menu: by faction ID, or g_PlayerFaction's
    Claim::new(c"SetFactionBuildMethod", c"Fs", RET_VOID, PRED_VOID, N, 0, -1),
    Claim::new(c"SetFactionDefaultWeaponMode", c"Fs", RET_VOID, PRED_VOID, N, 0, -1),
    Claim::new(c"SetPlayerFactionName", c"s", RET_VOID, PRED_VOID, N, 0, -1),
    // the player entity's settings (coop every slot; factions mode the player faction's slot only)
    Claim::new(c"SetPlayerShipsWaitForPlayer", c"b", RET_VOID, PRED_VOID, N, 1, -1),
    Claim::new(c"SetPlayerTaxiWaitsForPlayer", c"b", RET_VOID, PRED_VOID, N, 1, -1),
    Claim::new(c"SetPlayerGlobalLoadoutLevel", c"f", RET_VOID, PRED_VOID, N, 1, -1),
    Claim::new(c"SetPlayerTradeLoopCargoReservationSetting", c"b", RET_VOID, PRED_VOID, N, 1, -1),
    Claim::new(c"SetPlayerIllegalWare", c"sb", RET_VOID, PRED_VOID, N, 1, -1),
    Claim::new(c"SetPlayerLogo", c"L", RET_VOID, PRED_VOID, N, 1, -1),
    Claim::new(c"SetPlayerPaintTheme", c"s", RET_VOID, PRED_VOID, N, 1, -1),
    Claim::new(c"SetPlayerClothingTheme", c"s", RET_VOID, PRED_VOID, N, 1, -1),
    // station settings the trade family left refused (menu_station_overview.lua) and the resupply level
    Claim::new(c"UpdateSupplyOverrides", c"IOn", RET_VOID, PRED_VOID, N, 0, 0),
    Claim::new(c"PauseProcessingModule", c"Ib", RET_VOID, PRED_VOID, N, 0, 0),
    Claim::new(c"PauseProductionModule", c"Ib", RET_VOID, PRED_VOID, N, 0, 0),
    Claim::new(c"SetDefensibleLoadoutLevel", c"If", RET_VOID, PRED_VOID, N, 0, 0),
    // a ship leaves its commander ("Remove Assignment"; the default Wait order that follows is the queue family's)
    Claim::new(c"RemoveCommander2", c"I", RET_BOOL, PRED_TRUE, N, 0, 0),
    // a wing's groups and a fleet's name; the commander is the subject: the slot faction's own
    Claim::new(c"SetSubordinateGroupAssignment", c"Iis", RET_VOID, PRED_VOID, N, 0, 0),
    Claim::new(c"SetSubordinateGroupAttackOnSight", c"Iib", RET_VOID, PRED_VOID, N, 0, 0),
    Claim::new(c"SetSubordinateGroupDockAtCommander", c"Iib", RET_VOID, PRED_VOID, N, 0, 0),
    Claim::new(c"SetSubordinateGroupReinforceFleet", c"Iib", RET_VOID, PRED_VOID, N, 0, 0),
    Claim::new(c"SetSubordinateGroupRespondToDistressCalls", c"Iib", RET_VOID, PRED_VOID, N, 0, 0),
    Claim::new(c"SetSubordinateGroupResupplyAtFleet", c"Iib", RET_VOID, PRED_VOID, N, 0, 0),
    Claim::new(c"SetFleetName", c"Is", RET_VOID, PRED_VOID, N, 0, 0),
    // "Mark as hostile": a relation boost of another faction's object towards the slot's faction (F.FOREIGN)
    Claim::new(c"SetRelationBoostToFaction", c"IFsffd", RET_VOID, PRED_VOID, N, 0, 0),
    Claim::new(c"SetNotificationTypeEnabled", c"sb", RET_VOID, PRED_VOID, N, 0, -1),
];
