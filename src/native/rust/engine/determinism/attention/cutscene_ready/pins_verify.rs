//! The pins: X4's ready post (with the site's bytes as X4 has them), the manager's frame update, the deferred
//! post, the string copy, and the event's GetType in its vtable (C's cr_pins).
use x4::data::{cutscene, cutscene_manager, cutscene_ready_event, event, event_source, std_string};
use x4::{Address, image, mem, require};

use super::state::STATE;
use super::types::ORIGINAL;

/// Bytes of X4's ready post that are pinned.
const POST_BYTES: usize = cutscene::proposed::function::POST_READY.size as usize;

/// Whether this build's code is the one the module was written for; checked once (C's cr_pins).
pub fn pins_verify() -> bool {
    if STATE.pins_checked.get() == 0 {
        let post = &cutscene::proposed::function::POST_READY;
        let mut copy = [0u8; POST_BYTES];
        let mut ok = image::address(post.rva).read_into(&mut copy);
        if ok {
            // The site as X4 has it.
            let at = (cutscene::proposed::site::POST_READY_SITE_10D7A82.rva - post.rva) as usize;
            copy[at..at + 2].copy_from_slice(&ORIGINAL.to_le_bytes());
        }
        ok = ok
            && mem::hash_ok(&copy, post.sha())
            && require::pin_ok(&cutscene_manager::proposed::function::FRAME_UPDATE)
            && require::pin_ok(&event_source::function::POST_EVENT_DEFERRED)
            && require::pin_ok(&std_string::proposed::function::COPY_CONSTRUCT);
        if ok {
            // The event vtable's slot 1 is its GetType.
            let slot =
                image::address(cutscene_ready_event::global::VTABLE.rva).offset(event::slot::TYPE.offset());
            ok =
                slot.read::<Address>() == Some(image::address(cutscene_ready_event::proposed::rva::GET_TYPE));
        }
        STATE.pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}
