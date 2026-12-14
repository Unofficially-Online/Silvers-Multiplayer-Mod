/* Zone pending, part: the reason and counters that the C tests also set. */

static const char *zpend_why = "-";
static volatile LONG64 zpend_calls, zpend_waited, zpend_lost, zpend_nested, zpend_other;
