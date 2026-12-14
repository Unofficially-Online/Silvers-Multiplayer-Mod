/* Foot figure, part: what the C tests read of it in both builds: the thread mark of the own figure's draw
 * (C's __thread; the Rust module reaches it through imports) and the four pick sites. */

static __thread int ffig_hiding; /* this thread draws this client's own figure */
static const struct {
    unsigned call, store;
    const char *sha;
} ffig_pick_sites[FFIG_PICK_SITES] = {
        /* sha: call-0x38 .. call+5 */
        {0x718231u, 0x71820au,
         "99c164670e37cda720cb4159af4e2c46892e591e2ba58ab815ff16ae509986b3"}, /* the hover pick: a10 = r15 (0) */
        {0x71881bu, 0x7187f7u,
         "59e9b952aab2bfd62f8dfacd0e3582b730705bc0ed23dd2104cf7142ad0e80bc"}, /* ...its retry: r15 (0) */
        {0x7190bfu, 0x719098u,
         "22ca0aeaf15a15af856f4841cbeace6ff4d100751cfd442402d73b3c3203322c"}, /* the click's pick: rsi */
        {0x71950au, 0x7194e6u,
         "2b335b3844156dd7dd4a3b2038101edbf8fd6e9b73dade41059b405ea1a5c2e5"}}; /* ...its retry: rsi */
