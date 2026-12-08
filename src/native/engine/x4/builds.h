/* Builds: the X4 builds the gate accepts, and the map from the sources' 9.00 RVAs to the running build.
 * X4P(rva) is the running build's address of a 9.00 RVA; X4R(pointer) is the 9.00 RVA of an image address.
 * Always on: verify() in core/gate.c picks the build by timestamp, sizes and SHA-256, and refuses any other.
 * Limits: an unmapped RVA maps to itself and is counted; an unmapped pin keeps its 9.00 hash, so it fails.
 * History: docs/native/history/builds.md */

/* How it works. Every RVA in the sources is an X4 9.00 RVA. For a later build the generated table
 * (x4/build_table.h, tools/dev/x4_build_table.py) holds segments (9.00 start, 9.00 end, delta), the same
 * rows sorted by the build's RVA for the way back, and the new RVA, length and hash of each moved pin.
 * The tool writes a row only where both builds' bytes match up to the references the map carries.
 * Struct offsets, vtable slots and TLS offsets are the same in every accepted build. Answers go to a memo. */

/* Entry points (any thread, any time; the address macros are on hot paths):
 *   X4P, X4B, X4R, X4RB, X4REL, X4D, X4P_PAGE  every module that names an X4 address
 *   x4_rva(rva), x4_rva900(rva)                the map under the macros: forward and back
 *   X4EXPECT(rva, bytes, length)               modules that compare or copy X4's code bytes at a 9.00 RVA
 *   x4_pin_sha(rva, length, sha)               core/gate.c hash_ok, session/join/join.h: a pin's hash here
 *   x4_pin_sha_copy(length, sha)               core/gate.c hash_ok: a pin over a module's own copy of bytes
 *   x4_build                                   set by core/gate.c: x4_select_running at load, verify at start
 *   x4_select_file, _timestamp, _size          tests: the build of the image file they read
 *   x4_unmapped, x4_unmapped_back, _first      gate.x4_build() (core/gate_lua_misc.h), tests: RVAs not mapped
 * No switches. No caller today: x4_build_of, x4_rel_target. */

#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>

/* ---- Build table types ---- */

typedef struct {
    uint32_t start, end;
    int32_t delta;
} x4_segment;
typedef struct {
    uint32_t rva, length;
    const char *sha900, *sha;
} x4_pin;
typedef struct {
    uint32_t rva, length;
    const char *bytes900, *bytes;
} x4_bytes;
typedef struct {
    const char *name;
    uint32_t number, steam;
    unsigned long long size;
    const char *sha256;
    uint32_t timestamp, image_size;
    const x4_segment *forward, *back;
    unsigned rows;
    const x4_pin *pins;
    const unsigned short *pin_order;
    unsigned npins;
    const x4_bytes *bytes;
    unsigned nbytes;
    const unsigned long long *xrcp;
    unsigned nxrcp;   /* the exact reciprocal windows' digests (NULL: those of the table) */
    uint32_t pdata_rva, pdata_size; /* its exception directory (.pdata: the hotfix has five more functions) */
} x4_build_info;
#include "x4/build_table.h"

/* ---- Running build ---- */

static unsigned x4_build; /* index into x4_builds; 0 = X4 9.00, the build the sources name */
static volatile LONG x4_unmapped; /* RVAs asked for that the running build's table does not hold */
static uint32_t x4_unmapped_first, x4_unmapped_back_first;
static volatile LONG x4_unmapped_back;

/* ---- RVA map and memo: forward (9.00 to the running build), then back ---- */

static const x4_segment *x4_segment_of(const x4_segment *rows, unsigned n, size_t rva) {
    unsigned lo = 0, hi = n;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (rows[mid].end <= rva) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo < n && rows[lo].start <= rva && rva < rows[lo].end ? &rows[lo] : NULL;
}
/* The memo: each answer found is kept in a direct-mapped word, the key (build and RVA) in its high half and
 * the mapped RVA in its low half. One aligned 64-bit word, so two threads that race store answers of one map.
 * A key is never 0, so an empty word never answers. An RVA the map does not hold is not kept. */
