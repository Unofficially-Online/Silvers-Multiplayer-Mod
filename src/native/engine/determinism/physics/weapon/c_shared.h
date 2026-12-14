/* The fixture table, nesting context and counters shared with the gate and tests. */

static weapon_sample weapon_samples[ACTOR_CAPACITY][WEAPON_SLOTS];
/* The gun whose Move runs now: only read on the owning MoveWorker; saved and restored for nested walks. */
static weapon_sample *weapon_context;
static unsigned weapon_context_actor, weapon_context_slot;
static int weapon_installed, weapon_restored, weapon_seeded;
static uint64_t weapon_calls, weapon_failures;
static unsigned weapon_registered;
