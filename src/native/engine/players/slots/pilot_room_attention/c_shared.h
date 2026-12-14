/* players/slots/pilot_room_attention: the arming state the Lua call and the kept C part write, the Rust reads. */
static int prat_on; /* native_gate_pilot_slots_room_attention */
static int prat_installed;
static const char *prat_why = "-";
static unsigned prat_failed_rva;
