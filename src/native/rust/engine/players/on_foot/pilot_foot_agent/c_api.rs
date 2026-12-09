//! What the C unit sees of foot agent while C code still reads it (tools/dev/rust_shell.py), its calls into X4
//! through the state's function pointers (C tests set fakes), and pilot_foot_body's counters it bumps.
use core::ptr;

use x4::Address;
use x4::c::*;
use x4::data;
use x4::facts::Function;

use super::state::STATE;
use super::types::{LAST_SLOT, Place};
use super::{agents_apply, agents_install, helpers_find};

/// X4's walkable an entity stands in: (entity, &out, walkable) -> where the answer lies (pfagent_walkable_fn).
pub type WalkableFn = extern "C" fn(*mut void, *mut *mut void, u8) -> *mut *mut void;
/// X4's nav helper of a walkable object: (object) -> helper (pfagent_helper_fn).
pub type HelperFn = extern "C" fn(*mut void) -> *mut void;
/// X4's removal of a crowd agent: (helper, &out, index) -> anything (pfagent_remove_fn).
pub type RemoveFn = extern "C" fn(*mut void, *mut *mut void, c_int) -> *mut *mut void;

/// The crowd agent's size under C's name for the constants' compare (PFAGENT_SIZE).
const AGENT_SIZE: u32 = data::crowd_agent::proposed::SIZE;
/// A component's runtime ID offset for the constants' compare (PFAGENT_ID).
const RUNTIME_ID: usize = data::component::RUNTIME_ID.offset;

/// X4's walkable of the entity into `walk`; the address of the answer (pfagent_walkable, called unchecked as C).
pub fn walkable(entity: Address, walk: &mut Address) -> Address {
    let call = STATE.walkable.get().expect("pfagent_walkable");
    Address::new(call(entity.as_c().cast(), ptr::from_mut(walk).cast(), 1) as usize)
}

/// X4's nav helper of a walkable (pfagent_helper).
pub fn helper(walk: Address) -> Address {
    Address::new(STATE.helper.get().expect("pfagent_helper")(walk.as_c().cast()) as usize)
}

/// X4's removal of the agent at `index` of the helper's crowd (pfagent_remove).
pub fn remove(helper: Address, found: &mut Address, index: c_int) {
    STATE.remove.get().expect("pfagent_remove")(helper.as_c().cast(), ptr::from_mut(found).cast(), index);
}

/// C's hash_ok(X4P(rva), size, sha) on a pinned function.
pub fn pin_holds(function: &Function) -> bool {
    x4::mem::hash_ok_at(x4::image::p(function.rva), function.size, function.sha())
}

x4::c_api! {
    module "players/on_foot/pilot_foot_agent" prefix x4pfagent;
    state {
        pfagent_walkable: Option<extern "C" fn(*mut void, *mut *mut void, u8) -> *mut *mut void> = STATE.walkable;
        pfagent_helper: Option<extern "C" fn(*mut void) -> *mut void> = STATE.helper;
        pfagent_remove: Option<extern "C" fn(*mut void, *mut *mut void, c_int) -> *mut *mut void> = STATE.remove;
        pfagent_cache_test: *const u8 = STATE.cache_test;
        pfagent_where: [Place; 9] = STATE.places;
    }
    functions {
        fn pfagent_helper_of(id: u64) -> *mut void = helpers_find::helper_of(id).as_c().cast();
        fn pfagent_check(k: c_uint, player: *mut void) = agents_apply::check(k, Address::new(player as usize));
        fn pfagent_install(on: c_int) = agents_install::install(on != 0);
    }
    imports {
        fn installed() -> c_int = "pfagent_installed";
        fn set_installed(on: c_int) = "(void)(pfagent_installed = on)";
        fn set_hook(on: c_int) = "(void)(pt_slot_agent = on ? pfagent_check : NULL)";
        fn slot_player(k: c_uint) -> Address = "pslots[k].player";
        fn count_checks() = "(void)InterlockedIncrement64(&pfagent_checks)";
        fn count_kept() = "(void)InterlockedIncrement64(&pfagent_kept)";
        fn count_stale() = "(void)InterlockedIncrement64(&pfagent_stale)";
        fn count_foreign() = "(void)InterlockedIncrement64(&pfagent_foreign)";
        fn count_removed() = "(void)InterlockedIncrement64(&pfagent_removed)";
        fn count_none() = "(void)InterlockedIncrement64(&pfagent_none)";
        fn count_faults() = "(void)InterlockedIncrement64(&pfagent_faults)";
    }
    constants {
        PILOT_SLOTS = LAST_SLOT;
        PFAGENT_INDEX = data::entity::CROWD_AGENT_INDEX;
        PFAGENT_ID = RUNTIME_ID;
        PFAGENT_SIZE = AGENT_SIZE;
        PFAGENT_OWNER = data::crowd_agent::proposed::USER_DATA;
        PFAGENT_HELPER_CROWD = data::nav_helper::proposed::CROWD;
        PFAGENT_CACHE = data::nav_mesh_cache::global::INSTANCE.rva;
        PFAGENT_CACHE_LOCK = data::nav_mesh_cache::HELPERS_LOCK;
        PFAGENT_CACHE_MAP = data::nav_mesh_cache::HELPERS;
        PFAGENT_WALKABLE = data::entity::proposed::pin::WALKABLE_ROOM.rva;
        PFAGENT_HELPER = data::nav_mesh_cache::proposed::function::WALKABLE_NAV_HELPER.rva;
        PFAGENT_REMOVE = data::nav_helper::proposed::function::REMOVE_AGENT.rva;
        PFAGENT_MOVE_PART = data::player::proposed::pin::MOVE_CROWD_AGENT_PART.rva;
        PFAGENT_WALKABLE_SIZE = data::entity::proposed::pin::WALKABLE_ROOM.size;
        PFAGENT_HELPER_SIZE = data::nav_mesh_cache::proposed::function::WALKABLE_NAV_HELPER.size;
        PFAGENT_REMOVE_SIZE = data::nav_helper::proposed::function::REMOVE_AGENT.size;
        PFAGENT_MOVE_PART_SIZE = data::player::proposed::pin::MOVE_CROWD_AGENT_PART.size;
    }
    layouts {
        type pfagent_place = Place { walk: walk, index: index, known: known };
    }
}
