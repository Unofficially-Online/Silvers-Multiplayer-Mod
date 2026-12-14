//! The inverse index admits repeated observations of one mapping but rejects aliases.
use x4::Address;

use super::c_api as c;
use super::types::{ACTORS, ENTRIES, PROBES};

/// Stop on the first matching key or the first empty entry.
fn probe(saved: u64) -> Option<(usize, bool)> {
    let bucket = c::bucket(saved) as usize;
    for probe in 0..PROBES {
        let i = (bucket + probe) & (ENTRIES - 1);
        let key = c::key(i);
        if key == saved || key == 0 {
            return Some((i, key == saved));
        }
    }
    None
}

/// A repeat does not consume capacity, even when the table is half full.
pub fn record(saved: u64, runtime: u64) -> bool {
    if c::index_present() == 0 || saved == 0 || runtime == 0 {
        return false;
    }
    let Some((i, found)) = probe(saved) else {
        return false;
    };
    if found {
        return c::value(i) == runtime;
    }
    if c::index_count.get() as usize >= ENTRIES / 2 {
        return false;
    }
    c::store_entry(i, saved, runtime);
    c::index_count.set(c::index_count.get() + 1);
    true
}

/// Missing entries resolve to the null runtime ID.
pub fn lookup(saved: u64) -> u64 {
    if c::index_present() != 0
        && saved != 0
        && let Some((i, true)) = probe(saved)
    {
        return c::value(i);
    }
    0
}

/// The gate checks these conditions again before attaching an object to its fixture row.
fn late_or_empty(object: Address, runtime: u64) -> bool {
    c::count() != 0 || object.is_null() || runtime == 0 || c::boot_phase() >= 3
}

/// Both checks run under the import lock and can independently count a failure.
pub fn capture(object: Address, runtime: u64, saved: u64) {
    if c::configured.get() == 0 {
        return;
    }
    c::lock_import();
    if late_or_empty(object, runtime) || !record(saved, runtime) {
        c::count_failure();
    }
    if let Some(i) = (0..ACTORS).find(|&i| c::saved(i) == saved) {
        if c::imports_for(i) != 0 || late_or_empty(object, runtime) {
            c::count_failure();
        } else {
            c::save_object(i, object);
            c::save_runtime(i, runtime);
            c::imported(i);
        }
    }
    c::unlock_import();
}
