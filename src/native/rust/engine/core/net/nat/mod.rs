//! NAT: finds a direct UDP path to each other player for the peer links, or answers "use the relay". Rendezvous
//! through the relay's NGNAT extension (classification, candidates and a pair key), hole punching with
//! authenticated nonces, keep-alives. Sans-IO: the caller passes the time, every datagram and a send callback, and
//! owns every record (peer.h's peer_traversal). Both clients of a pair must decide alike: every rule is C's.
//! Turn on: gate.peer_links(m, P), P the relay's rendezvous port. History: docs/native/history/nat.md
mod c_api;
mod candidates_resolve;
mod cores_set;
mod datagrams_read;
mod digests_compute;
mod macs_compute;
mod macs_verify;
mod paths_find;
mod requests_write;
mod texts_decode;
mod texts_encode;
mod timers_resolve;
mod types;
