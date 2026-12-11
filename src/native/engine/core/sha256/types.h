/* SHA-256 part: the context of a digest in pieces (callers keep it on their stack: NAT's HMAC, the census,
 * the join package). Included first by core/sha256.h and by the generated rust.h; twice in the gate unit. */

#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t h[8];
    uint64_t bytes;
    unsigned char block[64];
    size_t used;
    int hardware;
} lockstep_sha256_ctx;
