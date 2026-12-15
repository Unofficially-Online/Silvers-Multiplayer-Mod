/* Portable Windows exporter, part: gate, import and test state. */

static portable_native_hold portable_native_holds[PORTABLE_CAPTURE_LIMIT + 1];
static portable_native_identity portable_native_ids[PORTABLE_ACTORS];
static char portable_native_manifest[204], portable_native_contract_text[65];
static unsigned char portable_native_contract[32];
static unsigned char portable_native_bytes[PORTABLE_CAPTURE_LIMIT + 1][PORTABLE_FRAME_CAPACITY];
static unsigned portable_native_lengths[PORTABLE_CAPTURE_LIMIT + 1];
static unsigned portable_native_limit, portable_native_configured;
static volatile LONG portable_native_count;
static volatile LONG64 portable_native_failures, portable_native_calls, portable_native_returns;
static const char *portable_native_stage = "off";
static uint64_t portable_native_failure_id;
static SRWLOCK portable_native_import_lock = SRWLOCK_INIT;
/* Saved to runtime IDs, filled only by the import observer: portable references need an unambiguous
 * inverse of the world identity map, which permits aliases. */
static portable_native_inverse *portable_native_inverse_ids;
static unsigned portable_native_inverse_count;

#include "determinism/float/portable_import_capability.h"
/* The Euler import required a correction step which the Windows gate no longer provides. */
static inline int portable_needs_rotation(void) {
    return portable_native_configured && !strcmp(portable_native_contract_text, X4ROT_IMPORT_CONTRACT_SHA256);
}
