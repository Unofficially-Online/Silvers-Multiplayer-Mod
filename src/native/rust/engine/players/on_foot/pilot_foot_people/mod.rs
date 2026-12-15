//! Foot people: the people in a room can be pointed at and clicked by every player on foot. X4 gives a person a click
//! body only while X4's player (player 1 on every PC) is on foot; the five bytes after that test in NPC::Move
//! become a call to our stub, which also says yes while any player 2..N walks (a cell set from simulation state, the
//! same on every PC). Part of native_gate_pilot_foot_bodies. History: docs/native/history/pilot_foot_people.md
mod c_api;
mod cell_set;
mod look_read;
mod people_install;
mod state;
mod stub_write;
mod types;
