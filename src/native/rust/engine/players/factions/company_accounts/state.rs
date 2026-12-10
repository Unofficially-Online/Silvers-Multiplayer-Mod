//! What company accounts keeps: arming and the six sites' bytes (UI thread at arming and restore), the stub page,
//! the destination cell every owner call writes and the stubs read (any simulation thread), the counters
//! (interlocked) and the replacements the C tests set.
use x4::patch::CodePage;
use x4::{Address, AtomicI64, CText, Cell, Flag};

use super::c_api::{CellFn, OwnerFn, PoolFn};
use super::types::{A_DEST_BYTES, B_DEST_BYTES, C_DEST_BYTES, OWNER_CALL_BYTES, PAGE_BYTES};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Armed by gate.company_accounts(1) (UI thread).
    pub armed: Flag,
    /// The six sites are ours (UI thread).
    pub installed: Flag,
    /// What refused arming or restore, "-" none (the status row).
    pub why: Cell<CText>,
    /// Our stub page near the regions, None until the first install (never freed).
    pub page: Cell<Option<CodePage<PAGE_BYTES>>>,
    /// The owner update's owner call as we write it (`call` the owner stub, `nop`).
    pub a_owner_patched: Cell<[u8; OWNER_CALL_BYTES]>,
    /// The owner update's destination load as we write it (`call` the rdx stub, `nop` x2).
    pub a_dest_patched: Cell<[u8; A_DEST_BYTES]>,
    /// The account hand-over's owner call as we write it.
    pub b_owner_patched: Cell<[u8; OWNER_CALL_BYTES]>,
    /// The account hand-over's destination move as we write it (`call` the rbx stub, `nop` x3).
    pub b_dest_patched: Cell<[u8; B_DEST_BYTES]>,
    /// The surplus hand-over's owner call as we write it (`call` the real-owner stub, `nop`).
    pub c_owner_patched: Cell<[u8; OWNER_CALL_BYTES]>,
    /// The surplus hand-over's destination load as we write it (`call` the rcx stub, `nop` x2).
    pub c_dest_patched: Cell<[u8; C_DEST_BYTES]>,
    /// The money's destination after an owner call: the owner when it is a player's own faction, else X4's player
    /// faction. Written by every owner call (any simulation thread); the stubs read it by its address.
    pub dest: Cell<Address>,
    /// Owner calls answered as a player's own company (interlocked).
    pub company: AtomicI64,
    /// Owner calls whose owner was X4's player faction itself (interlocked).
    pub same: AtomicI64,
    /// Owner calls asked (interlocked).
    pub asked: AtomicI64,
    /// A container's owner (C tests set it; else ui_trade's).
    pub owner_test: Cell<Option<OwnerFn>>,
    /// X4's player faction cell (C tests set it; else ui_trade's).
    pub cell_test: Cell<Option<CellFn>>,
    /// A faction is a player's own (C tests set it; else faction_present's).
    pub pool_test: Cell<Option<PoolFn>>,
}

/// The one state.
pub static STATE: State = State {
    armed: Flag::new(false),
    installed: Flag::new(false),
    why: Cell::new(CText::of(c"-")),
    page: Cell::new(None),
    a_owner_patched: Cell::new([0; OWNER_CALL_BYTES]),
    a_dest_patched: Cell::new([0; A_DEST_BYTES]),
    b_owner_patched: Cell::new([0; OWNER_CALL_BYTES]),
    b_dest_patched: Cell::new([0; B_DEST_BYTES]),
    c_owner_patched: Cell::new([0; OWNER_CALL_BYTES]),
    c_dest_patched: Cell::new([0; C_DEST_BYTES]),
    dest: Cell::new(Address::NULL),
    company: AtomicI64::new(0),
    same: AtomicI64::new(0),
    asked: AtomicI64::new(0),
    owner_test: Cell::new(None),
    cell_test: Cell::new(None),
    pool_test: Cell::new(None),
};
