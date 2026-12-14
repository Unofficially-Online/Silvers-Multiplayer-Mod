/* Creation trace forwarders, Rust build: X4's nine entries are Rust's (x4::return_address_hook!, each hands
 * its body X4's return address, the call site). Their C names for x4/thunk_emit.h's slots and the tests. */

uintptr_t x4ctf_creation_generate(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d, unsigned char e,
                                  uintptr_t f, uintptr_t g, unsigned h, unsigned char i, unsigned char j);
#define creation_generate x4ctf_creation_generate
void x4ctf_creation_initialize(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d, uintptr_t e,
                               unsigned char f, uintptr_t g, unsigned h, unsigned char i);
#define creation_initialize x4ctf_creation_initialize
uintptr_t x4ctf_creation_pilot(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d, uintptr_t e, uintptr_t f,
                               uintptr_t g);
#define creation_pilot x4ctf_creation_pilot
void x4ctf_creation_navigation(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d, unsigned char e,
                               unsigned char f);
#define creation_navigation x4ctf_creation_navigation
uintptr_t x4ctf_creation_agent(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d);
#define creation_agent x4ctf_creation_agent
void x4ctf_creation_setter(uintptr_t a, uintptr_t b, unsigned char c);
#define creation_setter x4ctf_creation_setter
float x4ctf_creation_random(uint64_t *state, float bound);
#define creation_random x4ctf_creation_random
unsigned char x4ctf_creation_event_query(uintptr_t owner, unsigned type, double minimum, double maximum,
                                         unsigned char flag);
#define creation_event_query x4ctf_creation_event_query
void x4ctf_creation_post(uintptr_t owner, uintptr_t event, double due, unsigned char flag);
#define creation_post x4ctf_creation_post
