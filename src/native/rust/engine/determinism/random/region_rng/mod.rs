//! Region RNG: a hazard region's Move draws from a word keyed by tick, the region's saved ID and an ordinal, so
//! a damage field's next pass is the same on every client; the caller's word is put back after. The field walk
//! (rows and status only) is remembered per region. The Move hook X4 calls through the vtable slot, the pins
//! and the slot check stay C (c_kept.h). C: determinism/random/region_rng.h; card
//! RESHAPE/inventory/port/cards/determinism-random-region_rng.md.
pub mod c_api;
mod changed_fields;
mod fields_walk;
mod lua_export;
mod ordinals_count;
mod passes_record;
mod scope_run;
mod session_arm;
mod state;
mod status_write;
mod types;
