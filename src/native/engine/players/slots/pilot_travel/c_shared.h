/* Pilot travel, shared C part (C in both builds: at its place in rule.h, at the top of the Rust build's
 * rust.h): the arming state and the site bytes the kept C part writes and the Rust module reads through
 * imports. */

static int ptrv_armed, ptrv_installed;
static const char *ptrv_why = "-", *ptrv_check_why = "-";
static unsigned char *ptrv_page;
static unsigned char ptrv_patched[PTRV_SITES][6];
