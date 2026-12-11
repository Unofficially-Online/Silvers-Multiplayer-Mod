//! Region camera's numbers the Rust parts use: the page layout and the groups (region_camera/types.h), compared
//! with C's macros at every test program's start (c_api.rs `constants`).

/// Stand-ins: one per view point (view_points' VIEW_MAX).
pub const STANDINS: usize = 8;

/// The stand-in cutscene manager on our page (C's RC_MANAGER); its camera at +CAMERA_IN_MANAGER.
pub const MANAGER: usize = 0x100;
/// The second stand-in manager (C's RC_MANAGER2): view point 2's camera at +CAMERA_IN_MANAGER.
pub const MANAGER2: usize = 0x200;
/// The shadow universe (C's RC_SHADOW): the view point at +PLAYER_IN_UNIVERSE, the stand-in camera at
/// +CAMERA_IN_UNIVERSE.
pub const SHADOW: usize = 0x400;

/// Where X4's cutscene manager holds its camera (mirrored on our page).
pub const CAMERA_IN_MANAGER: usize = 0xb0;
/// Where X4's universe holds the player (mirrored on our page).
pub const PLAYER_IN_UNIVERSE: usize = 0x230;
/// Where X4's universe holds the camera (mirrored on our page).
pub const CAMERA_IN_UNIVERSE: usize = 0x3d0;

/// View point 1's stand-in camera pair on our page (C's RC_CAMERAS).
pub const CAMERAS: usize = 0x1000;
/// The effect deferral rows kept (C's RC_EFFECT_ROW_RING).
pub const EFFECT_ROWS: usize = 65536;
/// The stub of the effect camera (C's RC_EFFECT_CAMERA_CALL).
pub const EFFECT_CAMERA_CALL: u32 = 56;

/// A stand-in camera's two view banks, this far apart (C's RC_BANK).
pub const BANK: usize = 0x2b0;
/// A stand-in camera's size: the second of a pair follows the first (C's RC_CAMERA_SIZE).
pub const CAMERA_SIZE: usize = 0x1000;

/// The object a policy site's thunk reads (C's RC_OBJ_*).
pub mod object {
    /// No object: a site without a thunk (C's RC_OBJ_NONE).
    pub const NONE: u32 = 0;
    /// r12: a component (C's RC_OBJ_R12).
    pub const R12: u32 = 1;
    /// r12: a mass traffic object, asked through its zone (C's RC_OBJ_R12_TRAFFIC).
    pub const R12_TRAFFIC: u32 = 2;
    /// rdi: a component (C's RC_OBJ_RDI).
    pub const RDI: u32 = 3;
}

/// The global a site's load reads (C's RC_SLOT_*): the policy's sites read the manager or g_Universe.
pub mod slot {
    /// g_Universe: the pick answers the stand-in's shadow universe (C's RC_SLOT_UNIVERSE).
    pub const UNIVERSE: u32 = 1;
}

/// The written sites (C's RC_SITES).
pub const SITES: usize = 26;
/// The room of one policy thunk on the stub page (C's RC_THUNK_SIZE).
pub const THUNK_SIZE: usize = 0xa0;

/// The redirected calls the policy's traffic hooks stand in for (C's rc_calls indices RC_*_CALL).
pub mod call {
    /// The pass's zone test of a component against the camera (C's RC_ZONE_TEST_CALL).
    pub const ZONE_TEST: u32 = 12;
    /// The lane builder's camera in the frame zone (C's RC_LANE_CAMERA_CALL).
    pub const LANE_CAMERA: u32 = 13;
    /// A traffic object switched on, from the pass (C's RC_ACTIVATE_CALL; the two updates follow it).
    pub const ACTIVATE: u32 = 14;
    /// The lane build's objects with cached waypoints (C's RC_COLLECT_CALL).
    pub const COLLECT: u32 = 17;
}

