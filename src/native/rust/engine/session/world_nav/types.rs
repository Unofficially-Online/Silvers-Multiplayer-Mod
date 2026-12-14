//! The snapshot of one ship's navigation state and the census's preimage sizes (C: session/world_nav/types.h).
use x4::Address;

/// Bytes of one pathing bank (X4's bank size; the agent holds two side by side).
pub const BANK_BYTES: usize = x4::data::pathing_state::BANK_SIZE as usize;
/// Bytes of the raw preimage (the census's nav-only part).
pub const RAW_BYTES: usize = 99;
/// Bytes of the timing preimage.
pub const TIMING_BYTES: usize = 79;
/// Bytes of the motion preimage.
pub const MOTION_BYTES: usize = 190;
/// Bytes of the controller's refresh block in `nav`: the refresh time and the refreshed bank.
pub const NAV_REFRESH_BYTES: usize = 12;
/// Bytes of the controller's parameter block in `nav`: the parameters' due time and their switch.
pub const NAV_PARAMS_BYTES: usize = 9;
/// Bytes of `nav`: the refresh block, then the parameter block.
pub const NAV_BYTES: usize = NAV_REFRESH_BYTES + NAV_PARAMS_BYTES;

x4::c_enum! {
    /// What a pending entry's runtime ID resolved to.
    pub PendingState: i32 {
        /// No entry (runtime ID 0).
        NULL = 0,
        /// Resolved to a saved ID.
        SAVED = 1,
        /// The resolver did not know it.
        UNKNOWN = 2,
    }
}

/// A navigation resolver (C's world_nav_resolver): a runtime ID to its saved ID, 0 when unknown.
pub type Resolver = Option<extern "C" fn(u64) -> u64>;

/// The pointers that tie a ship to its controller and pathing agent, the ship's ID and attention, and X4's two
/// bank selectors (C's world_nav_links; the pad field is C's tail padding, zero as C's memset leaves it).
#[repr(C)]
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct Links {
    /// The ship.
    pub object: Address,
    /// The ship's vtable.
    pub object_vtable: Address,
    /// The ship's movement controller as read (must be the one asked for).
    pub controller: Address,
    /// The controller's vtable.
    pub vtable: Address,
    /// The controller's owner (must be the ship).
    pub owner: Address,
    /// The controller's pointer to the agent's state banks.
    pub slots: Address,
    /// The controller's pointer to the agent's second bank pair.
    pub params: Address,
    /// The pathing agent.
    pub agent: Address,
    /// The controller's pointer to the agent's probe block.
    pub commands: Address,
    /// The controller's pointer to the agent's pending entries.
    pub pending: Address,
    /// The agent's owner (must be the ship).
    pub agent_owner: Address,
    /// The ship's runtime ID.
    pub runtime: u64,
    /// The ship's attention level.
    pub attention: u32,
    /// X4's selector of the bank read this step (0 or 1).
    pub read: u32,
    /// X4's selector of the bank written this step (0 or 1).
    pub write: u32,
    /// C's tail padding.
    pub pad: [u8; 4],
}

impl Links {
    /// All zero (C's memset).
    pub const ZERO: Links = Links {
        object: Address::NULL,
        object_vtable: Address::NULL,
        controller: Address::NULL,
        vtable: Address::NULL,
        owner: Address::NULL,
        slots: Address::NULL,
        params: Address::NULL,
        agent: Address::NULL,
        commands: Address::NULL,
        pending: Address::NULL,
        agent_owner: Address::NULL,
        runtime: 0,
        attention: 0,
        read: 0,
        write: 0,
        pad: [0; 4],
    };
}

/// One ship's navigation state as read (C's world_nav_snapshot; pad fields are C's padding, zero as C's memset
/// leaves it, so comparing two snapshots field by field is C's memcmp).
#[repr(C)]
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct Snapshot {
    /// The links the state was read through.
    pub links: Links,
    /// The controller's refresh block and parameter block.
    pub nav: [u8; NAV_BYTES],
    /// The agent's two pathing banks.
    pub banks: [[u8; BANK_BYTES]; 2],
    /// C's padding before `pending`.
    pub pad: [u8; 3],
    /// The agent's two pending entries: a runtime ID and a count each.
    pub pending: [[u64; 2]; 2],
    /// The pending entries' runtime IDs resolved to saved IDs.
    pub saved: [u64; 2],
    /// Each bank's two references resolved to saved IDs.
    pub bank_saved: [[u64; 2]; 2],
    /// What each pending entry resolved to (a PendingState).
    pub states: [u8; 2],
    /// C's tail padding.
    pub tail: [u8; 6],
}

impl Snapshot {
    /// All zero (C's memset).
    pub const ZERO: Snapshot = Snapshot {
        links: Links::ZERO,
        nav: [0; NAV_BYTES],
        banks: [[0; BANK_BYTES]; 2],
        pad: [0; 3],
        pending: [[0; 2]; 2],
        saved: [0; 2],
        bank_saved: [[0; 2]; 2],
        states: [0; 2],
        tail: [0; 6],
    };
}

x4::plain_struct!(Links {
    object,
    object_vtable,
    controller,
    vtable,
    owner,
    slots,
    params,
    agent,
    commands,
    pending,
    agent_owner,
    runtime,
    attention,
    read,
    write,
    pad
});
x4::plain_struct!(Snapshot { links, nav, banks, pad, pending, saved, bank_saved, states, tail });