#define X4_MEMO_WORDS 8192u /* power of two */
#define X4_MEMO_SLOT(key) (((uint32_t)(key) * 0x9e3779b1u) >> 19) /* 13 bits */
static volatile uint64_t x4_rva_memo[X4_MEMO_WORDS], x4_rva900_memo[X4_MEMO_WORDS];
static inline uint32_t x4_memo_key(size_t rva) {
    return ((uint32_t)x4_build << 28) | (uint32_t)rva;
}
/* Below the first section (the PE headers) and past the image an RVA is the same in every build. */
static __attribute__((noinline)) size_t x4_rva_miss(size_t rva) {
    const x4_build_info *b = &x4_builds[x4_build];
    const x4_segment *s = x4_segment_of(b->forward, b->rows, rva);
    if (s) {
        const size_t mapped = (size_t)((int64_t)rva + s->delta);
        const uint32_t key = x4_memo_key(rva);
        if (mapped <= 0xffffffffu) {
            x4_rva_memo[X4_MEMO_SLOT(key)] = ((uint64_t)key << 32) | (uint32_t)mapped;
        }
        return mapped;
    }
    if (InterlockedIncrement(&x4_unmapped) == 1) {
        x4_unmapped_first = (uint32_t)rva;
    }
    return rva;
}
static inline size_t x4_rva_slow(size_t rva) {
    if (rva < 0x1000u || rva >= x4_builds[x4_build].image_size) {
        return rva;
    }
    const uint32_t key = x4_memo_key(rva);
    const uint64_t word = x4_rva_memo[X4_MEMO_SLOT(key)];
    return (uint32_t)(word >> 32) == key ? (size_t)(uint32_t)word : x4_rva_miss(rva);
}
static inline size_t x4_rva(size_t rva) {
    return x4_build ? x4_rva_slow(rva) : rva;
}
/* The 9.00 RVA of a running build's RVA; one the 9.00 image has no counterpart of (code the update added) is
 * X4_NO_RVA, which no table of the gate holds. */
#define X4_NO_RVA 0xfffffff0u
static __attribute__((noinline)) size_t x4_rva900_miss(size_t rva) {
    const x4_build_info *b = &x4_builds[x4_build];
    const x4_segment *s = x4_segment_of(b->back, b->rows, rva);
    if (s) {
        const size_t mapped = (size_t)((int64_t)rva + s->delta);
        const uint32_t key = x4_memo_key(rva);
        if (mapped <= 0xffffffffu) {
            x4_rva900_memo[X4_MEMO_SLOT(key)] = ((uint64_t)key << 32) | (uint32_t)mapped;
        }
        return mapped;
    }
    if (InterlockedIncrement(&x4_unmapped_back) == 1) {
        x4_unmapped_back_first = (uint32_t)rva;
    }
    return X4_NO_RVA;
}
static inline size_t x4_rva900_slow(size_t rva) {
    if (rva < 0x1000u || rva >= x4_builds[x4_build].image_size) {
        return rva;
    }
    const uint32_t key = x4_memo_key(rva);
    const uint64_t word = x4_rva900_memo[X4_MEMO_SLOT(key)];
    return (uint32_t)(word >> 32) == key ? (size_t)(uint32_t)word : x4_rva900_miss(rva);
}
static inline size_t x4_rva900(size_t rva) {
    return x4_build ? x4_rva900_slow(rva) : rva;
}

/* ---- Address macros ---- */

#define X4P(rva) (image + x4_rva((size_t)(rva)))
/* The same for a pointer (or integer) that holds the image or a test's stand-in for it. */
#define X4B(base, rva) ((base) + x4_rva((size_t)(rva)))
#define X4R(pointer) x4_rva900((size_t)((uintptr_t)(pointer) - (uintptr_t)image))
/* The 9.00 RVA a rel32 reaches in the running image: `end` the 9.00 RVA of the instruction's end, `rel` the
 * running image's rel32 (read from X4P of the field). A target the 9.00 image lacks is X4_NO_RVA. */
#define X4REL(end, rel) ((uint32_t)x4_rva900((size_t)((int64_t)x4_rva((size_t)(end)) + (int32_t)(rel))))
/* The rel32 an instruction ending at the 9.00 RVA `end` holds for the 9.00 RVA `target`, in this build. */
#define X4D(target, end) ((int32_t)((int64_t)x4_rva((size_t)(target)) - (int64_t)x4_rva((size_t)(end))))
/* The 9.00 RVA of an address in an image stand-in `base` (X4R for the image itself). */
#define X4RB(base, pointer) x4_rva900((size_t)((uintptr_t)(pointer) - (uintptr_t)(base)))
/* The page of a 9.00 RVA in the running build (deltas need not be page multiples). */
#define X4P_PAGE(rva) ((unsigned char *)((uintptr_t)X4P(rva) & ~(uintptr_t)0xfff))
/* The 9.00 RVA a rel32 field of the running image reaches: the field at 9.00 RVA `field`, its instruction
 * ending at 9.00 RVA `end` (both in one function, so they move together). */
