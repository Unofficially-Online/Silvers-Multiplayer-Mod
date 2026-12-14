/* Snapshot fixture, part: boot and join state shared by the gate, probe and tests. */

static snapshot_fixture_actor snapshot_actors[12];
static SRWLOCK snapshot_lock = SRWLOCK_INIT;
static unsigned snapshot_configured, snapshot_bound, snapshot_prepared, snapshot_enrolled;
static uint64_t snapshot_bound_tick, snapshot_prepared_tick;
static world_bank_phase snapshot_bound_banks, snapshot_prepared_banks;
static volatile LONG64 snapshot_failures;
static const char *snapshot_prepare_stage = "none";
static uint64_t snapshot_attempt_tick, snapshot_attempt_time;
static unsigned snapshot_attempt_actor, snapshot_attempt_ui, snapshot_attempt_main, snapshot_attempt_view;
static unsigned snapshot_attempt_model;
static const char *snapshot_flight_kinds[12];

/* A hot joiner (session/join/join.h): the fixture actors bound without an Agent (wrecks at T) and how
 * many. */
static unsigned char snapshot_dead[12];
static unsigned snapshot_joiner_dead;
static const char *const snapshot_view_names[SNAPSHOT_VIEWS] = {"unset", "nav",   "drift",
                                                                "bare",  "other", "lost"};
/* Each actor's view at its bind (a session: nav; a joiner: the session's). */
static unsigned char snapshot_bound_views[12];
/* session/join/join.h: the session's view in a joiner's package, else 0. */
static unsigned snapshot_join_view(unsigned index);
/* The last check that refused an actor and the values it read (SNAPSHOT_BOUNDARY check=). */
static char snapshot_check[224] = "-";
static const char *snapshot_object_check = "-";
