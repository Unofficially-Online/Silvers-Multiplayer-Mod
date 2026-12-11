//! Bullet cadence: every bullet is hit-tested in every frame, independent of the camera. X4 tests a bullet every
//! frame only near the camera; 'every' turns UpdateFlight's one jne into a jmp (the near path for every bullet).
//! Both modes count the tests per frame, fixture-gun bullets and others apart. On in every session:
//! native_gate_bullet_cadence = 'every' (needs native_gate_bullet_rng). Stop 94 when the site or its block
//! changes or the bullet module is gone. History: docs/native/history/bullet_cadence.md
mod c_api;
mod camera_write;
mod dll_find;
mod lua_export;
mod module_arm;
mod module_verify;
mod moves_count;
mod patch_restore;
mod pins_verify;
mod site_read;
mod state;
mod status_write;
mod types;
