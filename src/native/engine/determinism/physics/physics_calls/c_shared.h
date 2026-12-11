/* Physics calls, part: our two pages (the stubs, then the slots and the counters), kept in C in both builds
 * (the kept C part writes them; the stubs count in them on the physics thread). */

static unsigned char *phyc_page;
static phyc_data *phyc_live;
