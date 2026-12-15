//! Whole functions in the map and radar presentation path, in reference build coordinates.

/// Draw, update, shared radar filter, object filter and trade lookups. C verifies the extents in both builds.
pub const DISPLAY_RANGES: [(u32, u32); 5] = [
    // Budget rows in the map draw routine.
    (0xdcc0d0, 0x72da),
    // The map and plot placement update.
    (0xdb8580, 0x5e63),
    // The shared map and radar filter.
    (0xdc3a00, 0x53b5),
    // The object filter.
    (0xe1be30, 0x1e9),
    // The map trade lookups.
    (0xde21b0, 0xc77),
];
