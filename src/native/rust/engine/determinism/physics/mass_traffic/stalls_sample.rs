//! Sample a delayed pass without doing any reporting while the thread is suspended.
use x4::{Address, gate, thread};

use super::c_api::{self, PassRef};
use super::types::FRAMES;
use super::x4_needs;

/// Cache the unique TLS slot, preserving the last matching thread id even for duplicate names.
pub fn find_thread(pass: PassRef) {
    let name = pass.fields().thread.get();
    let found = c_api::find_thread(name);
    if found.id != 0 {
        pass.fields().thread_id.set(found.id);
    }
    pass.fields().slot.set(found.slot.unwrap_or(Address::NULL));
}

/// One suspended thread's instruction pointer and at most six candidate return addresses.
struct Sample {
    /// Image offset of the suspended instruction, or the maximum value if unavailable.
    rip: u32,
    /// Candidate return offsets in stack order.
    stack: [u32; FRAMES],
    /// Number of valid offsets at the start of the array.
    depth: usize,
}

/// Read at most eight consecutive 512-byte chunks and stop at the first unreadable chunk.
fn collect(context: Option<&thread::Context>) -> Sample {
    let mut sample = Sample { rip: u32::MAX, stack: [0; FRAMES], depth: 0 };
    let Some(context) = context else {
        return sample;
    };
    sample.rip = x4_needs::rva(context.rip());
    let stack = Address::new(context.rsp() as usize);
    for chunk in 0..8 {
        let Some(words) = stack.offset(chunk * size_of::<[u64; 64]>()).read::<[u64; 64]>() else {
            break;
        };
        for word in words {
            let rva = x4_needs::rva(word);
            if x4_needs::in_text(rva) {
                sample.stack[sample.depth] = rva;
                sample.depth += 1;
                if sample.depth == FRAMES {
                    return sample;
                }
            }
        }
    }
    sample
}

/// Update diagnostics only after resume. A tie replaces the previous longest sample.
pub fn sample(pass: PassRef, elapsed: u64) {
    if pass.fields().thread_id.get() == 0 && pass.fields().slot.get().is_null() {
        find_thread(pass);
    }
    let id = pass.fields().thread_id.get();
    if id == 0 {
        return;
    }
    let Some(sample) = thread::sample(id, thread::CONTROL | thread::INTEGER, collect) else {
        return;
    };
    pass.fields().stalls.bump();
    if elapsed >= pass.fields().stall_ms.get() {
        pass.fields().stall_ms.set(elapsed);
        pass.fields().stall_tick.set(gate::tick());
        pass.fields().stall_rip.set(sample.rip);
        pass.fields().stall_depth.set(sample.depth as u32);
        pass.fields().stall_stack.set(sample.stack);
    }
}
