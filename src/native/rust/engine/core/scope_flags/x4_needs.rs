//! The entry pins and the full function ranges for the stack test.
use x4::data::{camera, component, game_render};
use x4::facts::Function;
use x4::{Address, image};

use super::types::{CACHE, CAMERA, RENDER};

/// The body X4 must still have at arming time.
pub fn pin(index: usize) -> &'static Function {
    match index {
        CAMERA => &camera::proposed::pin::POST_EVENTS_97DFF0,
        CACHE => &component::function::BUILD_CACHE,
        RENDER => &game_render::proposed::pin::MOVE_121C1F0,
        _ => unreachable!(),
    }
}

/// The first instruction of this function in the running build.
pub fn entry(index: usize) -> Address {
    image::address(pin(index).rva)
}

/// A return address may equal the end, but never the entry. The camera pin covers only its start.
pub fn returned_from(index: usize, frame: usize) -> bool {
    let end = match index {
        CAMERA => camera::range::POST_EVENTS.hi,
        CACHE => pin(CACHE).rva + pin(CACHE).size,
        RENDER => game_render::range::MOVE.hi,
        _ => unreachable!(),
    };
    frame > entry(index).value() && frame <= image::address(end).value()
}

/// A complete walk ends in the system thread starter outside X4.
pub fn in_image(frame: usize) -> bool {
    frame >= image::base() as usize && frame < image::address(x4::data::image::rva::END).value()
}
