//! Body mass: a census of ships' second physics bodies against Jolt's mass fallback (diagnostic, read only).
//! A second body made while its compound is empty gets Jolt's sphere fallback: inverse inertia 2.5 times the
//! inverse mass, identity rotation. Turn on: native_gate_body_diag (off by default; BODY1_MASS_CENSUS rows).
//! Limits: bit-exact words, not float equality. The Linux gate keeps the C module. History:
//! docs/native/history/body_mass.md
mod c_api;
mod census_count;
mod lua_export;
mod types;
