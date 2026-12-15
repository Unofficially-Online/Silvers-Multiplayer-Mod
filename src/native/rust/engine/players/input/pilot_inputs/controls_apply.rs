//! Hold one share of the game's control deactivation count for the duration of the input window.
use x4::{Address, CText};

use super::c_api::{self as c, Authority, Refresh};

/// The relevant fields at a particular controller, captured by the caller for this pass.
pub struct Controls {
    /// Address of the control deactivation counter.
    pub counter: Address,
    /// Address of the active input contexts.
    pub contexts: Address,
    /// Callback for recalculating input contexts.
    pub refresh: Option<Refresh>,
    /// Whether the control pass is active.
    pub present: i32,
}

impl Controls {
    /// The refresh entry receives a normalized byte even though the stored presence is an int.
    fn refresh(&self) {
        self.refresh.expect("pilot refresh")(i8::from(self.present != 0));
    }

    /// First claim an outstanding request so that refresh will withdraw it.
    pub(super) fn withdraw(&self) {
        self.contexts.store_plain(1u8);
        self.refresh();
    }

    /// Add one share and roll it back unless both the count and the request flag confirm the change.
    pub fn take(&self) -> bool {
        if c::controls_owned.get() != 0 || self.refresh.is_none() {
            return false;
        }
        let Some(count) = self.counter.read::<u32>().filter(|&n| n != u32::MAX) else {
            return false;
        };
        self.counter.store_plain(count + 1);
        self.withdraw();
        if c::read_seen(self.counter) == 0
            || c::controls_seen.get() != count + 1
            || self.contexts.read::<u8>() != Some(0)
        {
            self.counter.store_plain(count);
            self.refresh();
            return false;
        }
        c::controls_owned.set(1);
        c::controls_base.set(count);
        c::keep_counter(self.counter);
        c::controls_present.set(self.present);
        true
    }

    /// A foreign owner removed the last share. Take it again and sample the new request state.
    fn retake(&self) -> Option<(u32, u8)> {
        self.counter.store_plain(1u32);
        self.withdraw();
        c::count_retake();
        let count = self.counter.read::<u32>().filter(|&n| n != 0)?;
        let requested = self.contexts.read::<u8>()?;
        c::controls_seen.set(count);
        c::controls_contexts.set(u32::from(requested));
        c::controls_base.set(0);
        Some((count, requested))
    }

    /// Check flight control before attempting a repair, and check authority last.
    pub fn check(&self, flight: Address, authority: Authority) -> bool {
        if c::controls_owned.get() == 0 {
            return false;
        }
        let Some(mut count) = self.counter.read::<u32>() else {
            return false;
        };
        let Some(mut requested) = self.contexts.read::<u8>() else {
            return false;
        };
        let Some(control) = flight.read::<u8>() else {
            return false;
        };
        c::controls_seen.set(count);
        c::controls_contexts.set(u32::from(requested));
        c::controls_flight.set(u32::from(control));
        c::controls_present.set(self.present);
        if control != 0 {
            return false;
        }
        if count == 0 {
            let Some(new) = self.retake() else {
                return false;
            };
            (count, requested) = new;
        }
        if requested != 0 {
            self.refresh();
            c::count_refresh();
            if self.contexts.read::<u8>() != Some(0) {
                return false;
            }
            c::controls_contexts.set(0);
        }
        if count > c::controls_base.get().wrapping_add(1) {
            c::count_ui_pass();
        }
        if let Some(allowed) = authority.call() {
            c::controls_authority.set(u32::from(allowed));
            if c::controls_authority.get() == 0 {
                return false;
            }
        }
        true
    }

    /// Release only the window's own share. A failed read leaves ownership intact.
    pub fn release(&self) {
        if c::controls_owned.get() == 0 || self.refresh.is_none() {
            return;
        }
        let Some(count) = self.counter.read::<u32>() else {
            return;
        };
        if count != 0 {
            self.counter.store_plain(count - 1);
            self.refresh();
        }
        c::controls_owned.set(0);
        c::keep_counter(Address::NULL);
    }
}

/// During capture an extra share belongs to a menu, map or other view.
pub fn ui_hold() -> bool {
    c::controls_owned.get() != 0
        && !c::counter().is_null()
        && c::counter().read::<u32>().is_some_and(|n| n > c::controls_base.get().wrapping_add(1))
}

/// Record a join-side sample with the original all-ones defaults for unreadable values.
pub fn note(
    side: CText,
    tick: u64,
    counter: Address,
    contexts: Address,
    flight: Address,
    authority: Authority,
) {
    let mut count = u32::MAX;
    let mut requested = u8::MAX;
    let mut control = u8::MAX;
    c::read_count(counter, &mut count);
    c::read_flag(contexts, &mut requested);
    c::read_flag(flight, &mut control);
    let auth = authority.call().map_or(-1, i32::from);
    let mut row = c::controls_row();
    row.append_ctext(side).append_text(":").append_u64(tick);
    row.append_text(":count=").append_uint(count);
    row.append_text(":requested=").append_uint(u32::from(requested));
    row.append_text(":flight=").append_uint(u32::from(control));
    row.append_text(":authority=").append_int(auth);
    row.append_text(":owned=").append_int(c::controls_owned.get());
    row.append_text(":controller=").append_int(i32::from(authority.present()));
}
