//! X4 facts for character play. Full-function pin lengths and hashes stay in the C pin table.
use x4::data::asset_manager::proposed::function::GET_ASSET;
use x4::data::body_class::proposed::site::{MOVE_IDLE_DRAW_BLOCK_SITE, MOVE_IDLE_DRAW_CALL_SITE};
use x4::data::character_base_class::global::VTABLE;
use x4::data::s_character_base_class::{global, proposed::function, slot};
use x4::data::{asset_load_thread, asset_manager, component, npc, random, s_character_instance};
use x4::facts::Site;
use x4::image::address;
use x4::{Address, mem};

/// Image address of the character manager global.
pub const MANAGER: u32 = global::MANAGER.rva;
/// Class table that must still belong to the character manager.
pub const TABLE: u32 = VTABLE.rva;
/// Original manager play implementation.
pub const PLAY: u32 = function::MANAGER_PLAY.rva;
/// Original character instance lookup implementation.
pub const LOOKUP: u32 = function::MANAGER_LOOKUP_INSTANCE.rva;
/// Original manager overlay implementation.
pub const OVERLAY: u32 = function::MANAGER_START_OVERLAY.rva;
/// Original NPC activation implementation.
pub const ACTIVATE: u32 = npc::proposed::function::ACTIVATE.rva;
/// Asset retrieval entry used by the periodic residency pass.
pub const GET: u32 = GET_ASSET.rva;
/// Original exponential draw called from the idle path.
pub const IDLE: u32 = random::proposed::function::EXPONENTIAL.rva;
/// Start of the pinned block containing the idle draw call.
pub const IDLE_BLOCK: u32 = MOVE_IDLE_DRAW_BLOCK_SITE.rva;
/// Byte length of the normalized block checked before changing the idle call.
pub const IDLE_BYTES: usize = 0x3d;
/// Relative call within the idle draw block.
pub const IDLE_CALL: Site = MOVE_IDLE_DRAW_CALL_SITE;
/// Manager table entry for play.
pub const PLAY_SLOT: u32 = TABLE + slot::MANAGER_SLOT_PLAY.offset() as u32;
/// Manager table entry for instance lookup.
pub const LOOKUP_SLOT: u32 = TABLE + slot::MANAGER_SLOT_LOOKUP_INSTANCE.offset() as u32;
/// Manager table entry for starting an overlay.
pub const OVERLAY_SLOT: u32 = TABLE + slot::MANAGER_SLOT_START_OVERLAY.offset() as u32;
/// NPC table containing the activation entry.
pub const NPC_TABLE: u32 = npc::global::VTABLE.rva;
/// Byte offset of activation within the NPC table.
pub const ACTIVATE_OFFSET: usize = npc::slot::ACTIVATE.offset();

/// Character instance play implementation covered by the manager pins.
pub const START: u32 = s_character_instance::proposed::function::PLAY.rva;
/// Motion queue implementation covered by the same pins.
pub const QUEUED: u32 = s_character_instance::proposed::function::QUEUE_MOTION.rva;

/// Each generated image address in the same order as the shared C lengths and digests.
pub fn pins() -> [u32; 8] {
    [
        PLAY,
        LOOKUP,
        START,
        QUEUED,
        asset_manager::proposed::pin::GET_ASSET_WHOLE.rva,
        asset_manager::proposed::pin::QUEUE_LOAD_WHOLE.rva,
        asset_load_thread::proposed::function::LOOP.rva,
        ACTIVATE,
    ]
}

/// U::NPC activation uses a byte offset in the translated table.
pub fn activation_entry() -> Address {
    address(NPC_TABLE).offset(ACTIVATE_OFFSET)
}

/// A runtime ID is useful only while the activating object still owns one.
pub fn runtime(npc: Address) -> Option<u64> {
    npc.offset(component::RUNTIME_ID.offset).read::<u64>().filter(|id| *id != 0)
}

/// Ask the first in-universe ancestor, reading the level only on that object.
pub fn attention(mut object: Address) -> Option<i32> {
    for _ in 0..8 {
        if object.is_null() {
            break;
        }
        if object.offset(component::IN_UNIVERSE.offset).read::<u8>()? != 0 {
            return object.offset(component::ATTENTION.offset).read::<i32>().filter(|n| (0..=11).contains(n));
        }
        object = object.offset(component::PARENT.offset).read()?;
    }
    None
}

/// Hash the normalized block before the idle draw and the manager's overlay entry.
pub fn looks_match(block: &[u8; IDLE_BYTES]) -> bool {
    mem::hash_ok(block, c"d958a52e61c635a6d8bdd438f2b4201a1f92df4d5bb9df45296ecd03fd64b097")
        && mem::hash_ok_at(
            address(IDLE).as_c(),
            0x5f,
            c"cca73587dce4c90d126c16cd16ffaec2174c462efd5b9acba378ca5e5ceeabd5",
        )
        && mem::hash_ok_at(
            address(OVERLAY).as_c(),
            0xb6,
            c"b3f408963cba30530f611b218a74cd4496f8c5622750d0f458a357e13dae4e52",
        )
}
