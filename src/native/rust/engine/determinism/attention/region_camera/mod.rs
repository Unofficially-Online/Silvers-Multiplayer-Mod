//! Region camera: X4 builds asteroids, mass traffic, effects, highway frames and physics scenes around the local
//! camera, so two PCs would build different worlds. The module patches X4's code so those reads see stand-in
//! cameras at the latched view points (one per sector with a player). Ported PART BY PART: the parts below are Rust,
//! the others stay C behind region_camera_parts.h and reach the Rust state by its C names (rust.h); the Rust parts
//! reach the C parts' state through c_api.rs's imports. History: docs/native/history/region_camera.md
mod ancestors_find;
mod c_api;
mod controllable_resolve;
mod effect_camera_resolve;
mod effect_rows_log;
mod highway;
mod mining_near_resolve;
mod near;
mod object_standin_resolve;
mod passes_check;
mod pick_rows_log;
mod policy_thunks_write;
mod pose_resolve;
mod poses_latch;
mod region_ancestors_resolve;
mod region_position_get;
mod shape;
mod slots_locate;
mod stand_ins_resolve;
mod standin_answers_get;
mod standin_camera_write;
mod state;
mod traffic_activation_log;
mod traffic_camera_resolve;
mod transform_compute;
mod transform_get;
mod types;
mod world_watch;
mod zone_tests_filter;
