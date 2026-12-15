//! Player Move sites absent from the generated data. The C pin checks validate their instructions.

/// First instruction of the reset decision overwritten by the local-player check.
pub const fn camera_reset_site() -> u32 {
    0x713085
}

/// First instruction of the speed-blur block.
pub const fn speed_blur_site() -> u32 {
    0x71148a
}

/// Render speed-blur value, the common target of the three checked stores.
pub const fn speed_blur_global() -> u32 {
    0x6adfb74
}
