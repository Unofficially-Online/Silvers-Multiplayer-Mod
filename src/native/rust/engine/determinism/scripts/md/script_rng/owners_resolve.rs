//! Who owns a scope: the UI thread's caches, the native locator, AI contexts and the entry's detail (C's
//! md/script_rng/identity.h).
use core::ffi::c_char;

use x4::data::{ai_call_stack_context, ai_script, ai_script_context, component, cue, exec_state};
use x4::data::{script_event_handler, std_vector, value};
use x4::lockstep::mix;
use x4::{Address, gate, image};

use super::c_api;
use super::cues_resolve::resolve_cue;
use super::keys_compute::stream;
use super::memory_read::{read_into, read_word};
use super::state::STATE;
use super::types::*;

/// Empty both caches and tie them to the current world identity table.
pub fn flush_caches() {
    for entry in &STATE.ai_cache {
        entry.clear();
    }
    for entry in &STATE.saved_cache {
        entry.clear();
    }
    STATE.cache_table.set(c_api::world_identities());
}

/// The caches serve only the UI thread and only the table they were filled from (flushed when it changed).
fn caches_usable() -> bool {
    if !gate::on_frame_thread() {
        return false;
    }
    if STATE.cache_table.get() != c_api::world_identities() {
        flush_caches();
    }
    true
}

/// A runtime ID's portable key (world_identity_key) and its class, through the saved-ID cache.
pub fn saved_with(runtime: u64, class: &mut u32) -> u64 {
    if runtime == 0 || !caches_usable() {
        return c_api::world_identity_key(runtime, class);
    }
    let entry = &STATE.saved_cache[(mix(runtime) & (SAVED_CACHE_SLOTS as u64 - 1)) as usize];
    let generation = c_api::world_identity_generation().wrapping_add(1);
    if entry.runtime.get() == runtime && (entry.generation.get() == 0 || entry.generation.get() == generation)
    {
        *class = if entry.generation.get() == 0 {
            KEY_SAVED
        } else if entry.saved.get() != 0 {
            KEY_CREATED
        } else {
            KEY_NONE
        };
        return entry.saved.get();
    }
    let saved = c_api::world_identity_key(runtime, class);
    if *class == KEY_SAVED {
        entry.runtime.set(runtime);
        entry.saved.set(saved);
        entry.generation.set(0);
    } else if c_api::world_identity_sealed() != 0 {
        entry.runtime.set(runtime);
        entry.saved.set(saved);
        entry.generation.set(generation);
    }
    saved
}

/// A runtime ID's portable key, its class dropped.
pub fn saved(runtime: u64) -> u64 {
    let mut class = 0u32;
    saved_with(runtime, &mut class)
}

/// The cheap native locator: the owner's kind and process-local object, and the event record's address (0 for
/// exec and range entries). The owner object decides nesting only; it never enters a key.
pub fn locate(source: u32, object: Address, id: &Identity, record: &mut usize) -> u32 {
    *record = 0;
    if object.is_null() {
        return WHY_UNREADABLE;
    }
    if source == SOURCE_EXEC || source == SOURCE_RANGE {
        // The exec state's context Value: its type tag, then the script reference.
        let mut owner = [0u8; 16];
        if !read_into(object.offset(exec_state::CONTEXT_VALUE), &mut owner) {
            return WHY_UNREADABLE;
        }
        let tag = u32::from_le_bytes([owner[0], owner[1], owner[2], owner[3]]);
        let reference = u64::from_le_bytes(word_of(&owner, 8)) as usize;
        if tag == ai_script_context::SCRIPT_REF_TYPE && reference >= ai_script_context::SCRIPT_REF_BASE {
            id.kind.set(KIND_AI);
            id.local.set(reference - ai_script_context::SCRIPT_REF_BASE);
            return WHY_OK;
        }
        if tag == cue::CONTEXT_REF_TYPE && reference >= cue::SCRIPT_REF_BASE {
            id.kind.set(KIND_MD);
            id.local.set(reference - cue::SCRIPT_REF_BASE);
            return WHY_OK;
        }
        return WHY_FOREIGN;
    }
    // A ScriptEventHandler's event record: keyword, then typed values.
    *record = object.offset(script_event_handler::EVENT_ID).value();
    if source == SOURCE_STACK {
        let Some(vtable) = read_word(object) else {
            return WHY_UNREADABLE;
        };
        if vtable as usize != image::address(ai_call_stack_context::global::VTABLE.rva).value() {
            return WHY_FOREIGN;
        }
        // A faulting copy leaves its partial bytes over the old value, as C's copy into the identity does.
        let mut context = (id.local.get() as u64).to_le_bytes();
        let read = read_into(object.offset(ai_call_stack_context::OWNER), &mut context);
        id.local.set(u64::from_le_bytes(context) as usize);
        if !read || id.local.get() == 0 {
            return WHY_UNREADABLE;
        }
        id.kind.set(KIND_AI);
        return WHY_OK;
    }
    id.kind.set(if source >= SOURCE_CUE { KIND_MD } else { KIND_AI });
    id.local.set(object.value());
    WHY_OK
}

