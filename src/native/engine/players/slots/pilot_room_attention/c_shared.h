/* players/slots/pilot_room_attention: the arming state the Lua call and the kept C part write, the Rust reads. */
static struct {
    int on, first, installed;
} prat_config;
#define prat_on prat_config.on
#define prat_first prat_config.first
#define prat_installed prat_config.installed
static const char *prat_why = "-";
static unsigned prat_failed_rva;
