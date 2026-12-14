//! Region camera's views part (C's region_camera/views.h): effect_views (EffectField::vfunc10's distance answer from
//! the nearest latched view point, the effect made in its sector), the per-frame field fill for view point 1 or
//! every view point, and field_fill 'views' in Field::vfunc10 (objects near any view point kept). rc_ev_entry (the
//! effect distance entry for call 67) uses the core rbx frame to return the selected sector.
pub mod effect_views_resolve;
pub mod field_fill_apply;
pub mod field_views_filter;

/// Class of a Zone (X4's class id 0x6d).
pub const ZONE: u32 = 0x6d;