/// Eight bytes of `bytes` from `at`.
fn word_of<const N: usize>(bytes: &[u8; N], at: usize) -> [u8; 8] {
    let mut word = [0u8; 8];
    word.copy_from_slice(&bytes[at..at + 8]);
    word
}

/// An AI context's identity: its script's name and hash, and its entity's portable ID (through the AI cache).
pub fn resolve_ai(id: &Identity) -> u32 {
    let context = Address::new(id.local.get());
    let Some(vtable) = read_word(context) else {
        return WHY_UNREADABLE;
    };
    if vtable as usize != image::address(ai_script_context::global::VTABLE.rva).value() {
        return WHY_FOREIGN;
    }
    let Some(entity) = read_word(context.offset(ai_script_context::ENTITY)).filter(|&e| e != 0) else {
        return WHY_UNREADABLE;
    };
    let entity = entity as usize;
    let Some(runtime) =
        read_word(Address::new(entity).offset(component::RUNTIME_ID.offset)).filter(|&r| r != 0)
    else {
        return WHY_UNREADABLE;
    };
    let mut script = 0usize;
    let mut header = [0u8; HEADER_BYTES];
    let cache = caches_usable() && {
        let mut word = [0u8; 8];
        let read = read_into(context.offset(ai_script_context::SCRIPT), &mut word);
        script = u64::from_le_bytes(word) as usize;
        read && script != 0 && read_into(Address::new(script).offset(ai_script::NAME), &mut header)
    };
    let entry = &STATE.ai_cache[(mix(context.value() as u64) & (AI_CACHE_SLOTS as u64 - 1)) as usize];
    let generation = c_api::world_identity_generation().wrapping_add(1);
    if cache
        && entry.context.get() == context.value()
        && entry.entity.get() == entity
        && entry.runtime.get() == runtime
        && entry.script.get() == script
        && (entry.generation.get() == 0 || entry.generation.get() == generation)
        && entry.header.get() == header
    {
        STATE.ai_hits.bump();
        id.script.set(entry.hash.get());
        id.name.set(entry.name.get());
        id.owner.set(entry.owner.get());
        id.created.set(u32::from(entry.generation.get() != 0 && entry.owner.get() != 0));
        return if id.owner.get() != 0 { WHY_OK } else { WHY_UNMAPPED };
    }
    STATE.ai_misses.bump();
    let mut text = [0 as c_char; AI_NAME_TEXT];
    id.script.set(c_api::ai_script_named(context, &mut text));
    if id.script.get() == 0 {
        return WHY_UNNAMED;
    }
    id.name.set(name_of(id.name.get(), &text));
    let mut class = 0u32;
    // A missing map is unkeyed, never a runtime-ID fallback.
    id.owner.set(saved_with(runtime, &mut class));
    id.created.set(u32::from(class == KEY_CREATED));
    if cache && (id.owner.get() != 0 || c_api::world_identity_sealed() != 0) {
        entry.context.set(context.value());
        entry.entity.set(entity);
        entry.runtime.set(runtime);
        entry.script.set(script);
        entry.owner.set(id.owner.get());
        entry.hash.set(id.script.get());
        entry.generation.set(if class == KEY_SAVED { 0 } else { generation });
        entry.header.set(header);
        entry.name.set(id.name.get());
    }
    if id.owner.get() != 0 { WHY_OK } else { WHY_UNMAPPED }
}

