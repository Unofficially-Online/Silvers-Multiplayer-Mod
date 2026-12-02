/* The Linux gate (src/native/engine/linux): the shared headers name RVAs through lockstep_builds.h's macros. The Linux
 * gate has one pinned build and its own sites (gate_sites.h), so every macro is the identity there. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#define x4_rva(rva) ((size_t)(rva))
#define x4_rva900(rva) ((size_t)(rva))
#define X4P(rva) (image+(size_t)(rva))
#define X4B(base,rva) ((base)+(size_t)(rva))
#define X4R(pointer) ((size_t)((uintptr_t)(pointer)-(uintptr_t)image))
#define X4RB(base,pointer) ((size_t)((uintptr_t)(pointer)-(uintptr_t)(base)))
#define X4REL(end,rel) ((uint32_t)((int64_t)(end)+(int32_t)(rel)))
#define X4D(target,end) ((int32_t)((int64_t)(target)-(int64_t)(end)))
#define X4P_PAGE(rva) ((unsigned char *)((uintptr_t)X4P(rva)&~(uintptr_t)0xfff))
#define X4EXPECT(rva,expected,length) ((const void *)(expected))