static inline size_t x4_rel_target(size_t end, size_t field) {
    int32_t rel;
    memcpy(&rel, X4P(field), 4);
    return x4_rva900((size_t)((int64_t)x4_rva(end) + rel));
}

/* ---- Pins and expected bytes ---- */

/* A pin inside the image: the running build's hash for it (the 9.00 hash on 9.00 and for unmoved bytes). */
static inline const char *x4_pin_sha(size_t rva, unsigned long length, const char *expected) {
    if (!x4_build || !expected) {
        return expected;
    }
    const x4_build_info *b = &x4_builds[x4_build];
    unsigned lo = 0, hi = b->npins;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (b->pins[mid].rva < rva || (b->pins[mid].rva == rva && b->pins[mid].length < length)) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    for (unsigned i = lo; i < b->npins && b->pins[i].rva == rva && b->pins[i].length == length; i++) {
        if (!strcmp(b->pins[i].sha900, expected)) {
            return b->pins[i].sha;
        }
    }
    return expected;
}
/* Code bytes a module compares or copies at a 9.00 RVA: the running build's bytes there when they moved
 * (a rel32 or RIP-relative field of the literal; the row was proven equivalent), else the literal itself. */
static inline const void *x4_expect(size_t rva, const void *expected, size_t length) {
    if (!x4_build || !expected) {
        return expected;
    }
    const x4_build_info *b = &x4_builds[x4_build];
    for (unsigned i = 0; i < b->nbytes; i++) {
        if (b->bytes[i].rva == rva && b->bytes[i].length == length &&
            !memcmp(b->bytes[i].bytes900, expected, length)) {
            return b->bytes[i].bytes;
        }
    }
    return expected;
}
#define X4EXPECT(rva, expected, length) x4_expect((size_t)(rva), (const void *)(expected), (size_t)(length))
/* A pin a module checks on its own copy of image bytes, its patches undone and displacements masked: the
 * running build's hash for that 9.00 hash and length, found by the hash since the copy is not in the image.
 * The 9.00 hash when no pin row has it. */
static inline const char *x4_pin_sha_copy(unsigned long length, const char *expected) {
    if (!x4_build || !expected) {
        return expected;
    }
    const x4_build_info *b = &x4_builds[x4_build];
    unsigned lo = 0, hi = b->npins;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        const x4_pin *p = &b->pins[b->pin_order[mid]];
        int c = strcmp(p->sha900, expected);
        if (c < 0 || (c == 0 && p->length < length)) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo < b->npins) {
        const x4_pin *p = &b->pins[b->pin_order[lo]];
        if (!strcmp(p->sha900, expected) && p->length == length) {
            return p->sha;
        }
    }
    return expected;
}

/* ---- Selecting a build ---- */

/* The build of an executable by its file size and PE timestamp (verify checks the SHA-256); -1 if none. */
static inline int x4_build_of(unsigned long long size, uint32_t timestamp) {
    for (unsigned i = 0; i < X4_BUILDS; i++) {
        if (x4_builds[i].size == size && x4_builds[i].timestamp == timestamp) {
            return (int)i;
        }
    }
    return -1;
}
/* Tests: select the build of an image read from a file by its PE timestamp; 1 if the gate accepts it. */
static inline int x4_select_timestamp(uint32_t timestamp) {
    for (unsigned i = 0; i < X4_BUILDS; i++) {
        if (x4_builds[i].timestamp == timestamp) {
            x4_build = i;
            return 1;
        }
    }
    return 0;
}
/* Tests: select the build of an X4.exe file by its PE timestamp, read only; 1 if the gate accepts it. */
static inline int x4_select_file(const char *path) {
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) {
        return 0;
    }
    unsigned char head[0x400];
    size_t got = fread(head, 1, sizeof(head), f);
    fclose(f);
    if (got < 0x40) {
        return 0;
    }
    uint32_t pe;
    memcpy(&pe, head + 0x3c, 4);
    if (pe + 12 > got || memcmp(head + pe, "PE\0\0", 4)) {
        return 0;
    }
    uint32_t stamp;
    memcpy(&stamp, head + pe + 8, 4);
    return x4_select_timestamp(stamp);
}
static inline int x4_select_size(unsigned long long size) {
    for (unsigned i = 0; i < X4_BUILDS; i++) {
        if (x4_builds[i].size == size) {
            x4_build = i;
            return 1;
        }
    }
    return 0;
}
