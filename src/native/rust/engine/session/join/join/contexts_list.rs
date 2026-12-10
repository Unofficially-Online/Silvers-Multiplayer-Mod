//! AI script contexts: one context's key (its owner's portable key and class, its script and the script's saved
//! version) and every context in the order of X4's global list, each link checked both ways. A refusal names its
//! check and the fields it read in the refusal note.
use x4::crt::CBlock;
use x4::data::{ai_script, ai_script_context, component};
use x4::{Address, CText};

use super::c_api::{Engine, KEY_NONE, MAX_RECORDS, note, owner_key, reader, script_key};
use super::state::STATE;
use super::types::CtxRecord;

/// Why join_ctx_key refused a context (C's join_ctx_check: the note's "ctx_<why>").
#[derive(Clone, Copy)]
pub enum CtxCheck {
    /// No refusal yet ("-").
    None,
    /// A NULL context.
    Null,
    /// Its vtable unreadable or not the context class's.
    Vtable,
    /// Its own ID unreadable or 0.
    Id,
}

impl CtxCheck {
    /// The check's text in the note.
    fn text(self) -> &'static str {
        match self {
            CtxCheck::None => "-",
            CtxCheck::Null => "null",
            CtxCheck::Vtable => "vtable",
            CtxCheck::Id => "id",
        }
    }
}

/// A list's first block of records (C's join_grow from none).
const LIST_FIRST: u32 = 256;

/// The `flags` bit of a context whose script or its saved version could not be read.
const FLAG_SCRIPT_UNREAD: u32 = 1;

/// A pointer-sized field of the object at `at` (None: unreadable).
fn field(at: usize, offset: usize) -> Option<usize> {
    reader().read::<usize>(Address::new(at).offset(offset))
}

/// C's join_ctx_key: the context's key into `k` (zeroed first) and `flags` (1: the script or its version unread);
/// false when `ctx` is not a live context (the check named for join_note_ctx).
pub fn ctx_key(e: Engine, ctx: usize, k: &mut CtxRecord, flags: &mut u32) -> bool {
    *k = CtxRecord::default();
    *flags = 0;
    if ctx == 0 {
        STATE.ctx_check.set(CtxCheck::Null);
        return false;
    }
    if field(ctx, 0) != Some(e.ctx_vtable()) {
        STATE.ctx_check.set(CtxCheck::Vtable);
        return false;
    }
    let lifetime = reader().read::<u64>(Address::new(ctx).offset(ai_script_context::ID)).unwrap_or(0);
    if lifetime == 0 {
        STATE.ctx_check.set(CtxCheck::Id);
        return false;
    }
    let mut klass = KEY_NONE;
    if let Some(runtime) = owner_runtime(ctx) {
        k.owner = owner_key(runtime, &mut klass);
    }
    k.klass = klass;
    if klass == KEY_NONE {
        k.owner = 0;
    }
    let script = field(ctx, ai_script_context::SCRIPT).unwrap_or(0);
    if script != 0 {
        k.script = script_key(ctx);
        if k.script == 0 {
            *flags |= FLAG_SCRIPT_UNREAD;
        }
        match reader().read::<u32>(Address::new(script).offset(ai_script::SAVED_VERSION)) {
            Some(version) => k.version = version,
            None => *flags |= FLAG_SCRIPT_UNREAD,
        }
    }
    true
}

/// The runtime ID of the entity running the context (None: no entity, or its ID unreadable or 0).
fn owner_runtime(ctx: usize) -> Option<u64> {
    let entity = field(ctx, ai_script_context::ENTITY).unwrap_or(0);
    if entity == 0 {
        return None;
    }
    let runtime =
        reader().read::<u64>(Address::new(entity).offset(component::RUNTIME_ID.offset)).unwrap_or(0);
    if runtime == 0 { None } else { Some(runtime) }
}