/// The groups the Rust parts ask about (C's enum: RC_REGION, RC_TRAFFIC, RC_CONTEXT).
pub mod group {
    /// The region pass's sites (C's RC_REGION).
    pub const REGION: u32 = 0;
    /// The mass traffic pass's sites (C's RC_TRAFFIC).
    pub const TRAFFIC: u32 = 2;
    /// SetParent's context call, which runs in both passes (C's RC_CONTEXT).
    pub const CONTEXT: u32 = 7;
}

/// Links kept per view point in the pose copy, and walked per chain when asked (C's RC_POSE_DEPTH; deeper chains
/// are cut silently, as in C).
pub const POSE_DEPTH: usize = 17;

/// Stub of 0xeea8a0's Sector ask (C's RC_RSIM_SECTOR_CALL).
pub const RSIM_SECTOR_CALL: u32 = 57;
/// Stub of 0xeea8a0's Cluster ask (C's RC_RSIM_CLUSTER_CALL).
pub const RSIM_CLUSTER_CALL: u32 = 58;
/// Stub of 0xeea8a0's position ask (C's RC_RSIM_POSITION_CALL).
pub const RSIM_POSITION_CALL: u32 = 59;
/// Stub of EffectField::vfunc10's distance ask (C's RC_RSIM_EFFECT_CALL).
pub const RSIM_EFFECT_CALL: u32 = 67;

/// Stub of Body_UpdateShape's refresh call 0xbffb7 (C's RC_SHAPE_UPDATE_CALL).
pub const SHAPE_UPDATE_CALL: u32 = 18;
/// Stub of the refresh interval call 0xc2dac (C's RC_SHAPE_INTERVAL_CALL).
pub const SHAPE_INTERVAL_CALL: u32 = 19;
/// Stub of a sound's FloatState draw 0x14eefdf; the next one (40) is its choice 0x14eeee5 (C's RC_SOUND_CALL).
pub const SOUND_CALL: u32 = 39;
/// Slots of the aligned object keys' table (insert-only; C's RC_SHAPE_KEYS).
pub const SHAPE_KEYS: usize = 262_144;
/// The refresh interval's random word domain, "SHAPEDUE" (C's RC_SHAPE_RNG_DOMAIN).
pub const SHAPE_RNG_DOMAIN: u64 = 0x5348_4150_4544_5545;
/// Stub of ShipExtraSmall::vfunc876's soft target getter 0x7e5346 -> 0x9fcd70 (C's RC_XS_TARGET_CALL).
pub const XS_TARGET_CALL: u32 = 35;
/// Stub of vfunc876's IsExternalViewActive 0x7e5412 -> 0x9fc0e0 (C's RC_XS_EXTERNAL_CALL).
pub const XS_EXTERNAL_CALL: u32 = 20;
/// Stub of vfunc876's GetCachedDistanceSqToCamera 0x7e541e -> 0x3e40a0 (C's RC_XS_DISTANCE_CALL).
pub const XS_DISTANCE_CALL: u32 = 21;
/// The camera probe's first stub (the Crystal pass's distance 0x73f6a3; C's RC_PROBE_CALL); sites follow it.
pub const PROBE_CALL: u32 = 22;
/// The camera probe's sites, stubs PROBE_CALL.. (C's RC_PROBE_SITES).
pub const PROBE_SITES: usize = 13;
/// Stub of Highway::vfunc674's GetOffset 0x5f4d7a; 37 and 38 are the spline parameter's setter calls 0x5f4fee and
/// 0x9fe3fd (C's RC_HWROW_CALL).
pub const HWROW_CALL: u32 = 36;
/// Rows the highway rows' ring keeps (C's RC_HWROW_RING).
pub const HWROW_RING: usize = 65536;

/// The site groups the row arms ask for (C's enum of groups, bits of rc_armed_groups).
pub mod row_group {
    /// The mining pass's sites (C's RC_MINING).
    pub const MINING: u32 = 10;
    /// ShipExtraSmall's detail sites (C's RC_XS).
    pub const XS: u32 = 11;
    /// The highway rows' sites (C's RC_HIGHWAY_ROWS).
    pub const HIGHWAY_ROWS: u32 = 13;
}
