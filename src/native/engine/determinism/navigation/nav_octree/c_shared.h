/* Nav octrees, part. Shared test callbacks, thread override and per-thread hash buffer (the C module's; while
 * the module is Rust they are state.rs fields and the shell's thread-local). */

#ifndef LOCKSTEP_NAV_OCTREE_SHARED_H
#define LOCKSTEP_NAV_OCTREE_SHARED_H

#ifndef X4MP_RUST_NAV_OCTREE /* Rust: c_api.rs #[c_define] NOCT_CHUNK_BYTES */
#define NOCT_CHUNK_BYTES 4096
static unsigned char *noct_view_override;

static noct_request_fn noct_join_request_test; /* tests only */
static noct_get_fn noct_join_get_test; /* tests only */

/* One hash buffer per thread, shared by the C module and the Rust import in a mixed build. */
static _Thread_local unsigned char noct_hash_buffer[NOCT_CHUNK_BYTES];
#endif

#endif
