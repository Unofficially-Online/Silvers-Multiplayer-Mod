//! A stand-in camera on our page (C's rc_write_camera): X4's camera layout with an identity pose anchored at a
//! view point, so every camera-centred read of X4's sees that view point. Written by the frame (rc_frame_body) and
//! the install; X4's pass threads may read the camera meanwhile, so the fields that never change are rewritten
//! with the same values and only the view point pointers change, each by one interlocked exchange, in C's order.
use x4::Address;
use x4::c::Opaque;
use x4::data::{camera, camera_view_bank, camera_view_entry};

use super::types::BANK;

/// The identity rows of a pose: three rows of four floats.
const IDENTITY_ROWS: [f32; 12] = [1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0];
/// Where a view bank holds the component its entries are relative to (its first word; no fact names it).
const BANK_VIEW_POINT: usize = 0;
/// Where a view bank entry holds its component (its first word; no fact names it).
const ENTRY_VIEW_POINT: usize = 0;
/// The view banks' entry vector capacity and count the stand-in writes: one entry of eight.
const ENTRY_CAPACITY: u64 = 8;
/// The one entry.
const ENTRY_COUNT: u64 = 1;
/// The anchor pair's second word, the attached component (camera +0x778, after the anchor).
const ATTACHED_IN_ANCHOR: usize = 8;
/// The camera mode the stand-in takes (GetOffset's base; X4's own camera's mode 1).
const STANDIN_MODE: i32 = 1;

/// Write the stand-in camera at `standin` anchored at `view_point` (both view banks, then the camera's pose).
pub fn write_camera(standin: Address, view_point: Opaque) {
    let anchor = Address::new(view_point.value());
    for bank_index in 0..2 {
        let bank = standin.offset(camera::VIEW_BANKS + bank_index * BANK);
        let entry = bank.offset(camera_view_bank::proposed::ENTRIES);
        entry.offset(camera_view_entry::proposed::ROWS).store_plain(IDENTITY_ROWS);
        entry.offset(camera_view_entry::proposed::TRANSLATION).store_plain([0u8; 16]);
        bank.offset(camera_view_bank::proposed::CAPACITY).store_plain(ENTRY_CAPACITY);
        bank.offset(camera_view_bank::proposed::COUNT).store_plain(ENTRY_COUNT);
        bank.offset(BANK_VIEW_POINT).exchange_address(anchor);
        entry.offset(ENTRY_VIEW_POINT).exchange_address(anchor);
    }
    standin.offset(camera::OFFSET).store_plain([0u8; 16]);
    standin.offset(camera::LOCAL_POSROT_ROWS).store_plain(IDENTITY_ROWS);
    standin.offset(camera::MODE).store_plain(STANDIN_MODE);
    standin.offset(camera::ANCHOR).exchange_address(anchor);
    standin.offset(camera::ANCHOR + ATTACHED_IN_ANCHOR).exchange_address(anchor);
}
