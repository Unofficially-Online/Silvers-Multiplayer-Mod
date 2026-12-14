/* Company accounts, part: the module's constants (no variable, no function). */

/* ---- The three X4 places ---- */

/* A: the container's owner update. */
#define CACC_A 0x3f6464u
#define CACC_A_OWNER 0x3f646au
#define CACC_A_DEST 0x3f64a3u
/* B: the account's hand-over. */
#define CACC_B 0x412461u
#define CACC_B_OWNER 0x412464u
#define CACC_B_DEST 0x412474u
#define CACC_C 0x4123c9u       /* C: the surplus hand-over after a sale */
#define CACC_C_OWNER 0x4123cfu /* crosses a 16-byte block: written whole before the first tick (no CAS) */
#define CACC_C_DEST 0x4123d5u
/* Our stubs' offsets in the page. */
#define CACC_STUB_DEST_RDX 0x20u
#define CACC_STUB_DEST_RBX 0x40u
#define CACC_STUB_OWNER_REAL 0x60u
#define CACC_STUB_DEST_RCX 0x80u
