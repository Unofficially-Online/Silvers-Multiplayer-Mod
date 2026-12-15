#include "diagnostics/mem_count/session.h"
/* Event RNG, part: the module's types and constants; it defines no variable and no function.
 * Included first by event_rng.h. */

#define EVENT_RNG_DOMAIN 0x58344c45564e5452ULL /* "X4LEVNTR" */
#define EVENT_RNG_STOP_REASON 151u /* 150 is the gravidar wide module's */
#define EVENT_RNG_STEP_CAP 4096u
#define EVENT_RNG_RING 16384u
#define EVENT_RNG_TRADE_EVENT X4_RVA_UPDATE_TRADE_OFFERS_EVENT_VTABLE /* U::UpdateTradeOffersEvent::vftable */
#define EVENT_RNG_RESCHEDULE 0x407160u /* trade offer reschedule (inline PCG on TLS+0x318) */
#define EVENT_RNG_FLOAT_RANGE 0x14ddc90u /* Random::FloatRange(uint64_t *word, float range) */
enum {
    EVENT_RNG_OFF = 0,
    EVENT_RNG_OBSERVE = 1,
    EVENT_RNG_KEY = 2
};
typedef void (*event_rng_deliver_fn)(void *, void *, double);
typedef struct {
    volatile LONG64 ready;
    uint64_t tick, key, due, entry;
    uint32_t stype, etype, draws;
    uint8_t klass, keyed;
} event_rng_row_t;
