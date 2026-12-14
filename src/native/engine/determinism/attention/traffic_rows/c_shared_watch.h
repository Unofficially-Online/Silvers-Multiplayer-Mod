/* Traffic rows, part: the network watched at a join. */

static void *volatile tp_watch_network;
static unsigned char *tp_watch_objects[TP_WATCH_OBJECTS];
static unsigned tp_watch_nobjects;
static volatile LONG64 tp_watch_checks, tp_watch_ready, tp_watch_passes, tp_watch_nopoint;
/* Its first object's bytes at points of the first ticks (status ev=tick.stage.on.marked.ready.thread):
 * stage 1 after the joiner's switch-on, 2 before the ready check, 3 after it, 4 at a pass, 5 at the gate's
 * mass traffic join (before it). */
static tp_watch_event tp_watch_events[TP_WATCH_EVENTS];
static volatile LONG tp_watch_nevents;
