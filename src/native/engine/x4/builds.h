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

/* The standalone forwarding test supplies its own imports after this header. */
#ifdef X4_GATE_UNIT
#include "x4/builds/builds.h"
#else
#include "x4/builds/builds/c_original.h"
#endif
