//! The directory of the original build and the bounds for headerless test images.
use ::x4::data::image::{proposed, rva};

/// Select the active build only while both synthetic directory fields still have their defaults.
pub fn use_build() -> bool {
    super::c_api::pdata_rva() == proposed::BUILD_900_PDATA_RVA
        && super::c_api::pdata_size() == proposed::BUILD_900_PDATA_SIZE
}

/// A copy of X4 without its headers still needs plausible first and last function records.
pub fn plausible(first: super::directory::Function, last: super::directory::Function) -> bool {
    const PAGE: u32 = 0x1000;
    first.begin >= PAGE
        && first.begin < first.end
        && last.begin < last.end
        && last.end <= rva::END
        && (PAGE..rva::END).contains(&first.data)
}
