/* Travel determinism, part: the two queue sites, X4's queue, job thunk and batch job, the seed domain, the
 * function types and the timed parts (included first by travel_determinism.h, and by rust.h). */

#define TRAVEL_SITE_A 0xeae940u /* aligned word holding the rel32 at 0xeae943 */
#define TRAVEL_SITE_B 0xeae9a0u /* aligned word holding the rel32 at 0xeae9a1 */
#define TRAVEL_QUEUE 0x14bc2d0u
#define TRAVEL_JOB_THUNK 0xf29cd0u
#define TRAVEL_BATCH_JOB 0xeaeb60u
#define TRAVEL_SLOT 4048u
#define TRAVEL_DOMAIN 0x58344c5452415645ULL /* "X4LTRAVE" */
typedef int (*travel_queue_fn)(void *, void *, void *, unsigned, unsigned);
typedef void (*travel_job_fn)(void *, void *);

/* The pre-release work by part (sums, per tick as rates): the snapshot boundary, the AI
 * schedule, the Gravidar publish, the zone/AI settles, the pilot/firing/cutscene/command-order modules, the
 * tempzone slot, the route drain. */
#define TRAVEL_PRE_PARTS 7u
/* ...and the post work's parts (path_release after the wait): the travel snapshot's splices, an empty part
 * (the removed world trace's boundary), the tempzone grant, the path stamping, the command order's events, the spline routes (sum_post_*_us). */
#define TRAVEL_POST_PARTS 6u
