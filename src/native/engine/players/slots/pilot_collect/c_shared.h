/* players/slots/pilot_collect: the arming state the kept C part writes and the Rust reads (both builds). */
static int pkup_installed, pkup_on;
static const char *pkup_why = "-";
static unsigned char *pkup_page; /* the sound calls' jumps */
static unsigned char pkup_sound_patched[PKUP_KINDS][5];
static unsigned char pkup_swapped[PKUP_KINDS][PKUP_ENTRIES];
