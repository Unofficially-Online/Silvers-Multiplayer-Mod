/* Head own, part: X4's universe pointer, C-owned while the rest is in Rust (its type, a pointer to X4's
 * pointer, has no Rust spelling yet; the tests put theirs in). Included by the umbrella at this spot. */
static unsigned char *const volatile *hown_universe; /* X4's universe pointer (tests: theirs) */
