/* Warp RNG, Rust build: the WarpEvent constructor's thunk target is Rust's (x4::register_note! keeps rdi and
 * r12, then x4::return_address_hook! hands the body the native caller's return address). Its C name for
 * x4/thunk_emit.h's slot 2976 and the tests. */

void x4wrng_construct(void);
#define wr_construct x4wrng_construct