/// `name` with a NUL-ended text copied over its start: at most NAME_BYTES - 1 characters, then a NUL (the bytes
/// after it stay, as C's memcpy + NUL leaves them).
pub fn name_of(mut name: [c_char; NAME_BYTES], text: &[c_char]) -> [c_char; NAME_BYTES] {
    let length = text.iter().position(|&c| c == 0).unwrap_or(text.len()).min(NAME_BYTES - 1);
    name[..length].copy_from_slice(&text[..length]);
    name[length] = 0;
    name
}

/// The owner's identity, then the entry's detail, program length and stream; WHY_OK or the reason.
pub fn resolve(entry: &Entry, record: usize, id: &Identity) -> u32 {
    let (source, object) = (entry.source, entry.object);
    if STATE.mask.get() & id.kind.get() == 0 {
        return WHY_MASKED;
    }
    let why = if id.kind.get() == KIND_AI { resolve_ai(id) } else { resolve_cue(id) };
    // An unmapped AI owner is still named when an option rows or keys it.
    if why != WHY_OK
        && !(why == WHY_UNMAPPED && STATE.options.get() & (OPTION_NATURAL | OPTION_UNMAPPED) != 0)
    {
        return why;
    }
    let mut length = 0u64;
    if source == SOURCE_EXEC || source == SOURCE_RANGE {
        let mut head = [0u8; 16];
        if !read_into(object.offset(exec_state::PROGRAM), &mut head) {
            return WHY_UNREADABLE;
        }
        let head_program = u64::from_le_bytes(word_of(&head, 0)) as usize;
        let head_counter = u64::from_le_bytes(word_of(&head, 8));
        let vector = if source == SOURCE_RANGE { entry.program.value() } else { head_program };
        let mut bounds = [0u8; 16];
        if vector == 0 || !read_into(Address::new(vector), &mut bounds) {
            return WHY_UNREADABLE;
        }
        let first = u64::from_le_bytes(word_of(&bounds, std_vector::proposed::BEGIN));
        let last = u64::from_le_bytes(word_of(&bounds, std_vector::proposed::END));
        if last < first || (last - first) & 7 != 0 || (last - first) / 8 > PROGRAM_LIMIT {
            return WHY_UNREADABLE;
        }
        length = (last - first) / 8;
        if source == SOURCE_EXEC {
            if head_counter > PROGRAM_LIMIT {
                return WHY_UNREADABLE;
            }
            id.detail.set(head_counter);
        } else {
            id.detail.set(mix(entry.begin ^ mix(entry.end ^ mix(u64::from(entry.mode)))));
        }
    } else {
        let mut event = [0u8; 24];
        if !read_into(Address::new(record), &mut event) {
            return WHY_UNREADABLE;
        }
        let keyword = u32::from_le_bytes([event[0], event[1], event[2], event[3]]);
        let tag_at = script_event_handler::proposed::EVENT_FIRST_VALUE_TYPE - script_event_handler::EVENT_ID;
        let tag =
            u32::from_le_bytes([event[tag_at], event[tag_at + 1], event[tag_at + 2], event[tag_at + 3]]);
        let payload = u64::from_le_bytes(word_of(&event, tag_at + value::SCRIPT_VALUE_PAYLOAD));
        // A component parameter contributes only its saved ID; unmapped stays 0.
        let parameter = if tag == value::TYPE_COMPONENT { saved(payload) } else { 0 };
        id.detail.set(mix((u64::from(keyword) << 32) ^ mix(parameter)));
    }
    id.program.set(length);
    id.stream.set(stream(id.script.get(), source, id.kind.get(), length));
    why
}
