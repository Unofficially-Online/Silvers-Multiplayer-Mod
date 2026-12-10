//! The commit, own code following SetConstructionSequenceFromConstructionMap: the decoded plan becomes a source
//! sequence in X4's layout and X4's BuildTask is made from it; the claim's apply (C's uicons_build, uicons_commit,
//! uicons_apply).
use x4::data::{
    build_task, component, construction_entry as entry_at, construction_sequence, memory, x_lib_object,
};
use x4::{Address, CText};

use super::c_api;
use super::plan_resolve::resolve;
use super::pointers_read::pointer_at;
use super::sequences_read::{fingerprint, is, planned};
use super::state::STATE;
use super::types::{ENTRY_BYTES, F_BOOKMARK, F_FIXED, F_FLAG, NONE, SEQUENCE_BYTES, TASK_BYTES};

/// An XLib reference taken as X4's commit takes it (state 1 -> 2, count up; C's uicons_acquire).
fn acquire(object: Address) {
    object.offset(x_lib_object::proposed::XLIB_REFERENCE_STATE).compare_exchange_i32(1, 2);
    object.offset(x_lib_object::proposed::XLIB_REFERENCE_COUNT).increment_i32();
}

/// An XLib reference dropped as X4's commit drops it: the last one with state 2 -> 3 calls the reference
/// interface's release (C's uicons_release).
fn release(object: Address) {
    if object.is_null() {
        return;
    }
    if object.offset(x_lib_object::proposed::XLIB_REFERENCE_COUNT).decrement_i32() == 0
        && object.offset(x_lib_object::proposed::XLIB_REFERENCE_STATE).compare_exchange_i32(2, 3) == 2
    {
        c_api::call_release(object.offset(x_lib_object::proposed::XLIB_REFERENCE_INTERFACE));
    }
}

/// The stock function's walk with the built sequence: Ok(X4 kept the task) when it ran, Err(why) when it was
/// skipped (C's uicons_build).
fn build(object: Address, faction: Address) -> Result<bool, CText> {
    let functions = c_api::functions();
    let context = functions.build_context.map_or(Address::NULL, |of| c_api::call_build_context(of, object));
    if context.is_null() {
        return Err(CText::of(c"build_context"));
    }
    let mut parent = pointer_at(context.offset(component::PARENT.offset));
    while !parent.is_null()
        && !is(parent, component::slot::IS_CLASS, x4::data::build_parent::proposed::CLASS_BUILD_PARENT)
    {
        parent = pointer_at(parent.offset(component::PARENT.offset));
    }
    if parent.is_null() {
        return Err(CText::of(c"build_parent"));
    }
    let allocate = functions.allocate.expect("uicons_fn.allocate");
    let task = allocate(TASK_BYTES, 0, 0, 0, memory::proposed::ALLOCATE_ALIGNMENT);
    if task.is_null() {
        return Err(CText::of(c"allocate"));
    }
    acquire(parent);
    acquire(object);
    let construct = functions.build_task.expect("uicons_fn.build_task");
    let (task, holder_object, holder_parent) =
        c_api::call_build_task(construct, task, object, parent, faction, c_api::sequence_at());
    release(holder_object);
    release(holder_parent);
    let count = task.offset(build_task::VALID_COUNT).read::<u32>().unwrap_or(0);
    let first = task.offset(build_task::VALID_FIRST).read::<u64>().unwrap_or(0);
    let second = task.offset(build_task::VALID_SECOND).read::<u64>().unwrap_or(0);
    let flag = task.offset(build_task::VALID_FLAG).read::<u8>().unwrap_or(0);
    let valid = count != 0 && first != 0 && (flag == 0 || second != 0);
    if !valid {
        c_api::call_delete(task, build_task::proposed::DELETE_FREE);
    }
    Ok(valid)
}

