/* The memo: each answer found is kept in a direct-mapped word, the key (build and RVA) in its high half and
 * the mapped RVA in its low half. One aligned 64-bit word, so two threads that race store answers of one map.
 * A key is never 0, so an empty word never answers. An RVA the map does not hold is not kept. */
#define X4_MEMO_WORDS 8192u /* power of two */
#define X4_MEMO_SLOT(key) (((uint32_t)(key) * 0x9e3779b1u) >> 19) /* 13 bits */
static volatile uint64_t x4_rva_memo[X4_MEMO_WORDS], x4_rva900_memo[X4_MEMO_WORDS];

/* The 9.00 RVA of a running build's RVA; one the 9.00 image has no counterpart of (code the update added) is
 * X4_NO_RVA, which no table of the gate holds. */
#define X4_NO_RVA 0xfffffff0u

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

#define X4EXPECT(rva, expected, length) x4_expect((size_t)(rva), (const void *)(expected), (size_t)(length))
