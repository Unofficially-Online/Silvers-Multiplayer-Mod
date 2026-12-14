//! The wide apply call, its surrounding ranges, the publish path and the gate's thunk.
use x4::data::gravidar::{self, function, proposed};
use x4::{Address, image, mem, thunk};

/// Displacement of the gate's dispatch slot for the wide call.
pub const THUNK: u32 = 992;
/// The gate's wide dispatch slot.
pub const DISPATCH: thunk::Slot = thunk::Slot::at(THUNK);
/// All bytes of the apply-list entry covered by the fingerprint.
pub const APPLY_BYTES: u32 = 0xa2;
/// The instruction whose return address identifies this wide list.
pub const SITE: u32 = proposed::site::SCAN_SECTOR_WIDE_APPLY_CALL_SITE.rva;

/// The address of the five-byte call on this build.
pub fn site() -> Address {
    image::address(SITE)
}

/// The original callee.
pub fn apply() -> Address {
    proposed::function::APPLY_GROUP_LIST.entry()
}

/// The original call is excluded from the two surrounding fingerprints.
pub fn pinned() -> bool {
    mem::hash_ok_at(
        function::SCAN_SECTOR.address(),
        SITE - function::SCAN_SECTOR.rva,
        c"fe10e31b44ccd9f952273e360682eb255b0700e3a5ef5b93f51d5a35d8e1533c",
    ) && mem::hash_ok_at(
        site().offset(5).as_c(),
        gravidar::SCAN_SECTOR_END - SITE - 5,
        c"9623e02e7227ac7908320e6bc55ee69f5ea106dc6631f92153d5e2604165418f",
    ) && mem::hash_ok_at(
        apply().as_c(),
        APPLY_BYTES,
        c"116607b743a7a7ed2c9e4cd7259ebda8b6b4754328bd699df484e786448e5d81",
    )
}

/// Sort mode checks its own Run prefix, publish, and the group lookup's lower bound.
pub fn sort_pinned() -> bool {
    mem::hash_ok_at(
        function::RUN.address(),
        4686,
        c"7fdbcc2998badaec41dea9b363938be23b24be94c881eb74c203cfd899be342c",
    ) && mem::hash_ok_at(
        function::PUBLISH_RESULTS.address(),
        317,
        c"89362a2325ff0149e2e41e08628ad92eb2405e592c3dfc6f3e3e148667399daa",
    ) && mem::hash_ok_at(
        image::address(proposed::rva::FIND_GROUP_LOWER_BOUND).as_c(),
        0x5f,
        c"45fbf6485a43a66d4a6db2c749662b3da0ef279a7d63d43e86f58459e4f55d0f",
    )
}

/// Read the worker into a null-initialized pointer, retaining the bytes read even on a failed read.
pub fn worker() -> Address {
    let mut worker = Address::NULL;
    image::address(gravidar::global::INSTANCE.rva).read_slice(core::slice::from_mut(&mut worker));
    worker
}
