//! Mining near: is a latched view point within 50 km of the position an AI mining search asks about.
//! X4's search finds nothing for a miner while a camera is that near; region_camera's mining group asks here.
//! FLOAT: single precision, C's expressions in C's order (the build has no contraction). Entry points are called
//! by region_camera's rc_mining_near. History: docs/native/history/mining_near.md
mod c_api;
mod distance_compute;
mod types;
