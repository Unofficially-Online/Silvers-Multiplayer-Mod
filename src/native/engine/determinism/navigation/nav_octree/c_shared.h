/* Nav octrees, part. Shared test callbacks, thread override and per-thread hash buffer. */

#ifndef LOCKSTEP_NAV_OCTREE_SHARED_H
#define LOCKSTEP_NAV_OCTREE_SHARED_H

static unsigned char *noct_view_override;

static noct_request_fn noct_join_request_test; /* tests only */
static noct_get_fn noct_join_get_test; /* tests only */

#define NOCT_CHUNK_BYTES 4096
#define NOCT_HASH_BUFFER(name) static _Thread_local unsigned char name[NOCT_CHUNK_BYTES]

#ifdef X4_RUST_BRIDGE
/* In a mixed build the Rust import and C caller must see one buffer per thread. */
static unsigned char *noct_hash_chunk(void) {
    NOCT_HASH_BUFFER(chunk);
    return chunk;
}
#endif

#endif
