//! Coalesce wide-list applications or temporarily sort zone groups for the gated radar pass.
//! The scan worker owns pending lists. MoveWorker owns the sort, plans and inverse permutations.
//! History in docs/native/history/gravidar_wide.md.
mod c_api;
mod entries_find;
mod groups_move;
mod keys_order;
mod lists_apply;
mod lua_export;
mod plans_cache;
mod publish_run;
mod site_install;
mod sort_settle;
mod state;
mod status_write;
mod types;
mod x4_needs;
