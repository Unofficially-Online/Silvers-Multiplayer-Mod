//! Gravidar shadow: the radar pass runs beside the pathing pass, and pathing reads every radar unit as it was at the
//! radar pass's publish (a copy taken on first read, first write or replace, kept in a side table for one window).
//! Rust: the window, the census, the stub page and X4's three sites, install, restore, ownership and the status
//! tail. Kept C (both builds): the side table, the hooks that use it, the lookup's entry and the verify.
//! History: docs/native/history/gravidar_shadow.md
mod c_api;
mod callers_count;
mod copies_filter;
mod shadow_install;
mod shadow_restore;
mod sites_compute;
mod sites_verify;
mod sites_write;
mod state;
mod status_write;
mod types;
mod window_set;

pub use state::STATE;
