//! The decoded plan at the apply: the station still is a container with the same planned sequence and plot, and
//! every name finds its macro and connections (C's uicons_prepare).
use x4::data::{component, container};
use x4::{Address, CText};

use super::names_read::{find_connection, find_macro, macro_name};
use super::sequences_read::{fingerprint, is, planned, plot};
use super::state::STATE;
use super::types::Name;

/// The plan is ready on `object` (the station `container` maps to): Ok, or Err(why) when it is skipped (the same
/// on every client). The entries' resolved macros and connections are written as they are found.
pub fn resolve(object: Address, container: u64) -> Result<(), CText> {
    if !is(object, component::slot::IS_REAL_CLASS, container::proposed::CLASS_CONTAINER) {
        return Err(CText::of(c"container"));
    }
    if fingerprint(planned(object)) != STATE.plan_base.get() {
        return Err(CText::of(c"plan_changed"));
    }
    if plot(container) != STATE.plan_plot.get() {
        return Err(CText::of(c"plot_changed"));
    }
    for index in 0..STATE.plan_count.get() as usize {
        let mut entry = STATE.plan_entries.at(index);
        let mut name: Name = [0; _];
        let wanted = entry.macro_name.bytes().expect("plan entry macro");
        entry.macro_at = find_macro(wanted);
        STATE.plan_entries.set_at(index, entry);
        let found = !entry.macro_at.is_null()
            && macro_name(entry.macro_at, &mut name).is_some_and(|n| &name[..n] == wanted);
        if !found {
            return Err(CText::of(c"macro"));
        }
        entry.connection_at = match entry.connection.bytes() {
            Some(connection) => find_connection(entry.macro_at, connection),
            None => Address::NULL,
        };
        STATE.plan_entries.set_at(index, entry);
        if !entry.connection.is_null() && entry.connection_at.is_null() {
            return Err(CText::of(c"connection"));
        }
        entry.predecessor_connection_at = match entry.predecessor_connection.bytes() {
            Some(connection) => {
                let predecessor = STATE.plan_entries.at(entry.predecessor as usize);
                find_connection(predecessor.macro_at, connection)
            }
            None => Address::NULL,
        };
        STATE.plan_entries.set_at(index, entry);
        if !entry.predecessor_connection.is_null() && entry.predecessor_connection_at.is_null() {
            return Err(CText::of(c"connection"));
        }
    }
    Ok(())
}
