//! Which navigation bank X4 reads and which it writes (C: world_banks_read).
use x4::data::navigation_controller;
use x4::image;

use super::c_api::reader;
use super::types::BankPhase;

/// Read both selectors into `phase`; true when each is 0 or 1 and exactly one is 1.
pub fn read(phase: &mut BankPhase) -> bool {
    let reader = reader();
    let Some(read) =
        reader.read::<u32>(image::address(navigation_controller::proposed::global::BANK_READ.rva))
    else {
        return false;
    };
    phase.read = read;
    let Some(write) =
        reader.read::<u32>(image::address(navigation_controller::proposed::global::BANK_WRITE.rva))
    else {
        return false;
    };
    phase.write = write;
    phase.read <= 1 && phase.write <= 1 && phase.read + phase.write == 1
}
