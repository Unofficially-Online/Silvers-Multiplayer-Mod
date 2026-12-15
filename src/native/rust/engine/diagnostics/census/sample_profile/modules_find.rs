//! Cache the mapped images and their exception directories on the UI thread. During a walk all
//! lookups are binary searches in this cache, with no calls to the loader.
use x4::{Address, os};

use super::c_api;
use super::state::STATE;
use super::types::{MODULES, Module, UNKNOWN};

/// Size of the three relative offsets in a Windows runtime function entry.
const ENTRY_BYTES: usize = size_of::<[u32; 3]>();

/// Retain the image even when its exception directory is absent or out of range.
fn describe(base: usize) -> Option<Module> {
    let image = Address::new(base);
    if image.is_null() || c_api::dos_signature(image) == 0 {
        return None;
    }
    let offset = c_api::nt_offset(image);
    if !(1..=4096).contains(&offset) {
        return None;
    }
    let nt = image.offset(offset as usize);
    if c_api::nt_signature(nt) == 0 || c_api::pe64(nt) == 0 {
        return None;
    }
    let size = c_api::image_size(nt);
    let rva = c_api::directory_rva(nt);
    let bytes = c_api::directory_size(nt);
    let mut module = Module { base, end: base.wrapping_add(size as usize), ..Module::EMPTY };
    if rva != 0 && bytes as usize >= ENTRY_BYTES && rva.wrapping_add(bytes) <= size {
        module.table = base.wrapping_add(rva as usize);
        module.count = bytes / ENTRY_BYTES as u32;
    }
    Some(module)
}

/// Snapshot the loaded modules and locate both the designated game image and our own code.
pub fn tables(game: usize) -> bool {
    let Some(n) = c_api::enumerate() else {
        return false;
    };
    let own = os::module_of(c_api::sampler_code()).map_or(0, Address::value);
    let mut count = 0;
    for i in 0..n.min(MODULES) {
        if let Some(module) = describe(STATE.handles.at(i)) {
            STATE.modules.set_at(count, module);
            count += 1;
        }
    }
    STATE.modules.with_mut(|table| table[..count].sort_unstable_by_key(|m| m.base));
    STATE.module_count.set(count as u32);
    STATE.x4.set(UNKNOWN);
    STATE.own.set(UNKNOWN);
    for i in 0..count {
        let module = STATE.modules.at(i);
        if module.base == game {
            STATE.x4.set(i as u32);
        }
        if module.base == own {
            STATE.own.set(i as u32);
        }
    }
    let index = STATE.x4.get();
    index != UNKNOWN && STATE.modules.at(index as usize).table != 0
}

/// Last base at or below the instruction, provided the image covers it.
pub fn module_of(pc: usize) -> u32 {
    let mut lo = 0;
    let mut hi = STATE.module_count.get() as usize;
    while lo < hi {
        let mid = (lo + hi) / 2;
        if STATE.modules.at(mid).base <= pc {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if lo != 0 && pc < STATE.modules.at(lo - 1).end { (lo - 1) as u32 } else { UNKNOWN }
}

/// Find the exception directory record that contains this instruction. The end offset is exclusive.
pub fn entry(module: Module, pc: usize) -> Option<Address> {
    if module.table == 0 || !module.contains(pc) {
        return None;
    }
    let offset = (pc - module.base) as u32;
    let mut lo = 0;
    let mut hi = module.count as usize;
    while lo < hi {
        let mid = (lo + hi) / 2;
        let at = Address::new(module.table).offset(mid * ENTRY_BYTES);
        if offset < at.load_plain::<u32>() {
            hi = mid;
        } else if offset >= at.offset(4).load_plain::<u32>() {
            lo = mid + 1;
        } else {
            return Some(at);
        }
    }
    None
}

/// Follow up to eight parent records for chained fragments. Stop at the last in-bounds entry.
pub fn owner(module: Module, mut function: Address) -> u32 {
    for _ in 0..8 {
        let offset = function.offset(8).load_plain::<u32>() & !1;
        let info = Address::new(module.base).offset(offset as usize);
        if info.offset(4).value() > module.end || (info.load_plain::<u8>() >> 3) & 4 == 0 {
            break;
        }
        let codes = (usize::from(info.offset(2).load_plain::<u8>()) + 1) & !1;
        let parent = info.offset(4 + codes * 2);
        if parent.offset(ENTRY_BYTES).value() > module.end {
            break;
        }
        function = parent;
    }
    function.load_plain()
}
