//! Deflate: our own gzip writer, which compresses a save on several threads off the step. The input is cut into
//! chunks, each compressed on its own (own window, hash chains with zlib's lazy step, a Huffman code per block); a
//! chunk other than the last ends on an empty stored block, so the chunks end to end are one stream. The bytes
//! depend on the input alone. The thread pool and the gzip frame stay C (deflate/c_kept.h).
//! History: docs/native/history/deflate.md
mod bits_write;
mod blocks_write;
mod c_api;
mod chunks_encode;
mod crc_compute;
mod lengths_compute;
mod matches_find;
mod state;
mod symbols_encode;
mod types;
