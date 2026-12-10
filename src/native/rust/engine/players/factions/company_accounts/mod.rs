//! Company accounts: a player's own company keeps its ships' income, as player 1's does (factions mode). X4 asks
//! "is the owner the player faction" at three places (a container's owner update, its account's hand-over, the
//! surplus hand-over after a sale); each owner call is rewritten to call ours, which answers X4's player faction
//! when the owner is a player's own faction, and the load after it that names the money's destination calls a stub
//! that loads that owner instead. SIMULATION-AFFECTING: money and accounts (saves, the world hash); the answer
//! depends on the owner alone, the same on every PC.
//! History: docs/native/history/company_accounts.md
mod accounts_arm;
mod c_api;
mod lua_export;
mod owner_resolve;
mod sites_install;
mod sites_verify;
mod state;
mod status_write;
mod types;
