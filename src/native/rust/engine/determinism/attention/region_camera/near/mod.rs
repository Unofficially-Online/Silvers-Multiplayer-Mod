//! Region camera's near part (C's region_camera/near.h, all but the jump thunks' bytes, which stay C): xs_detail
//! (ShipExtraSmall::vfunc876's soft target, external view and camera distance answered for every player) and the
//! camera probe (pass-through counters by thread class on thirteen camera calls; the Crystal pass's distance answered
//! from the latched view points).
pub mod camera_probes_count;
pub mod points_distance_find;
pub mod xs_details_resolve;
