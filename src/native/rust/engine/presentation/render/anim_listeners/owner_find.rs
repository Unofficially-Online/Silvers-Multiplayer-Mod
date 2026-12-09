//! The owner component of an animation controller: its timeline's owner runtime ID.
use x4::Address;
use x4::data::{animation_controller, animation_timeline};

/// The owner's runtime ID; 0 when unreadable (C: animl_owner).
pub fn owner(controller: Address) -> u64 {
    if controller.is_null() {
        return 0;
    }
    let Some(timeline) = controller.offset(animation_controller::proposed::TIMELINE).read::<usize>() else {
        return 0;
    };
    if timeline == 0 {
        return 0;
    }
    Address::new(timeline).offset(animation_timeline::proposed::OWNER_ID).read::<u64>().unwrap_or(0)
}
