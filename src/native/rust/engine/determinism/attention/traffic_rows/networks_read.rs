//! Read the separate first object, then every readable non-null pointer in the network vector.
use x4::Address;

use super::x4_needs;

/// Limit used by every internal walk, independent of the C caller's buffer length.
pub const LIMIT: usize = 128;

/// Give the caller each object as it is found, stopping writes at the caller's capacity.
pub fn walk(network: Address, cap: u32, mut save: impl FnMut(u32, Address)) -> u32 {
    if network.is_null() {
        return 0;
    }
    let Some(first) = x4_needs::first(network) else {
        return 0;
    };
    let mut found = 0;
    if !first.is_null() && cap != 0 {
        save(found, first);
        found += 1;
    }
    let Some((base, count)) = x4_needs::vector(network) else {
        return found;
    };
    for i in 0..count {
        if found == cap {
            break;
        }
        let at = base.offset((i as usize).wrapping_mul(size_of::<Address>()));
        if let Some(object) = at.read::<Address>().filter(|p| !p.is_null()) {
            save(found, object);
            found += 1;
        }
    }
    found
}

/// One walk completed before any object fields are examined.
pub struct Objects {
    /// Network order, including repeated pointers.
    objects: [Address; LIMIT],
    /// Number of valid entries.
    count: usize,
}

impl Objects {
    /// Collect one pass's local array.
    pub fn read(network: Address) -> Self {
        let mut objects = [Address::NULL; LIMIT];
        let count = walk(network, LIMIT as u32, |i, p| objects[i as usize] = p);
        Self { objects, count: count as usize }
    }

    /// The entries supplied by the walk.
    pub fn entries(&self) -> &[Address] {
        &self.objects[..self.count]
    }
}
