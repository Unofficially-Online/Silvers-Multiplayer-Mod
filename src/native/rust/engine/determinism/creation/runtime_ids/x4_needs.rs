//! Return sites and route display bounds used while loading.

/// Junction constructor after assigning its runtime ID.
pub const JUNCTION: u32 = 0x5c0017;
/// Component allocator which also creates display instances.
pub const LOAD_STACK: u32 = x4::data::component::proposed::rva::CONSTRUCTOR_ASSIGN_RETURN;
/// First byte of the map route display.
pub const ROUTE_LO: u32 = 0xde4310;
/// Last byte of the map route display.
pub const ROUTE_HI: u32 = 0xde49f9;
/// The course route's return from the galaxy search.
pub const COURSE_RETURN: u32 = 0xa32fe3;
/// UI element constructor and display instance factory before the first frame.
pub const DISPLAY_PATH: [u32; 6] = [LOAD_STACK, 0x7429dc, 0x80d42e, 0x8e26ca, 0x86936c, 0xaf0fc0];
