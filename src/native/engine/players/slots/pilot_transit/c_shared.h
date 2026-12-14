/* players/slots/pilot_transit: the arming state the Lua call and the kept C part write, the Rust reads. */
static int ptran_on, ptran_asked, ptran_installed;
static const char *ptran_why = "-";
static unsigned char *ptran_page;
static unsigned char ptran_patched[5];