/// The source sequence in X4's layout: every entry X4's copy reads, each with an upgrade plan X4 made.
fn source_write() {
    let functions = c_api::functions();
    let count = STATE.plan_count.get() as usize;
    let mut bookmarks = 0usize;
    for index in 0..count {
        let at = c_api::source_entry_at(index);
        let plan = STATE.plan_entries.at(index);
        STATE.source.0.with_mut(|source| source[index * ENTRY_BYTES..(index + 1) * ENTRY_BYTES].fill(0));
        functions.upgrade_init.expect("uicons_fn.upgrade_init")(at.offset(entry_at::proposed::UPGRADE_PLAN));
        at.offset(entry_at::proposed::ID).store_plain(plan.id);
        at.offset(entry_at::proposed::MACRO).store_plain(plan.macro_at);
        at.offset(entry_at::proposed::CONNECTION).store_plain(plan.connection_at);
        let predecessor = if plan.predecessor != NONE {
            c_api::source_entry_at(plan.predecessor as usize)
        } else {
            Address::NULL
        };
        at.offset(entry_at::proposed::PREDECESSOR).store_plain(predecessor);
        at.offset(entry_at::proposed::PREDECESSOR_CONNECTION).store_plain(plan.predecessor_connection_at);
        at.offset(entry_at::proposed::TRANSFORM).store_plain(plan.transform);
        at.offset(entry_at::proposed::FIXED).store_plain(u8::from(plan.flags & F_FIXED != 0));
        at.offset(entry_at::proposed::FLAG).store_plain(u8::from(plan.flags & F_FLAG != 0));
        at.offset(entry_at::proposed::BOOKMARK).store_plain(u8::from(plan.flags & F_BOOKMARK != 0));
        if !plan.loadout.is_null() {
            functions.upgrade_from.expect("uicons_fn.upgrade_from")(
                at.offset(entry_at::proposed::UPGRADE_PLAN),
                plan.macro_at,
                plan.loadout,
            );
        }
        STATE.source_entries.set_at(index, at);
        if at.offset(entry_at::proposed::BOOKMARK).load_plain::<u8>() != 0 {
            STATE.source_bookmarks.set_at(bookmarks, index as u64);
            bookmarks += 1;
        }
    }
    let entries = c_api::source_entries_at();
    let marks = c_api::source_bookmarks_at();
    let vectors = [
        entries,
        entries.offset(count * 8),
        entries.offset(count * 8),
        marks,
        marks.offset(bookmarks * 8),
        marks.offset(bookmarks * 8),
    ];
    STATE.sequence.0.store([0; SEQUENCE_BYTES]);
    let sequence = c_api::sequence_at();
    sequence.store_plain(vectors);
    sequence.offset(construction_sequence::proposed::CURRENT_BOOKMARK).store_plain(STATE.plan_bookmark.get());
    sequence.offset(construction_sequence::proposed::FLAG).store_plain(STATE.plan_sequence_flag.get());
}

/// The decoded plan at its apply on `container` for `faction`: Ok(the planned sequence's fingerprint after it, | 1,
/// or 0 when X4 kept no task) when it ran, Err(why) when it was skipped (C's uicons_commit).
fn commit(container: u64, faction: Address) -> Result<u64, CText> {
    let object = c_api::component_of(container);
    if object.is_null() {
        return Err(CText::of(c"gone"));
    }
    if c_api::ready() == 0 {
        return Err(CText::of(c"plan_off"));
    }
    resolve(object, container)?;
    if faction.is_null() || c_api::owner_of(object) != faction {
        return Err(CText::of(c"owner"));
    }
    source_write();
    let ran = build(object, faction);
    let upgrade_free = c_api::functions().upgrade_free;
    for index in 0..STATE.plan_count.get() as usize {
        upgrade_free.expect("uicons_fn.upgrade_free")(
            c_api::source_entry_at(index).offset(entry_at::proposed::UPGRADE_PLAN),
        );
    }
    let valid = ran?;
    c_api::count_ran();
    if valid {
        c_api::count_valid();
    }
    Ok(if valid { fingerprint(planned(object)) | 1 } else { 0 })
}

/// The claim's apply (uibuild_step, inside the slot's faction scope in factions mode): the faction X4's commit
/// names is X4's player faction as it is now. (value, ran, why skipped) (C's uicons_apply).
pub fn apply(container: u64) -> (u64, bool, Option<CText>) {
    match commit(container, c_api::player_faction()) {
        Ok(value) => (value, true, None),
        Err(why) => (0, false, Some(why)),
    }
}
