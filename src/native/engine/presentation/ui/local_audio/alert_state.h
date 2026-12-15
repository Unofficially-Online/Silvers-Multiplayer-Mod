/* Session switch, native listener and client-local alert counters. */
static struct {
    int on;
    volatile LONG64 own, dropped, other, runs, x4;
} laud_alert;
#define laud_alert_on laud_alert.on
#define laud_alert_own laud_alert.own
#define laud_alert_dropped laud_alert.dropped
#define laud_alert_other laud_alert.other
#define laud_alert_runs laud_alert.runs
#define laud_alert_x4 laud_alert.x4
#include "x4/ui/audio_alert_sites.h"
