//! g_VbiTable's mask for a render-only frame: every slot but the render one emptied by CAS, checked after the
//! frame, put back by CAS (a foreign value stays) (C's rf_mask_apply, rf_mask_intact, rf_mask_restore).
use x4::c::Opaque;
use x4::data::vbi_table;
use x4::{Address, CText, image};

use super::failure_note::fail;
use super::state::{SLOTS, STATE};

/// The render step's slot (GameRender's Move; C's RF_RENDER_SLOT).
pub const RENDER_SLOT: usize = vbi_table::proposed::slot::RENDER.0 as usize;

/// The table's entries as C reads them: ONE guarded read of every slot word into `words` (partly written on a
/// fault, as read_local).
fn read_slots(table: Address, words: &mut [Address; SLOTS]) -> bool {
    table.read_slice(words)
}

/// Empties every slot but the render one; false (a failure noted) when the table is missing, loading, has no
/// render step, or changed under the CAS.
pub fn apply() -> bool {
    let Some(table) = image::read_global::<Address>(&vbi_table::global::INSTANCE) else {
        return fail(CText::of(c"table"));
    };
    if table.is_null()
        || table.offset(vbi_table::proposed::LOADING).read::<i32>().is_none_or(|loading| loading != 0)
    {
        return fail(CText::of(c"table"));
    }
    let mut words = STATE.saved.get().map(|word| Address::new(word.value()));
    let read = read_slots(table, &mut words);
    STATE.saved.set(words.map(|word| Opaque::of_value(word.value())));
    if !read || words[RENDER_SLOT].is_null() {
        return fail(CText::of(c"render_slot"));
    }
    STATE.table.set(table);
    STATE.masked_count.set(0);
    STATE.masked.set(1);
    for (i, word) in words.iter().enumerate() {
        if i == RENDER_SLOT || word.is_null() {
            continue;
        }
        let entry = table.offset(8 * i);
        if entry.compare_exchange_u64(word.value() as u64, 0) != word.value() as u64 {
            STATE.saved.set_at(i, Opaque::NULL);
            return fail(CText::of(c"table_changed"));
        }
        STATE.masked_count.bump();
    }
    true
}

/// The mask still in place: the render step as saved, every masked slot still empty.
pub fn intact() -> bool {
    if STATE.masked.get() == 0 {
        return true;
    }
    let mut now = [Address::NULL; SLOTS];
    let saved = STATE.saved.get();
    if !read_slots(STATE.table.get(), &mut now) || now[RENDER_SLOT].value() != saved[RENDER_SLOT].value() {
        return false;
    }
    (0..SLOTS).all(|i| i == RENDER_SLOT || saved[i].is_null() || now[i].is_null())
}

/// Every masked entry back by CAS (the MoveWorker past its slot loop); a foreign value stays. True when all are.
pub fn restore() -> bool {
    if STATE.masked.get() == 0 {
        return true;
    }
    let table = STATE.table.get();
    let mut ok = true;
    for i in 0..SLOTS {
        let word = STATE.saved.at(i);
        if i == RENDER_SLOT || word.is_null() {
            continue;
        }
        if table.offset(8 * i).compare_exchange_u64(0, word.value() as u64) != 0 {
            ok = false;
        } else {
            STATE.saved.set_at(i, Opaque::NULL);
        }
    }
    if ok {
        STATE.masked.set(0);
        STATE.masked_count.set(0);
    }
    ok
}
