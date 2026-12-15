//! Walk one suspended Windows context without allocating or resolving a module.
use x4::Address;
use x4::thread::Context;

use super::c_api;
use super::modules_find::{entry, module_of};
use super::state::STATE;
use super::types::UNKNOWN;

/// Walk termination codes used by the native fixture and the truncation counter.
pub const LIMIT: i32 = 1;
/// The stack reached a zero return address.
const END: i32 = 0;
/// A frame did not belong to a cached module.
const OUTSIDE: i32 = 2;
/// The stack pointer left the thread bounds.
const BAD_STACK: i32 = 3;

/// Record each instruction before checking its module and stack bounds. The context is advanced
/// in place, including on the final iteration when the output fills.
pub fn walk(context: &mut Context, lo: u64, hi: u64, pcs: &mut [usize], why: &mut i32) -> usize {
    *why = LIMIT;
    for (i, slot) in pcs.iter_mut().enumerate() {
        let pc = context.rip() as usize;
        if pc == 0 {
            *why = END;
            return i;
        }
        *slot = pc;
        let index = module_of(pc);
        if index == UNKNOWN {
            *why = OUTSIDE;
            return i + 1;
        }
        let sp = context.rsp();
        if sp < lo || sp.wrapping_add(8) > hi {
            *why = BAD_STACK;
            return i + 1;
        }
        let module = STATE.modules.at(index as usize);
        // A return address may immediately follow its caller. Only the lookup uses the previous byte.
        let lookup = if i == 0 { pc } else { pc - 1 };
        if let Some(record) = entry(module, lookup) {
            c_api::unwind(context, module.base, pc, record);
        } else {
            let rip = Address::new(sp as usize).load_plain::<u64>();
            c_api::pop_leaf(context, rip);
        }
        if context.rip() != 0 && !(lo..=hi).contains(&context.rsp()) {
            *why = BAD_STACK;
            return i + 1;
        }
    }
    pcs.len()
}
