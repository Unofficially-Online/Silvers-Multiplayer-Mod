/* Economy load, part: the stop reason, the site, X4's schedule call, the domains, the stub's size, the
 * pins' hashes and the schedule's type (determinism/random/economy_load.h). Both builds include it: the
 * C module and the Rust shell. */

#define ECO_STOP_REASON 177u /* 176 path budget */
#define ECO_SITE 0x3f0d95u
#define ECO_SCHEDULE 0x430cc0u
#define ECO_SCHEDULE_SIZE 0x72u
#define ECO_FLOAT_RANGE X4_RVA_RANDOM_FLOAT_RANGE
#define ECO_DOMAIN 0x58344c45434f4e4fULL   /* "X4LECONO" */
#define ECO_UNMAPPED 0x7f45434f554e4d50ULL /* "\x7fECOUNMP" */
#define ECO_STUB 0x20u
static const char *const eco_site_sha = "c9f5937d8d55c962b4dbf0aec237c65ac64b2c4df43deb7193efd193b080c45f";
static const char *const eco_schedule_sha =
        "1107bb64251d4f08c36e6dff4e3dc11fa38a45d6ff99063623b00b048bf26522";
static const char *const eco_float_range_sha =
        "b979e629881a2dacae664e2e1849bc808bf1f2e12be10ab9deeb875f076fc027";
typedef void (*eco_schedule_fn)(void *, double);
