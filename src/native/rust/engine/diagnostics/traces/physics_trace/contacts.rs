//! Contacts preserve callback order, ignoring only explicit padding bytes.
use x4::c::Opaque;
use x4::{Address, CText, image};

use super::types::{CONTACT_RING, Contact, Identity, POINTS, Step};
use super::x4_needs::{self as x, manifold};
use super::{bodies, c_api as c, digests, steps};

/// Both native slots have the same listener signature.
type Listener = extern "C" fn(Opaque, Opaque, Opaque, Opaque, Opaque);

/// Preserve a point's first three words and ignore its padding lane.
fn points(at: Address, count: usize) -> Option<u64> {
    if count > POINTS || x::read::<u32>(at.offset(manifold::POINTS2_COUNT))? as usize != count {
        return None;
    }
    let mut data = [[[0u32; 4]; POINTS]; 2];
    if count != 0 {
        let len = count * size_of::<[u32; 4]>();
        for (side, offset) in data.iter_mut().zip([manifold::POINTS1, manifold::POINTS2]) {
            if c::created_read(at.offset(offset), side.as_mut_ptr().cast(), len) == 0 {
                return None;
            }
        }
    }
    let mut hash = 0x5054_5241_434f_4e54;
    for side in &data {
        for p in &side[..count] {
            hash = digests::fold(hash, &[digests::pair(p[0], p[1]), u64::from(p[2])]);
        }
    }
    Some(hash)
}

/// Both bodies and both point vectors must be captured before invoking the listener.
fn snapshot(a: Address, b: Address, at: Address) -> Option<Contact> {
    let mut row = Contact::default();
    for (i, object) in [a, b].into_iter().enumerate() {
        row.id[i] = bodies::identity(object);
        row.body_id[i] = x::read(object.offset(x::body::ID))?;
        row.motion[i] = x::read(object.offset(x::body::MOTION_TYPE))?;
    }
    let mut head = [0u8; manifold::POINTS1_COUNT + size_of::<u32>()];
    if !x::copy(at, &mut head) {
        return None;
    }
    row.base = x::words(&head, manifold::BASE_OFFSET);
    row.normal = x::words(&head, manifold::NORMAL);
    row.depth = x::word(&head, manifold::DEPTH);
    row.sub = x::words(&head, manifold::SUB_SHAPES);
    row.count = x::word(&head, manifold::POINTS1_COUNT);
    row.points = points(at, row.count as usize)?;
    Some(row)
}

/// Compare portable identities without using runtime addresses.
fn order(id: Identity) -> (u8, u64, u8) {
    (id.klass, id.key, id.which)
}

/// Settings are captured after the listener. The sensor occupies only the low byte.
fn finish(mut row: Contact, added: u32, step: &mut Step) {
    if row.id[0].key == 0 && row.id[1].key == 0 {
        step.clocal = step.clocal.wrapping_add(1);
        c::store_current(step);
        return;
    }
    row.tick = step.tick;
    row.step = step.step;
    row.ord = step.contacts;
    row.added = added as u8;
    row.flip = u8::from(order(row.id[0]) > order(row.id[1]));
    row.settings[6] &= 0xff;
    row.sensor = row.settings[6] as u8;
    let created = digests::contact(step, &row, added);
    c::store_current(step);
    if (!created && c::saved_rows() == 0)
        || row.tick > u64::from(c::row_ticks())
        || row.tick < u64::from(c::row_from())
    {
        return;
    }
    let index = c::next_contact().wrapping_sub(1) as u64;
    c::put_contact(index % CONTACT_RING, &row);
}

/// Never suppress the original listener, even when a guarded read fails.
pub fn record(original: Listener, added: u32, args: [Opaque; 5]) {
    let [this, a, b, manifold, settings] = args;
    let run = || original(this, a, b, manifold, settings);
    if c::installed() == 0 || c::active() == 0 || c::phase() != 3 {
        return run();
    }
    if c::on_ui() == 0 {
        c::count_foreign();
        return run();
    }
    if c::in_step() == 0 {
        c::bump_stray();
        return run();
    }
    let pending = snapshot(Address::new(a.value()), Address::new(b.value()), Address::new(manifold.value()));
    run();
    c::bump_contacts();
    let mut step = Step::default();
    c::load_current(&mut step);
    step.contacts = step.contacts.wrapping_add(1);
    c::store_current(&step);
    if let Some(mut row) = pending
        && x::copy(Address::new(settings.value()), &mut row.settings)
    {
        finish(row, added, &mut step);
    } else {
        steps::fail(CText::of(c"contact"));
    }
}

/// Select the pinned original for the slot that fired.
pub fn dispatch(added: bool, args: [Opaque; 5]) {
    let target = if added { x::ADDED } else { x::PERSISTED };
    let original = image::address(target).as_c_fn::<Listener>().expect("verified listener");
    record(original, u32::from(added), args);
}
