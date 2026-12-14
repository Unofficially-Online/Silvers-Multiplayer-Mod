//! A fixture ship's calls in one tick. The velocity and parameters observers have independent arrays.
use x4::data::{component, image as x4_image, positional};
use x4::lua::Lua;
use x4::{Address, Cell, Row, float, gate, image, math};

/// Fixture table length, checked against ACTOR_CAPACITY in both shells.
pub const ACTORS: usize = 30;
/// Calls per ship in one tick, checked against both trace limits.
pub const LIMIT: usize = 32;

/// The UI thread's trace of a ship, updated by its observer and read by Lua.
pub struct Trace<T> {
    /// Last tick with a call.
    tick: Cell<u64>,
    /// Calls reserved, including any still inside X4.
    count: Cell<u32>,
    /// Only the prefix up to count belongs to this tick.
    records: Cell<[T; LIMIT]>,
}

impl<T: Copy> Trace<T> {
    /// No calls yet, including at tick zero.
    pub const fn new(empty: T) -> Self {
        Self { tick: Cell::new(0), count: Cell::new(0), records: Cell::new([empty; LIMIT]) }
    }

    /// Roll to the current tick and reserve the next ordinal before the observer clears its record.
    pub fn reserve(&self) -> Option<usize> {
        if self.tick.get() != gate::tick() {
            self.tick.set(gate::tick());
            self.count.set(0);
        }
        let index = self.count.get();
        if index >= LIMIT as u32 {
            return None;
        }
        self.count.set(index + 1);
        Some(index as usize)
    }

    /// Write one side of a call. Release the record before X4 can call the observer again.
    pub fn write<R>(&self, index: usize, fill: impl FnOnce(&mut T) -> R) -> R {
        self.records.with_mut(|records| fill(&mut records[index]))
    }
}

/// First live fixture whose saved runtime ID and movement controller both match.
pub fn owner(
    controller: Address,
    object_at: extern "C" fn(u32) -> Address,
    id_at: extern "C" fn(u32) -> u64,
) -> Option<usize> {
    if !gate::active() || gate::boot_phase() != 3 || !gate::on_frame_thread() {
        return None;
    }
    for index in 0..ACTORS as u32 {
        let object = object_at(index);
        if object.is_null() {
            continue;
        }
        let Some(id) = object.offset(component::RUNTIME_ID.offset).read::<u64>() else {
            continue;
        };
        if id == id_at(index)
            && object.offset(positional::MOVEMENT_CONTROLLER).read::<usize>() == Some(controller.value())
        {
            return Some(index as usize);
        }
    }
    None
}

/// The caller's 9.00 offset inside X4, zero for a caller outside the mapped image.
pub fn source(caller: Address) -> u64 {
    if caller.value() >= image::base() as usize && caller.value() < image::address(x4_image::rva::END).value()
    {
        image::rva900_of(caller) as u64
    } else {
        0
    }
}

/// Read both Lua arguments first. Ordinal zero asks for a count even when the last call was on an earlier tick.
#[allow(clippy::manual_range_contains)]
pub fn export<T: Copy>(
    lua: &mut Lua,
    traces: &[Trace<T>; ACTORS],
    installed: extern "C" fn() -> i32,
    ship_number: extern "C" fn(f64) -> i32,
    out: &mut [u8],
    write: fn(&mut Row<'_>, u64, &T),
) -> i32 {
    let actor = lua.number(1);
    let ordinal = lua.number(2);
    if installed() == 0
        || !gate::on_frame_thread()
        || ship_number(actor) == 0
        || ordinal < 0.0
        || ordinal > LIMIT as f64
        || math::floor(ordinal) != ordinal
    {
        lua.push_nil();
        return 1;
    }
    let trace = &traces[float::to_u32_c(actor) as usize - 1];
    let count = if trace.tick.get() == gate::tick() { trace.count.get() } else { 0 };
    if ordinal == 0.0 {
        lua.push_number(f64::from(count));
    } else if ordinal > f64::from(count) {
        lua.push_nil();
    } else {
        let record = trace.records.at(float::to_u32_c(ordinal) as usize - 1);
        let mut row = Row::begin(out);
        write(&mut row, trace.tick.get(), &record);
        let length = row.length() as usize;
        lua.push_text(&out[..length]);
    }
    1
}
