//! Draws keyed by the stable identity of a fixture or ship. Resolve it on the drawing thread so that
//! moving an actor between slots leaves its random stream unchanged.
mod c_api;
