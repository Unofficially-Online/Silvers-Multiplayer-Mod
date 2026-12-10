//! A range's mouse sensitivity from X4's ordered map in the input object, looked up as X4's sensitivity reader
//! does (a lower-bound walk of its tree).
use x4::Address;
use x4::data::{input, input_sensitivity_map, input_sensitivity_node};

use super::read_pointer;
use super::types::SENSITIVITY_STEPS;

/// The mouse sensitivity of `range`; None when it is not in the map or unreadable (pfoot_sensitivity).
pub fn sensitivity(input_of: Address, range: i32) -> Option<f32> {
    let header = input_of.offset(input::proposed::SENSITIVITIES);
    let mut node = read_pointer(header.offset(input_sensitivity_map::proposed::ROOT.offset))?;
    let mut found = header;
    let mut steps = 0;
    while !node.is_null() && steps < SENSITIVITY_STEPS {
        let key = node.offset(input_sensitivity_node::proposed::RANGE.offset).read::<i32>()?;
        let next = if key < range {
            read_pointer(node.offset(input_sensitivity_node::proposed::RIGHT.offset))?
        } else {
            found = node;
            read_pointer(node.offset(input_sensitivity_node::proposed::LEFT.offset))?
        };
        node = next;
        steps += 1;
    }
    if found == header {
        return None;
    }
    let key = found.offset(input_sensitivity_node::proposed::RANGE.offset).read::<i32>()?;
    if key != range {
        return None;
    }
    found.offset(input_sensitivity_node::proposed::SENSITIVITY.offset).read::<f32>()
}
