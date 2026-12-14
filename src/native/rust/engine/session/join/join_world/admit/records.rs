//! Additional table layouts shared with C by the admissions.

/// One IDS entry, sorted by portable ID before applying a package.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct IdRecord {
    /// ID in this instance of the universe.
    pub runtime: u64,
    /// ID carried between instances.
    pub portable: u64,
    /// Identity class.
    pub klass: u32,
    /// Reserved word.
    pub pad: u32,
}

/// An extra created object, its highest extra ancestor and the first parent outside that set.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Extra {
    /// Local identity.
    pub runtime: u64,
    /// Key absent from the package.
    pub portable: u64,
    /// Runtime ID at the top of the extra subtree.
    pub root: u64,
    /// Local component.
    pub object: x4::Address,
    /// Parent of the root.
    pub attach: x4::Address,
    /// Class address, zero when the object is unavailable.
    pub vtable: usize,
}

x4::plain_struct!(Extra { runtime, portable, root, object, attach, vtable });

/// A run of extra objects after sorting by root and runtime ID.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct ExtraGroup {
    /// Root runtime ID.
    pub root: u64,
    /// Number of entries in the run.
    pub n: u32,
    /// Start of the run.
    pub at: u32,
}

x4::plain_struct!(ExtraGroup { root, n, at });

/// A pending pathing agent in the placement plan.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct PathNode {
    /// Portable key of the agent's owner.
    pub key: u64,
    /// Address of the ring node.
    pub node: usize,
    /// Original position in the pending list.
    pub order: u32,
    /// One if assigned to a package record.
    pub used: u8,
    /// C tail padding, cleared by calloc.
    pub pad: [u8; 3],
}

x4::plain_struct!(PathNode { key, node, order, used, pad });