/// C's join_note_ctx: the note after join_ctx_key refused `ctx` (record `index` of `place`): the check and the
/// context's raw vtable and ID.
pub fn note_ctx(place: CText, index: u32, ctx: usize) {
    let mut vtable: usize = 0;
    let mut id: u64 = 0;
    if ctx != 0 {
        vtable = field(ctx, 0).unwrap_or(0);
        id = reader().read::<u64>(Address::new(ctx).offset(ai_script_context::ID)).unwrap_or(0);
    }
    let check = STATE.ctx_check.get().text();
    note(|row| {
        row.append_ctext(place).append_text("#").append_uint(index);
        row.append_text(",check=ctx_").append_text(check);
        row.append_text(",ctx=").append_hex_u64(ctx as u64);
        row.append_text(",vtable=").append_hex_u64(vtable as u64);
        row.append_text(",id=").append_hex_u64(id);
    });
}

/// A context list being collected (C's items, n, cap of JOIN_PUSH).
struct List {
    /// The block (C's malloc / realloc; None before the first record).
    items: Option<CBlock<usize>>,
    /// Records in it.
    n: u32,
    /// Records it has room for (C's cap).
    cap: u32,
}

impl List {
    /// C's JOIN_PUSH through join_grow: `value` appended, the block doubled from LIST_FIRST when full; false past
    /// MAX_RECORDS or when the heap refuses (the block then stays as it was).
    fn push(&mut self, value: usize) -> bool {
        if self.n >= self.cap {
            let next = if self.cap != 0 { self.cap.wrapping_mul(2) } else { LIST_FIRST };
            if next > MAX_RECORDS {
                return false;
            }
            let grown = match self.items {
                Some(block) => block.resize(next as usize),
                None => CBlock::allocate(next as usize),
            };
            let Some(block) = grown else {
                return false;
            };
            self.items = Some(block);
            self.cap = next;
        }
        self.items.expect("join context list").set_at(self.n as usize, value);
        self.n += 1;
        true
    }

    /// C's free(items).
    fn free(self) {
        if let Some(block) = self.items {
            block.free();
        }
    }
}

/// C's join_ctx_list: every AI script context from X4's list head to its tail, each link checked both ways: the
/// block (C frees it; None for an empty list) and its count; None (nothing kept) with the refusal note.
pub fn ctx_list(e: Engine) -> Option<(Option<CBlock<usize>>, u32)> {
    let head = e.ctx_head();
    let tail_at = e.ctx_tail();
    let first = if head != 0 && tail_at != 0 { field(head, 0) } else { None };
    let tail = if first.is_some() { field(tail_at, 0) } else { None };
    let (Some(mut cur), Some(tail)) = (first, tail) else {
        note(|row| {
            row.append_text("check=list_head,head=").append_hex_u64(head as u64);
            row.append_text(",tail=").append_hex_u64(tail_at as u64);
        });
        return None;
    };
    let mut list = List { items: None, n: 0, cap: 0 };
    let mut prev: usize = 0;
    while cur != 0 {
        let back = field(cur, ai_script_context::LIST_PREV);
        if back != Some(prev) {
            let n = list.n;
            list.free();
            note(|row| {
                row.append_text("check=list_prev,index=").append_uint(n);
                row.append_text(",ctx=").append_hex_u64(cur as u64);
                row.append_text(",prev=").append_hex_u64(back.unwrap_or(0) as u64);
                row.append_text(",expected=").append_hex_u64(prev as u64);
            });
            return None;
        }
        let Some(next) = field(cur, ai_script_context::LIST_NEXT) else {
            let n = list.n;
            list.free();
            note(|row| {
                row.append_text("check=list_next,index=").append_uint(n);
                row.append_text(",ctx=").append_hex_u64(cur as u64);
            });
            return None;
        };
        if !list.push(cur) {
            let n = list.n;
            list.free();
            note(|row| {
                row.append_text("check=list_length,index=").append_uint(n);
                row.append_text(",ctx=").append_hex_u64(cur as u64);
            });
            return None;
        }
        prev = cur;
        cur = next;
    }
    if prev != tail {
        let n = list.n;
        list.free();
        note(|row| {
            row.append_text("check=list_tail,count=").append_uint(n);
            row.append_text(",last=").append_hex_u64(prev as u64);
            row.append_text(",tail=").append_hex_u64(tail as u64);
        });
        return None;
    }
    Some((list.items, list.n))
}
