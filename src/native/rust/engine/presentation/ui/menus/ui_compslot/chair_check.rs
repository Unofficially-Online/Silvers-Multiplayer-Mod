//! Validate the local walking player's picked pilot position. An unknown occupant or transform refuses the click.
use core::ffi::{CStr, c_char};

use x4::data::{component, faction, player};
use x4::{Address, CText, image};

use super::c_api;
use super::classes_read::{CLASS_CONTROL, under};
use super::seats_resolve::seat_term_at;

/// Squared distance to the chair's local box. Preserve the game's multiplication and addition order.
pub fn gap2(walker: &[f32], chair: &[f32], bounds: &[f32]) -> f32 {
    let x = walker[0] - chair[0];
    let y = walker[1] - chair[1];
    let z = walker[2] - chair[2];
    let mut d = [0.0; 3];
    for i in 0..3 {
        let axis = &chair[4 * (i + 1)..];
        let offset = x * axis[0] + y * axis[1] + z * axis[2] - bounds[4 + i];
        let len2 = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2];
        if !offset.is_finite() || !(0.99..=1.01).contains(&len2) || !bounds[i].is_finite() || bounds[i] < 0.0
        {
            return -1.0;
        }
        let outside = offset.abs() - bounds[i];
        d[i] = if outside > 0.0 { outside } else { 0.0 };
    }
    d[0] * d[0] + (d[1] * d[1] + d[2] * d[2])
}

/// The camera's ray distance alone does not prove that the walker can reach the pilot chair.
fn reach(gap: f32) -> Result<(), &'static CStr> {
    if !gap.is_finite() || gap < 0.0 {
        Err(c"reach_unknown")
    } else if gap > 4.0 * 4.0 {
        Err(c"reach")
    } else {
        Ok(())
    }
}

/// The row's runtime ID stays zero if there is no object to read.
fn runtime(object: Address) -> u64 {
    let mut id = [0];
    if !object.is_null() {
        let _ = object.offset(component::RUNTIME_ID.offset).read_slice(&mut id);
    }
    id[0]
}

/// Snapshot of the local pick and the first failing term for seat_why.
struct Pick {
    /// The raw camera distance, including an unavailable reading.
    hit: f32,
    /// Component under the crosshair.
    component: Address,
    /// ID read when the camera pick was sampled.
    pick_id: u64,
    /// Position of the interactable part.
    position: i32,
    /// Pilot position read from this build.
    pilot: i32,
    /// Occupant's ID, zero for a vacant seat.
    occupant_id: u64,
    /// Whether the occupant belongs to the player's faction.
    owned: bool,
    /// Final authority to sit on this ship.
    sit: CText,
    /// Value for the seat event, zero when taking another ship.
    picked: i32,
    /// Squared distance from the player to the part's box.
    gap: f32,
}

impl Pick {
    /// Read the three camera fields in the same order as the native implementation.
    fn sample(&mut self, player_at: Address) -> Option<Address> {
        if player_at.is_null() {
            return None;
        }
        self.hit = player_at.offset(player::PICK_DISTANCE).read()?;
        self.component = player_at.offset(player::PICK_COMPONENT).read()?;
        let element = player_at.offset(player::PICK_ELEMENT).read()?;
        (self.hit.is_finite() && self.hit >= 0.0 && !self.component.is_null()).then_some(element)
    }

