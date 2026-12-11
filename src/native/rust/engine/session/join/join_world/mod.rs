//! Join world: the hot join's world side table, the state X4's save rounds, resets or leaves out; the saver
//! captures it at the join's step T by portable ID, the joiner writes it into its loaded objects. In Rust so far:
//! the package's shape checks of the world sections (PATH, FLIGHT, AGENT, ROUTE, PARAM, DOCK, STEER, SPLM, SOLVER,
//! BULLET, GRAV, GRAVN, GRAVP, GRAVQ, JOBE, EVQT, GRAVD, VIEWK, HWCF), the record orders they test, and the JOIN
//! status row's texts (cap_world, nav_fields, agent_fields, attn_high). Kept C: every capture and admission part of
//! session/join/join_world/ (the part plan: RESHAPE's card session-join-join_world.md). History:
//! docs/native/history/join_world.md
mod c_api;
mod records;
mod shapes_census;
mod shapes_flight;
mod status_write;
mod steers_carry;
