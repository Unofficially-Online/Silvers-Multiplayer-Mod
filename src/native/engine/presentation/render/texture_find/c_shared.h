/* Texture find, part: our page (the stubs, then the data) and its data, kept in C in both builds (the kept C
 * part writes them; the tests read them). */

/* The page: the UI thread at arming; the stubs read and write the data on any thread that searches. */
static unsigned char *txf_page;
static txf_data *txf_live;
