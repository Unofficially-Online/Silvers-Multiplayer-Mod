//! Opt-in Move experiments hosted by already registered modules. Each has an independent mode and row.
//! Only the frame thread can arm, compare or write counters. Other threads always take the old path.
use crate::determinism::cut_rows::Counter;
use x4::lua::Lua;
use x4::{AtomicU32, Cell, Ordering, Row, gate};

/// The reference result always decides when verifying.
pub const VERIFY: u32 = 1;
/// The optimized result may decide when selected explicitly.
pub const ACTIVE: u32 = 2;

/// One independently switchable change with its own unit of saved work.
pub struct Cut {
    /// The selected mode, zero by default.
    mode: AtomicU32,
    /// Calls reaching this decision.
    calls: Cell<u64>,
    /// Calls that would avoid work.
    hits: Cell<u64>,
    /// Actual side-by-side comparisons.
    comparisons: Cell<u64>,
    /// A mismatch always disables the shortcut.
    mismatches: Cell<u64>,
    /// Avoidable work in verify, avoided work in active.
    saved: Cell<u64>,
    /// Independent of the per-arm status window.
    pub proof: &'static Counter,
    /// Label including the unit in the status line.
    unit: &'static str,
}

impl Cut {
    /// An off switch without a published state.
    pub const fn new(unit: &'static str, proof: &'static Counter) -> Self {
        Self {
            mode: AtomicU32::new(0),
            calls: Cell::new(0),
            hits: Cell::new(0),
            comparisons: Cell::new(0),
            mismatches: Cell::new(0),
            saved: Cell::new(0),
            unit,
            proof,
        }
    }

    /// The off path only loads one flag.
    #[inline]
    pub fn mode(&self) -> u32 {
        let mode = self.mode.load(Ordering::Relaxed);
        if mode != 0 && gate::on_frame_thread() { mode } else { 0 }
    }

    /// Record a successful decision or disarm immediately on an unequal result.
    pub fn note(&self, avoided: u64, compared: Option<bool>) {
        self.calls.bump();
        if let Some(equal) = compared {
            self.comparisons.bump();
            if !equal {
                self.mismatches.bump();
                self.proof.mode(0);
                self.mode.store(0, Ordering::Relaxed);
                return;
            }
        }
        if avoided != 0 {
            self.hits.bump();
            self.proof.avoided(avoided);
            self.saved.set(self.saved.get().wrapping_add(avoided));
        }
    }

    /// Called through the owning module's Lua method with an explicit selector and a numeric operation.
    /// 0 off, 1 verify, 2 active, 3 counters. No shared gate table changes are needed.
    pub fn command(&self, lua: &mut Lua, init: impl FnOnce() -> bool) -> i32 {
        let op = lua.number(2);
        if !gate::on_frame_thread() {
            lua.push_nil();
        } else if op == 3.0 {
            let mut out = [0; 256];
            let mut row = Row::begin(&mut out);
            row.append_text("mode=")
                .append_uint(self.mode())
                .append_text(" calls=")
                .append_u64(self.calls.get())
                .append_text(" hits=")
                .append_u64(self.hits.get())
                .append_text(" comparisons=")
                .append_u64(self.comparisons.get())
                .append_text(" mismatches=")
                .append_u64(self.mismatches.get())
                .append_text(" ")
                .append_text(self.unit)
                .append_text("=")
                .append_u64(self.saved.get());
            let n = row.finish().min(255);
            lua.push_text(&out[..n]);
        } else if op == 0.0 {
            self.proof.mode(0);
            self.mode.store(0, Ordering::Relaxed);
            lua.push_flag(true);
        } else if (op == 1.0 || op == 2.0) && gate::active() && init() {
            self.calls.set(0);
            self.hits.set(0);
            self.saved.set(0);
            self.comparisons.set(0);
            self.mismatches.set(0);
            self.proof.mode(if op == 1.0 { 2 } else { 1 });
            self.mode.store(if op == 1.0 { VERIFY } else { ACTIVE }, Ordering::Relaxed);
            lua.push_flag(true);
        } else {
            lua.push_flag(false);
        }
        1
    }
}
