//! X4's set of input context requests in the input object: whether it holds a (context, requester) pair, read
//! by walking its tree as X4 links it (three links per node), every node at most once.
use x4::Address;
use x4::data::{input, input_context_node, input_context_set};

use super::types::CONTEXT_WALK;
use super::{input_object, read_pointer};

/// The set holds (context, requester): 1; not: 0; -1 unreadable or not the shape this reads (pfoot_context_held).
pub fn context_held(context: u32, requester: u32) -> i32 {
    let Some(input_of) = input_object() else { return -1 };
    let set = input_of.offset(input::proposed::CONTEXT_REQUESTS);
    let Some(total) = set.offset(input_context_set::proposed::REQUESTS_COUNT).read::<u64>() else {
        return -1;
    };
    if total > CONTEXT_WALK as u64 {
        return -1;
    }
    if total == 0 {
        return 0;
    }
    let root = match read_pointer(set.offset(input_context_set::proposed::ROOT.offset)) {
        Some(root) if !root.is_null() => root,
        _ => return -1,
    };
    let mut stack = [Address::new(0); CONTEXT_WALK];
    let mut seen = [Address::new(0); CONTEXT_WALK];
    let mut top = 0;
    let mut count = 0;
    stack[top] = root;
    top += 1;
    while top > 0 {
        top -= 1;
        let node = stack[top];
        if node.is_null() || node == set || seen[..count].contains(&node) {
            continue;
        }
        if count >= CONTEXT_WALK {
            return -1;
        }
        seen[count] = node;
        count += 1;
        let mut links = [0usize; 3];
        let mut value = [0u32; 2];
        if !node.read_slice(&mut links)
            || !node.offset(input_context_node::proposed::REQUEST_VALUE).read_slice(&mut value)
        {
            return -1;
        }
        if value[0] == context && value[1] == requester {
            return 1;
        }
        for link in links.map(Address::new) {
            if !link.is_null() && link != set && top < CONTEXT_WALK {
                stack[top] = link;
                top += 1;
            }
        }
    }
    0
}
