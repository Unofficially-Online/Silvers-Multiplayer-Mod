//! What the own predict HUD keeps. UI thread (X4's frame thread) only; the status row reads it there too.
use x4::{CText, Cell, Flag};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Armed for this session (gate.own_predict_hud_arm).
    pub armed: Flag,
    /// The displayed poses are in place until the scope's leave.
    pub open: Flag,
    /// own_predict's present scope answer at the enter (handed back at the leave).
    pub presented: Cell<i32>,
    /// render_display's follow scope answer at the enter (handed back at the leave).
    pub followed: Cell<i32>,
    /// Our UI move sits in X4's UI controller vtable entry (a client with no presentation).
    pub ui_installed: Flag,
    /// The last restore put X4's entry back.
    pub restored: Flag,
    /// Scope enters asked for.
    pub enters: Cell<u64>,
    /// Scopes opened.
    pub applied: Cell<u64>,
    /// Enters refused because a scope was open.
    pub nested: Cell<u64>,
    /// Scopes the Lua diagnostic found still open (written by own_predict's Lua).
    pub unbalanced: Cell<u64>,
    /// UI moves run through our entry.
    pub ui_calls: Cell<u64>,
    /// Diagnostic scopes opened while not armed.
    pub forced: Cell<u64>,
    /// Enters refused outside a UI entry of ours.
    pub outside: Cell<u64>,
    /// Why the last arm refused, "-" none (C tests set NULL).
    pub why: Cell<CText>,
}

/// The one state.
pub static STATE: State = State {
    armed: Flag::new(false),
    open: Flag::new(false),
    presented: Cell::new(0),
    followed: Cell::new(0),
    ui_installed: Flag::new(false),
    restored: Flag::new(false),
    enters: Cell::new(0),
    applied: Cell::new(0),
    nested: Cell::new(0),
    unbalanced: Cell::new(0),
    ui_calls: Cell::new(0),
    forced: Cell::new(0),
    outside: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
};
