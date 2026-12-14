//! Generated facts for the view bank, figure body, animation controls and walking controller.
use x4::data::{
    animation_control, asset_manager, body_class, body_state, component, component_view_cache,
    first_person_controller as fpc, motion_asset, movement_controller, npc, positional,
    s_character_base_class as character, s_character_instance as instance, view_entry_vector, x4_map,
    x4_tree_node as node,
};
use x4::{Address, image};

/// Class of a standing figure.
pub const NPC_VTABLE: u32 = npc::global::VTABLE.rva;
/// Offset of the embedded body.
pub const BODY: usize = npc::BODY;
/// Current body state pointer.
pub const STATE: usize = body_class::STATE;
/// Body state's asset map.
pub const MAP: usize = body_state::proposed::ASSET_MAP;
/// Motion handle for the active animation.
pub const MOTION_HANDLE: usize = body_state::proposed::MOTION_HANDLE;
/// First node in the character lookup.
pub const ROOT: usize = x4_map::proposed::ROOT;
/// Integer asset key.
pub const KEY: usize = node::KEY;
/// Child towards lower keys.
pub const LEFT: usize = node::LEFT;
/// Child towards higher keys.
pub const RIGHT: usize = node::RIGHT;
/// Character handle stored under key one.
pub const VALUE: usize = node::BODY_STATE_ASSET_MAP_NODE_VALUE;
/// Fallback character asset.
pub const DEFAULT: u32 = body_class::global::DEFAULT_CHARACTER_HANDLE.rva;
/// Global asset manager.
pub const ASSETS: u32 = asset_manager::global::INSTANCE.rva;
/// Per-type asset limits.
pub const COUNTS: u32 = asset_manager::global::TYPE_LIMITS.rva;
/// First per-type asset table.
pub const TABLES: usize = asset_manager::proposed::TABLES;
/// Bytes per asset record.
pub const ASSET_ENTRY: usize = asset_manager::proposed::ENTRY_SIZE as usize;
/// Animation control holder.
pub const HOLDER: usize = instance::CONTROLS_HOLDER;
/// Control list in the holder.
pub const CONTROLS: usize = instance::CONTROLS;
/// Motion data of an animation control.
pub const CONTROL_MOTION: usize = animation_control::proposed::MOTION;
/// Time field of an animation control.
pub const ELAPSED: usize = animation_control::proposed::ELAPSED;
/// Motion data pointer of the active motion.
pub const MOTION_DATA: usize = motion_asset::proposed::DATA;
/// Vtable of the first-person controller.
pub const FPC_VTABLE: u32 = fpc::global::VTABLE.rva;
/// Player movement controller pointer.
pub const MOVEMENT: usize = positional::MOVEMENT_CONTROLLER;
/// Walking pose.
pub const POSE: usize = movement_controller::POSE;
/// Ground flag.
pub const GROUND: usize = fpc::ON_GROUND;
/// Last vertical speed.
pub const SPEED: usize = fpc::proposed::VERTICAL_SPEED;
/// Player room.
pub const PARENT: usize = component::PARENT.offset;
/// Published view cache index.
pub const VIEW_INDEX: u32 = component::global::VIEW_CACHE_LATEST_INDEX.rva;
/// Pose block pointer in a view.
pub const BLOCK: usize = component_view_cache::proposed::POSE_BLOCK;
/// Size of a full copied block.
pub const BLOCK_BYTES: usize = component_view_cache::proposed::POSE_BLOCK_SIZE as usize;
/// Camera table record width.
pub const ENTRY: usize = view_entry_vector::proposed::ENTRY_SIZE as usize;

/// Animation list's array pointer.
pub fn array(list: Address) -> Address {
    list.offset(8)
}

/// Animation list's element count.
pub fn count(list: Address) -> Address {
    list.offset(0x10)
}

/// Location of one control pointer, retaining the unsigned multiplication in the index.
pub fn control(array: Address, i: u32) -> Address {
    array.offset(i.wrapping_mul(size_of::<Address>() as u32) as usize)
}

/// Extract the type and index used in the asset manager's tables.
pub fn asset_key(handle: u64) -> Option<(usize, usize)> {
    let kind = (handle >> 32) as u8;
    let index = (handle & 0xff_ffff) as usize;
    (1..=asset_manager::proposed::LAST_TYPE).contains(&u32::from(kind)).then_some((usize::from(kind), index))
}

/// Count for one asset type.
pub fn limit(kind: usize) -> Address {
    image::address(COUNTS).offset(size_of::<u64>() * kind)
}

/// Table location for one asset type.
pub fn table(manager: Address, kind: usize) -> Address {
    manager.offset((TABLES + kind) * asset_manager::proposed::TABLE_STRIDE as usize)
}

/// The original nine checked ranges in verification order.
pub fn pins() -> [u32; 9] {
    [
        npc::proposed::function::DRAW.rva,
        npc::proposed::pin::DRAW_BODY_LEA.rva,
        body_class::proposed::pin::MOVE_STATE_READS.rva,
        body_class::proposed::pin::MOVE_MOTION_READ.rva,
        asset_manager::proposed::function::GET_ASSET.rva,
        character::proposed::function::ELAPSED.rva,
        character::proposed::function::FIND_CONTROL.rva,
        fpc::proposed::pin::UPDATE_GROUND_WRITE.rva,
        fpc::proposed::pin::UPDATE_VSPEED_WRITE.rva,
    ]
}
