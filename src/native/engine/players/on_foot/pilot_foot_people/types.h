/* Pilot foot people, part: the module's types and constants (no variable, no function). */

/* ---- The patched test in NPC::Move ---- */

#define PFPPL_TEST 0x6bc494u /* cmp [rcx+0x6ab8],eax; sete al; test al,al; je; the attention test, its jl */
#define PFPPL_TEST_SIZE 0x2eu
#define PFPPL_TEST_SHA "66cf43bd1a4ca94d5e53c851796ffd2b5617c6f8b2038120f450f408023595d7"
#define PFPPL_SITE 0x6bc49au
#define PFPPL_STUB_SIZE 16u
