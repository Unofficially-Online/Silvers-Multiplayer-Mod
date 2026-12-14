//! The admission's working arrays on the C heap, as the C keeps them (malloc / calloc / realloc, NULL for none):
//! a block and the count of records in use, freed when dropped.
use x4::crt::CBlock;
use x4::mem::Plain;

use super::c_api::MAX_RECORDS;

/// join_grow's first capacity (256, then doubled).
const GROW_FIRST: u32 = 256;

/// A C-heap array of `T` and its count in use (C's `T *items; uint32_t n, cap`).
pub struct HeapTable<T: Plain> {
    /// The block (None: C's NULL).
    block: Option<CBlock<T>>,
    /// Records in use.
    count: usize,
    /// Records the block was asked for (join_grow's cap).
    cap: u32,
}

impl<T: Plain + Default> HeapTable<T> {
    /// No block (C's `T *items = NULL`).
    pub fn empty() -> Self {
        HeapTable { block: None, count: 0, cap: 0 }
    }

    /// C's `n ? calloc(n, sizeof(T)) : NULL` as room for `n` records, none in use yet; None when the heap refuses.
    pub fn with_room(n: usize) -> Option<Self> {
        let mut table = Self::empty();
        if n != 0 {
            let block = CBlock::<T>::allocate(n)?;
            block.with_mut(|all| all.fill(T::default()));
            table.block = Some(block);
        }
        Some(table)
    }

    /// C's `n ? calloc(n, sizeof(T)) : NULL` with all `n` zeroed records in use; None when the heap refuses.
    pub fn zeroed(n: usize) -> Option<Self> {
        let mut table = Self::with_room(n)?;
        table.count = n;
        Some(table)
    }

    /// C's `n ? malloc(n * sizeof(T)) : NULL` filled with `records` (all in use); None when the heap refuses.
    pub fn copy_of(records: &[T]) -> Option<Self> {
        let mut table = Self::with_room(records.len())?;
        if let Some(block) = table.block {
            block.with_mut(|all| all[..records.len()].copy_from_slice(records));
        }
        table.count = records.len();
        Some(table)
    }

    /// C's JOIN_PUSH: `value` appended, the block grown as join_grow grows it (256, doubled, refused past
    /// JOIN_MAX_RECORDS or when realloc refuses); false refused.
    pub fn grow_push(&mut self, value: T) -> bool {
        if self.count as u32 >= self.cap {
            let next = if self.cap != 0 { self.cap * 2 } else { GROW_FIRST };
            if next > MAX_RECORDS {
                return false;
            }
            let grown = match self.block {
                Some(block) => block.resize(next as usize),
                None => CBlock::allocate(next as usize),
            };
            let Some(grown) = grown else {
                return false;
            };
            self.block = Some(grown);
            self.cap = next;
        }
        self.push(value);
        true
    }

    /// `value` appended within the block (the caller asked for room enough).
    pub fn push(&mut self, value: T) {
        let block = self.block.expect("join heap table: a block with room");
        block.set_at(self.count, value);
        self.count += 1;
    }

    /// Records in use.
    pub fn count(&self) -> usize {
        self.count
    }

    /// The records in use for `body`.
    pub fn with<R>(&self, body: impl FnOnce(&[T]) -> R) -> R {
        match self.block {
            Some(block) => block.with(|all| body(&all[..self.count])),
            None => body(&[]),
        }
    }

    /// The records in use, to change, for `body`.
    pub fn with_mut<R>(&mut self, body: impl FnOnce(&mut [T]) -> R) -> R {
        match self.block {
            Some(block) => block.with_mut(|all| body(&mut all[..self.count])),
            None => body(&mut []),
        }
    }

    /// The records in use sorted as C's qsort with `compare` sorts them.
    pub fn sort(&mut self, compare: impl Fn(&T, &T) -> i32) {
        self.with_mut(|all| x4::crt::sort(all, compare));
    }
}

impl<T: Plain> Drop for HeapTable<T> {
    /// C's free of the block.
    fn drop(&mut self) {
        if let Some(block) = self.block.take() {
            block.free();
        }
    }
}
