/* Cache prefetch (performance, identical results; idea B01): the loop head of X4's view cache build over a
 * component's children (U::Component::BuildCache 0x3d4cf0) also prefetches the cache flags of the child K places
 * ahead in the same vector. A hint only: no value X4 reads changes.
 * The module is Rust only (src/native/rust/engine/presentation/render/cache_prefetch): this C module has empty
 * entries, so a C build leaves X4's code as it is and the Lua methods answer nil.
 * Turn on: native_gate_cache_prefetch (K 1..15; 0 off); needs a build with the Rust module selected
 * (--rust-modules presentation/render/cache_prefetch). Owner: perf-move-2. */

#define CACHE_PREFETCH_STOP_REASON 269u /* the session stops when the module asks (tick body) */

#ifndef X4MP_RUST_CACHE_PREFETCH /* the C module; Rust: src/native/rust/engine */
/* Entry points.
 *   cache_prefetch_install(flags), cache_prefetch_stop_due(), cache_prefetch_restore()   core's INSTALLS / tick / finish rows
 *   cpf_overlaps(source, bytes), cpf_unpatch_copy(source, copy, bytes)                  core's original-byte view rows
 *   lua_cache_prefetch, lua_cache_prefetch_status                                       gate.cache_prefetch / _status */

#ifndef LOCKSTEP_CACHE_PREFETCH_H
#define LOCKSTEP_CACHE_PREFETCH_H
static inline int cache_prefetch_install(int flags) {
    (void)flags;
    return 0;
}
static inline int cache_prefetch_stop_due(void) {
    return 0;
}
static inline void cache_prefetch_restore(void) {
}
static inline int cpf_overlaps(const void *source, size_t bytes) {
    (void)source;
    (void)bytes;
    return 0;
}
static inline void cpf_unpatch_copy(const void *source, void *copy, size_t bytes) {
    (void)source;
    (void)copy;
    (void)bytes;
}
#endif
#else
#include "presentation/render/cache_prefetch/rust.h"
#endif
