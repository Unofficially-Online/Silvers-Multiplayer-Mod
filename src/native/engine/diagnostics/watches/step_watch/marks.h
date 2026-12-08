/* Step watch, part: where the main thread is. Each mark starts a stretch; a relay wait is none. */

#define SWATCH_PERIOD_MS 250u
#define SWATCH_SAMPLES 6u
#define SWATCH_HANGS 64u /* a periodic save (about 3 s) is one; a session of hours has dozens */
#define SWATCH_DEPTH 24u
#define SWATCH_MODULES 384u
#define SWATCH_FRAME 1 /* X4's frame function (the original) */
#define SWATCH_LOOP 2 /* X4's main loop, between two of the gate's frames */
#define SWATCH_GATE 3 /* the gate's own code, not its relay wait */
static const char *const swatch_names[] = {"wait", "frame", "loop", "gate"};
/* When the main thread's stretch began (performance counter); 0 while the gate waits for the relay. */
static volatile LONG64 swatch_since;
static volatile LONG swatch_where, swatch_loading;
/* The main thread is now at where: a new stretch begins. */
static __attribute__((unused)) void swatch_mark(LONG where, unsigned char loading) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    InterlockedExchange(&swatch_where, where);
    InterlockedExchange(&swatch_loading, loading);
    InterlockedExchange64(&swatch_since, now.QuadPart);
}
/* Around a blocking receive of the relay's (the main thread's waits for permits). */
static __attribute__((unused)) void swatch_wait(void) {
    InterlockedExchange64(&swatch_since, 0);
}
/* The wait is over: the gate's own code has the main thread again. */
static __attribute__((unused)) void swatch_waited(void) {
    swatch_mark(SWATCH_GATE, (unsigned char)InterlockedCompareExchange(&swatch_loading, 0, 0));
}
static const char *swatch_name(LONG where) {
    return where >= 0 && where <= SWATCH_GATE ? swatch_names[where] : "?";
}
