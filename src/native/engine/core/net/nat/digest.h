/* NAT, part: the digest the C HMAC uses (core/sha256.h). The C module only: the Rust module has its own
 * SHA-256, so a test program with the module in Rust does not carry unused digest functions. */
#include "core/sha256.h"
