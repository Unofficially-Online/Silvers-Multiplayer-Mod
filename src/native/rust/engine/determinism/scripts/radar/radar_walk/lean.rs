//! Walk in chunks so excluded children never need their own child vectors.
//! Compute class hints only for the pinned after-filter. Accept and any unknown
//! descend questions still run in the original depth-first order.
use x4::{Address, Ordering, mem};

use super::c_api;
use super::children_find::{Out, ask, children_field, descend_after, descend_filter, push};
use super::scan_find::Scan;
use super::state::STATE;
use super::x4_needs::CONTAIN_SLOT;

/// Number of children fetched together.
const CHUNK: usize = 16;
/// Stride of pointers in the published vectors.
const WORD: usize = size_of::<usize>();

/// One depth-first scan, shared across all recursive calls.
struct Walk<'a> {
    /// Filters and input root.
    scan: &'a Scan,
    /// Bank selected by the radar thread.
    bank: usize,
    /// The two known constant functions.
    answers: [usize; 2],
    /// Bit zero enables classification, bits one and two exclude yes and no.
    bits: i32,
    /// Answered by the class table.
    known: i64,
    /// Answered by the after-filter itself.
    asked: i64,
    /// Visited and accepted objects.
    counts: &'a mut (i64, i64),
}

/// Only pinned answers can replace a call to the filter.
fn stop_hint(bits: i32, answers: [usize; 2], answer: usize) -> Option<bool> {
    if answer == answers[0] {
        Some(bits & 2 != 0)
    } else if answer == answers[1] {
        Some(bits & 4 != 0)
    } else {
        None
    }
}

impl Walk<'_> {
    /// Return a stop decision only for a pinned constant answer.
    fn classify(&self, child: Address) -> Option<bool> {
        if self.bits == 0 {
            return None;
        }
        let table = child.load_plain::<Address>();
        let answer = table.offset(CONTAIN_SLOT * WORD).load_plain::<usize>();
        stop_hint(self.bits, self.answers, answer)
    }

    /// Prefetch the chunk before visiting children in their original order.
    fn visit(&mut self, component: Address, out: &mut Out) {
        let field = children_field(component, self.bank);
        let mut at = field.load_plain::<Address>();
        let end = field.offset(WORD).load_plain::<Address>();
        while at.value() < end.value() {
            let n = ((end.value() - at.value()) / WORD).min(CHUNK);
            if n == 0 {
                return;
            }
            let mut hints = [None; CHUNK];
            let child_at = |i: usize| at.offset(i * WORD).load_plain::<Address>();
            for i in 0..n {
                let child = child_at(i);
                if !child.is_null() {
                    mem::prefetch(child);
                }
            }
            for (i, hint) in hints[..n].iter_mut().enumerate() {
                let child = child_at(i);
                if !child.is_null() {
                    *hint = self.classify(child);
                    if *hint != Some(true) {
                        mem::prefetch(children_field(child, self.bank));
                    }
                }
            }
            for (i, hint) in hints[..n].iter().enumerate() {
                let child = child_at(i);
                if !child.is_null() && *hint != Some(true) {
                    let vector = children_field(child, self.bank);
                    let first = vector.load_plain::<Address>();
                    if first.value() != vector.offset(WORD).load_plain::<usize>() {
                        mem::prefetch(first);
                    }
                }
            }
            for (i, &hint) in hints[..n].iter().enumerate() {
                let child = child_at(i);
                if !child.is_null() {
                    self.take(child, hint, out);
                }
            }
            at = at.offset(n * WORD);
        }
    }

    /// Ask the filters, append accepted objects and descend as directed.
    fn take(&mut self, child: Address, hint: Option<bool>, out: &mut Out) {
        self.counts.0 += 1;
        let descend = self.scan.descend;
        if !descend.is_null() && !descend_after(descend) && ask(descend_filter(descend), child) != 0 {
            return;
        }
        if ask(self.scan.accept, child) != 0 {
            push(out, child);
            self.counts.1 += 1;
        }
        if !descend.is_null() && descend_after(descend) {
            let stop = if let Some(stop) = hint {
                self.known += 1;
                stop
            } else {
                self.asked += 1;
                ask(descend_filter(descend), child) != 0
            };
            if stop {
                return;
            }
        }
        self.visit(child, out);
    }
}

/// Emit to either the native vector or check mode's comparison buffer.
pub fn walk(scan: &Scan, out: &mut Out, bank: usize, counts: &mut (i64, i64)) {
    let mut answers = [0; 2];
    let bits = c_api::answers(scan.descend, &mut answers);
    let mut walk = Walk { scan, bank, answers, bits, known: 0, asked: 0, counts };
    walk.visit(scan.component, out);
    if walk.known != 0 {
        STATE.known.fetch_add(walk.known, Ordering::SeqCst);
    }
    if walk.asked != 0 {
        STATE.asked.fetch_add(walk.asked, Ordering::SeqCst);
    }
}

#[cfg(test)]
mod tests {
    use super::stop_hint;

    /// Unrecognized classes still ask X4, and each known answer uses its own exclusion bit.
    #[test]
    fn pinned_answers_and_unknown_classes() {
        let answers = [11, 22];
        assert_eq!(stop_hint(3, answers, 11), Some(true));
        assert_eq!(stop_hint(3, answers, 22), Some(false));
        assert_eq!(stop_hint(5, answers, 22), Some(true));
        assert_eq!(stop_hint(7, answers, 33), None);
    }
}
