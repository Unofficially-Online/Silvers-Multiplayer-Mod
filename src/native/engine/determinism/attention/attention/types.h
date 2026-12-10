/* Attention timer, part: the numbers and types tests and neighbours use (outside the Rust switch). */

/* ---- X4's code and data (9.00 addresses; the build table maps later builds) ---- */

#define ATTENTION_ENTRY 0x6d1ff0u
typedef void (*attention_fn)(void *);
/* The next due's offset; the Linux gate defines its own first. */
#ifndef ATTENTION_DUE
#define ATTENTION_DUE 0x2e0
#endif

/* One fixture actor's last refresh (gate.attention(actor)). */
#ifndef ATTENTION_OWN_PLATFORM
typedef struct {
    uint64_t tick, calls, time, before, after, due_before, due_after;
    unsigned level_before, level_after, initialized;
} attention_sample;
#endif

/* The key table is insert-only; a full table is a failure (stop reason 54). */
#define ATTENTION_ALL_DOMAIN 0x415454414c4c4b59ULL /* "ATTALLKY" */
#define ATTENTION_ALL_TABLE 262144u
/* Distinct objects without a portable key (by runtime ID, this client only; the count compares across
 * clients), capped at the table size. */
#define ATTENTION_ALL_UNMAPPED 4096u
