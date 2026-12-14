//! The checks before anything is written: the pinned regions and functions, each site's call, each use's target;
//! and the five notice getters ("return type"). Reads only.
use x4::data::{event_source, player, production_module as module};
use x4::{Address, image};

use super::c_api;
use super::types::{NOTICE_COUNT, OWNER_CALL_BYTES, SITES, USE_CALL_BYTES};

/// The owner question's call as X4 has it: `call [rax+owner slot]` (ff 90 and the slot's byte offset).
pub fn owner_call() -> [u8; OWNER_CALL_BYTES] {
    let offset = (x4::data::component::slot::OWNER.offset() as u32).to_le_bytes();
    [0xff, 0x90, offset[0], offset[1], offset[2], offset[3]]
}

/// The regions and functions hold the pinned bytes; each site holds its call, each use reaches its target
/// (rsch_pins).
pub fn pins() -> bool {
    let region = module::proposed::pin::STEP_OWNER_QUESTIONS;
    let cancel = module::proposed::pin::CANCEL_OWNER_QUESTION;
    if !c_api::pin_holds(&region)
        || !c_api::pin_holds(&cancel)
        || !c_api::pin_holds(&player::proposed::function::ADD_RESEARCH)
        || !c_api::pin_holds(&player::proposed::pin::HAS_RESEARCHED)
        || !c_api::pin_holds(&player::proposed::function::FIND_BLUEPRINT)
        || !c_api::pin_holds(&player::proposed::function::KNOWS_ITEM)
        || !c_api::pin_holds(&event_source::function::POST_EVENT)
    {
        return false;
    }
    let call = USE_CALL_BYTES as u32;
    for site in SITES {
        let first = site.owner >= region.rva && site.using + call <= region.rva + region.size;
        let second = site.owner >= cancel.rva && site.using + call <= cancel.rva + cancel.size;
        if !first && !second {
            return false;
        }
        if image::address(site.owner).load_plain::<[u8; OWNER_CALL_BYTES]>() != owner_call() {
            return false;
        }
        let Some(bytes) = image::address(site.using).read::<[u8; USE_CALL_BYTES]>() else {
            return false;
        };
        if bytes[0] != 0xe8 {
            return false;
        }
        let rel = i32::from_le_bytes([bytes[1], bytes[2], bytes[3], bytes[4]]);
        if c_api::rel_target(site.using + call, rel) != site.target {
            return false;
        }
    }
    true
}

/// Each notice getter at `base` reads `mov eax, type; ret` (rsch_notices_check); a null base answers false.
pub fn notices_check(base: Address) -> bool {
    for i in 0..NOTICE_COUNT {
        let t = c_api::notice_type(i).to_le_bytes();
        let want = [0xb8, t[0], t[1], t[2], t[3], 0xc3];
        if base.is_null() {
            return false;
        }
        match image::address_in(base, c_api::notice_getter(i)).read::<[u8; 6]>() {
            Some(code) if code == want => {}
            _ => return false,
        }
    }
    true
}
