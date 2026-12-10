//! A joiner's documents become exactly the saver's: every key the list lacks goes, every listed key is set
//! (udv_apply_document, udv_restore_state).
use x4::data::game_client;
use x4::{Address, Ordering};

use super::c_api;
use super::documents_read::{child, children, document, item, text_bytes};
use super::state::STATE;
use super::state_encode::{hex, x4_byte};
use super::text_decode::unhex;
use super::types::{KEY_BYTES, STATE_HEAD, STATE_SECOND, VALUE_BYTES};

/// Rounds of "remove one key the list lacks" at most (C's again < 4096).
const REMOVE_ROUNDS: usize = 4096;

/// The list has an entry for the key whose hex is `needle` ("<hex key>=" ended by 0 at `at + 1`).
fn listed(list: &[u8], needle: &[u8], at: usize) -> bool {
    list.split(|&b| b == b',').any(|entry| entry.len() > at && entry[..=at] == needle[..=at])
}

/// Remove the first child the list lacks: true when one went.
fn one_unlisted_remove(doc: Address, list: &[u8], value: &mut [u8]) -> bool {
    let (items, count) = children(doc);
    for i in 0..count {
        let Some(element) = item(items, i) else {
            continue;
        };
        let read = child(element, value);
        let Some(name) = read.name.filter(|_| read.ok) else {
            continue;
        };
        let mut needle = [0u8; 2 * KEY_BYTES + 2];
        let mut at = 0usize;
        if !hex(&mut needle[..2 * KEY_BYTES + 1], &mut at, x4_byte(name)) {
            continue;
        }
        needle[at] = b'=';
        needle[at + 1] = 0;
        if !listed(list, &needle, at) {
            let mut key = [0u8; KEY_BYTES];
            let n = text_bytes(name, KEY_BYTES - 1, &mut key);
            key[n] = 0;
            c_api::doc_remove(doc, &key);
            STATE.counts.restore_removed.fetch_add(1, Ordering::SeqCst);
            return true;
        }
    }
    false
}

/// Set every listed key: false at a malformed entry or a refused set.
fn listed_set(doc: Address, list: &[u8], value: &mut [u8]) -> bool {
    let mut key = [0u8; KEY_BYTES];
    for entry in list.split(|&b| b == b',') {
        if entry.is_empty() {
            continue;
        }
        let Some(eq) = entry.iter().position(|&b| b == b'=') else {
            return false;
        };
        if !unhex(&entry[..eq], &mut key) {
            return false;
        }
        if eq + 1 == entry.len() {
            value[0] = 0;
        } else if !unhex(&entry[eq + 1..], value) {
            return false;
        }
        if !c_api::doc_set(doc, &key, value) {
            return false;
        }
        STATE.counts.restored_keys.fetch_add(1, Ordering::SeqCst);
    }
    true
}

/// The document becomes exactly the listed keys (udv_apply_document): false on a malformed list, a refused set
/// or no document.
pub fn apply(doc: Address, list: &[u8]) -> bool {
    if doc.is_null() {
        return false;
    }
    // C's malloc'd value buffer (no state is borrowed across X4's remove and set)
    let mut value = [0u8; VALUE_BYTES];
    // first what the joiner has that the list lacks
    for _ in 0..REMOVE_ROUNDS {
        if !one_unlisted_remove(doc, list, &mut value) {
            break;
        }
    }
    listed_set(doc, list, &mut value)
}

/// A joiner's documents become the saver's text "v1|a:...|b:..." (udv_restore_state): false when malformed.
pub fn restore_state(text: &[u8]) -> bool {
    if !text.starts_with(STATE_HEAD) {
        return false;
    }
    let Some(b) = text.windows(STATE_SECOND.len()).position(|w| w == STATE_SECOND) else {
        return false;
    };
    let first = &text[STATE_HEAD.len()..b];
    let second = &text[b + STATE_SECOND.len()..];
    apply(document(game_client::USERDATA), first) && apply(document(game_client::USERDATA_SIGNED), second)
}
