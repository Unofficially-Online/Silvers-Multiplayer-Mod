/* Builds (Linux): x4/builds.h's address macros for the Linux gate, which takes every RVA as it is.
 * The Linux gate pins one X4 build and keeps its own sites (linux/gate_sites.h), so no RVA needs a map.
 * Included by linux/gate_linux.c in place of x4/builds.h; the Windows gate never includes it.
 * Limits: the Linux gate is frozen; change this file only together with linux/.
 * History: docs/native/history/builds_linux.md */

/* Entry points: x4_rva, x4_rva900, X4P, X4B, X4R, X4RB, X4REL, X4D, X4P_PAGE and X4EXPECT, as in x4/builds.h.
 * The shared headers compiled into the Linux gate use them, on any thread. No switches. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#define x4_rva(rva) ((size_t)(rva))
#define x4_rva900(rva) ((size_t)(rva))
#define X4P(rva) (image + (size_t)(rva))
#define X4B(base, rva) ((base) + (size_t)(rva))
#define X4R(pointer) ((size_t)((uintptr_t)(pointer) - (uintptr_t)image))
#define X4RB(base, pointer) ((size_t)((uintptr_t)(pointer) - (uintptr_t)(base)))
#define X4REL(end, rel) ((uint32_t)((int64_t)(end) + (int32_t)(rel)))
#define X4D(target, end) ((int32_t)((int64_t)(target) - (int64_t)(end)))
#define X4P_PAGE(rva) ((unsigned char *)((uintptr_t)X4P(rva) & ~(uintptr_t)0xfff))
#define X4EXPECT(rva, expected, length) ((const void *)(expected))
