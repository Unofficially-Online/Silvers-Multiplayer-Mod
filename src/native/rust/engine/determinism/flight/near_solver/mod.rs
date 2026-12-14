//! Near solver (measurement, off by default): how well ships X4 flies could be drawn ahead of the simulation.
//! X4's steering step calls the motion solver through our stub, which copies the solver block of the first N
//! ships after X4's call; our own thread flies each copy 10 steps on and the frame row compares 5, 7 and 10 steps
//! ahead with what X4 then did. Nothing is drawn from it, nothing of the simulation is written, nothing waits.
//! Turn on: native_gate_own_solver_near = N (1..16), with native_gate_own_solver 'observe' or 'both'.
//! C twin: determinism/flight/near_solver.h.

pub mod c_api;

mod ahead_fly;
mod hook_arm;
mod hook_copy;
mod rows_write;
mod site_swap;
mod state;
mod types;
