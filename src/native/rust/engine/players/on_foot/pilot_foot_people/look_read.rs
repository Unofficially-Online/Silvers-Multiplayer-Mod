//! Read-only diagnostics shared by person targeting and the room scanner's Lua method.
use x4::data::{component, entity, npc, player};
use x4::{Address, Row};

/// The fields sampled before writing the result. A missing player leaves the stance unknown.
pub struct Look {
    /// The component vtable matches the NPC type.
    npc: bool,
    /// The person's current attention level.
    attention: i32,
    /// Whether X4 has created a physics body to pick.
    body: bool,
    /// The entity flags used by the body's presence test.
    flags: u32,
    /// Whether an animation state is present.
    animation: bool,
    /// The runtime ID of the person's parent, zero if unknown.
    room: u64,
    /// The runtime ID of the local player's parent, zero if unknown.
    player_room: u64,
    /// The person's parent is in the local player's ancestor chain.
    in_tree: bool,
    /// One on foot, zero seated, or minus one if unavailable.
    foot: i32,
}

/// Read a component parent, ending the walk on an unreadable link.
fn parent(object: Address) -> Address {
    object.offset(component::PARENT.offset).read::<Address>().unwrap_or(Address::NULL)
}

/// Resolve a parent to a stable ID for the script, or zero.
fn runtime_id(object: Address) -> u64 {
    if object.is_null() {
        return 0;
    }
    object.offset(component::RUNTIME_ID.offset).read::<u64>().unwrap_or(0)
}

/// Check ancestry within the same bounded walk as the C reader.
fn in_tree(player: Address, room: Address) -> bool {
    let mut at = parent(player);
    for _ in 0..32 {
        if at.is_null() {
            break;
        }
        if at == room {
            return true;
        }
        at = parent(at);
    }
    false
}

/// Compare the current control position to the standing sentinel.
fn stance(own: Address, none: Address) -> Option<i32> {
    if none.is_null() {
        return None;
    }
    let position = own.offset(player::CONTROL_POSITION).read::<i32>()?;
    Some(i32::from(position == none.read::<i32>()?))
}

/// Require all the person's own fields, even for a component with a different vtable.
pub fn read(person: Address, own: Address, vtable: Address, none: Address) -> Option<Look> {
    if person.is_null() {
        return None;
    }
    let npc = person.read::<Address>()? == vtable;
    let attention = person.offset(component::ATTENTION.offset).read::<i32>()?;
    let flags = person.offset(entity::FLAGS).read::<u32>()?;
    let body = !person.offset(npc::PHYSICS_BODY).read::<Address>()?.is_null();
    let animation = !person.offset(npc::ANIMATION_STATE).read::<Address>()?.is_null();
    let at = person.offset(component::PARENT.offset).read::<Address>()?;
    let room = runtime_id(at);
    let mut player_room = 0;
    let mut in_player_tree = false;
    let mut foot = -1;
    if !own.is_null() {
        player_room = runtime_id(parent(own));
        in_player_tree = in_tree(own, at);
        foot = stance(own, none).unwrap_or(-1);
    }
    Some(Look { npc, attention, body, flags, animation, room, player_room, in_tree: in_player_tree, foot })
}

impl Look {
    /// Keep the exact space-separated fields consumed by the conversation scripts.
    pub fn write(&self, row: &mut Row) {
        let same = self.room != 0 && self.room == self.player_room;
        let hidden = self.flags & entity::proposed::FLAG_NO_TRIGGER != 0;
        row.append_text("npc=").append_int(i32::from(self.npc));
        row.append_text(" attention=").append_int(self.attention);
        row.append_text(" body=").append_int(i32::from(self.body));
        row.append_text(" flags=0x").append_hex(self.flags);
        row.append_text(" nobody_flag=").append_int(i32::from(hidden));
        row.append_text(" anim=").append_int(i32::from(self.animation));
        row.append_text(" parent=0x").append_hex_u64(self.room);
        row.append_text(" player_parent=0x").append_hex_u64(self.player_room);
        row.append_text(" same_parent=").append_int(i32::from(same));
        row.append_text(" in_player_tree=").append_int(i32::from(self.in_tree));
        row.append_text(" foot=").append_int(self.foot);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Two missing parents must not be reported as a shared room.
    #[test]
    fn absent_parents_are_never_the_same_room() {
        let mut bytes = [0; 320];
        let mut row = Row::begin(&mut bytes);
        Look {
            npc: true,
            attention: 9,
            body: false,
            flags: entity::proposed::FLAG_NO_TRIGGER,
            animation: false,
            room: 0,
            player_room: 0,
            in_tree: false,
            foot: -1,
        }
        .write(&mut row);
        let n = row.end() as usize;
        let text = core::str::from_utf8(&bytes[..n]).unwrap();
        assert!(text.contains("nobody_flag=1"));
        assert!(text.ends_with(" same_parent=0 in_player_tree=0 foot=-1"));
    }
}
