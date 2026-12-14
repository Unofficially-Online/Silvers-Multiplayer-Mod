//! Reading the camera's chain of movement controllers with guarded reads: which classes are on it, and where the
//! head link sits.
use x4::Address;
use x4::data::camera_movement_controller as link;

use super::state::STATE;
use super::types::{Chain, LINKS_BOUND, known};

/// The word at `at` as C's `read_local(at, &word, 8)` leaves it in a word that held 0: the bytes read before a fault
/// stay (the answer is false then).
fn read_word(at: Address) -> (bool, Address) {
    let mut bytes = [0u8; 8];
    let ok = at.read_into(&mut bytes);
    (ok, Address::new(usize::from_le_bytes(bytes)))
}

/// Whether `vtable` is one of the three known link classes' (C's `vt == v0 || vt == v1 || (v2 && vt == v2)`).
fn is_known(vtable: Address, vtables: &[Address; 3]) -> bool {
    vtable == vtables[known::UI_ANCHOR]
        || vtable == vtables[known::HEAD]
        || (!vtables[known::SHAKE].is_null() && vtable == vtables[known::SHAKE])
}

/// Walks the chain from `head` (pwcam_seated_chain): Seated when every link is a UI anchor, head or shake link,
/// else the first other vtable as read.
pub fn seated_chain(head: Address) -> Chain {
    let vtables = STATE.vtables.get();
    let mut link = head;
    let mut shake = false;
    let mut n = 0;
    while !link.is_null() && n < LINKS_BOUND {
        let (read, vtable) = read_word(link);
        if !read || !is_known(vtable, &vtables) {
            return Chain::Other(vtable);
        }
        if !vtables[known::SHAKE].is_null() && vtable == vtables[known::SHAKE] {
            shake = true;
        }
        let (read, next) = read_word(link.offset(link::proposed::NEXT));
        if !read {
            return Chain::Other(Address::new(0));
        }
        link = next;
        n += 1;
    }
    // On client k a long chain comes off whole: its shakes would land on the UI.
    Chain::Seated { shake, longer: !link.is_null() }
}

/// The head link's place on the chain from `head`: 0 the first, 1.. later, -1 none or unreadable (pwcam_head_at).
pub fn head_at(head: Address) -> i32 {
    let head_vtable = STATE.vtables.get()[known::HEAD];
    let mut link = head;
    let mut n: i32 = 0;
    while !link.is_null() && n < LINKS_BOUND as i32 {
        let Some(vtable) = link.read::<usize>() else {
            return -1;
        };
        let Some(next) = link.offset(link::proposed::NEXT).read::<usize>() else {
            return -1;
        };
        if Address::new(vtable) == head_vtable {
            return n;
        }
        link = Address::new(next);
        n += 1;
    }
    -1
}