    /// Keep the first refusal. Read the pilot position even on an earlier refusal for the diagnostic row.
    fn part(&mut self, k: u32, player_at: Address, ship: Address) -> Result<Address, &'static CStr> {
        if ship.is_null() {
            return Err(c"no_ship");
        }
        let element = self.sample(player_at);
        self.pick_id = runtime(self.component);
        let element = element.ok_or(c"no_pick")?;
        if ship == c_api::slot_ship(k)
            && player_at.offset(player::proposed::SOFT_TARGET).read::<u64>() != Some(0)
        {
            return Err(c"target");
        }
        if !under(self.component, ship) || c_api::ship_of(self.component) != ship {
            return Err(c"pick_elsewhere");
        }
        let part = c_api::chair_part(element, &mut self.position);
        if part.is_null() {
            return Err(c"interactable");
        }
        Ok(part)
    }

    /// Require a known faction and distinguish a failed lookup from an empty chair.
    fn ownership(&mut self, base: Address, ship: Address) -> Result<(), &'static CStr> {
        if base.is_null() {
            return Err(c"owner");
        }
        let faction = image::address_in(base, faction::global::PLAYER_FACTION.rva)
            .read::<Address>()
            .filter(|v| !v.is_null() && c_api::chair_owner(ship) == *v)
            .ok_or(c"owner")?;
        let mut raw = core::ptr::null_mut();
        if c_api::chair_occupant(self.component, ship, &mut raw) == 0 {
            return Err(c"occupant_unknown");
        }
        let occupant = Address::new(raw as usize);
        if !occupant.is_null() {
            self.occupant_id = runtime(occupant);
            self.owned = c_api::chair_owner(occupant) == faction;
            if !self.owned {
                return Err(c"occupant");
            }
        }
        Ok(())
    }

    /// Only a validated pilot chair of the current ship supplies an explicit position.
    fn check(&mut self, k: u32, player_at: Address) -> Result<(), &'static CStr> {
        let ship = c_api::chair_ship(k);
        let part = self.part(k, player_at, ship);
        let base = c_api::image_base();
        if !base.is_null() {
            let at = image::address_in(base, player::global::CONTROL_POSITION_PILOT.rva);
            self.pilot = at.read().unwrap_or(0);
        }
        let part = part?;
        if !(1..0xffffff).contains(&self.pilot) || self.position != self.pilot {
            return Err(c"position");
        }
        self.ownership(base, ship)?;
        self.gap = c_api::chair_distance(k, self.component, part);
        reach(self.gap)?;
        self.sit = seat_term_at(k, CLASS_CONTROL, self.component, self.pilot);
        if self.sit.is_null() {
            self.sit = CText::of(c"ok");
            if ship == c_api::slot_ship(k) {
                self.picked = self.pilot;
            }
        }
        Ok(())
    }
}

/// The hover path requests no status text. A click also records the check in the local status row.
pub fn why(k: u32, player_at: Address, text: *mut c_char, capacity: usize) -> (CText, CText, i32) {
    let mut pick = Pick {
        hit: -1.0,
        component: Address::NULL,
        pick_id: 0,
        position: 0,
        pilot: 0,
        occupant_id: 0,
        owned: false,
        sit: CText::of(c"-"),
        picked: 0,
        gap: -1.0,
    };
    let reason = pick.check(k, player_at).err().map_or(CText::NULL, CText::of);
    if !text.is_null() {
        c_api::chair_format(
            text,
            capacity,
            reason,
            pick.hit,
            pick.pick_id,
            pick.position,
            pick.pilot,
            pick.occupant_id,
            i32::from(pick.owned),
            pick.sit,
            pick.gap,
        );
    }
    (reason, pick.sit, pick.picked)
}

#[cfg(test)]
/// Geometry and reach at the four-metre boundary.
mod tests {
    use super::{gap2, reach};

    /// A rotated chair uses its own axes. Invalid axes or bounds cannot authorize a click.
    #[test]
    fn distance_uses_the_chair_frame() {
        let mut chair = [0.0; 16];
        chair[6] = -1.0;
        chair[9] = 1.0;
        chair[12] = 1.0;
        let mut bounds = [0.0; 8];
        bounds[0] = 1.0;
        let mut walker = [0.0; 16];
        walker[2] = 5.0;
        assert_eq!(gap2(&walker, &chair, &bounds), 16.0);
        assert!(reach(gap2(&walker, &chair, &bounds)).is_ok());
        walker[2] = 6.0;
        assert_eq!(reach(gap2(&walker, &chair, &bounds)), Err(c"reach"));
        bounds[0] = -1.0;
        assert_eq!(reach(gap2(&walker, &chair, &bounds)), Err(c"reach_unknown"));
        bounds[0] = 1.0;
        chair[9] = f32::NAN;
        assert!(gap2(&walker, &chair, &bounds) < 0.0);
        assert_eq!(reach(f32::INFINITY), Err(c"reach_unknown"));
    }
}
