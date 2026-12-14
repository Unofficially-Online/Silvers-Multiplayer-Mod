//! Pilot stock: every slot flies through X4's own player control path, on every client, from its owner's keys.
//! The owner's client records the control ids X4 dispatches in one record per tick; every client replays each
//! record at capture + delay through X4's own handlers. In Rust so far: the record's codec and its FNV-1a 64,
//! the verdict (which ids ride the record, run on this client only or are refused) and each slot's held inputs
//! with their release at a drop, the camera pick and the secondary trigger a record carries, the
//! capture's event list, the stall mark, the focus rule, the local keys, the held control settings with the
//! receipt's fingerprint of them, the receipt's PSTOCK_1 part and the status row. The rest of the state, the
//! rest of the capture, the replay, the dispatch and the Lua methods are kept C
//! (players/input/pilot_stock/c_shared.h, c_kept_*.h).
//! Turn on: native_gate_pilot_stock = true and native_gate_pilot_stock_slots = 'all' (both defaults).
//! History: docs/native/history/pilot_stock.md
mod c_api;
mod event_record;
mod focus_check;
mod held_release;
mod keys_note;
mod pick_replay;
mod receipt_write;
mod record_encode;
mod settings_hold;
mod stall_mark;
mod state;
mod status_row;
mod types;
mod verdict_decide;
