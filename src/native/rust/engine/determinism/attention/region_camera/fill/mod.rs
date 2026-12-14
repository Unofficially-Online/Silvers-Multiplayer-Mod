//! Region camera's field_fill part (C's region_camera/fill.h): the helpers of the fill that makes region content
//! (asteroid and debris records in the active store's cells) into field objects near the view points at a fixed
//! point of the frame, as X4's render pass does near the camera; the frame loop is in views.
pub mod field_fill_calls;
pub mod field_objects_apply;
pub mod resource_areas_compute;
pub mod tree_nodes_find;
pub mod view_points_get;
