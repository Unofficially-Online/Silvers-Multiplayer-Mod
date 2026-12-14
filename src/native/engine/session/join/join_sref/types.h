/* Join sref, constants and the call's type: the C module and its Rust form (session/join/join_sref.h) share
 * them; tests and x4/thunk_emit.h use them. */
#define JOIN_SREF_THUNK 272u
#define JOIN_SREF_ROT 1u
#define JOIN_SREF_POS 2u
#define JOIN_SREF_CAP (1u << 18)
#define JOIN_SREF_AHEAD 16u
typedef void *(*join_sref_fn)(void *, void *, void *);
