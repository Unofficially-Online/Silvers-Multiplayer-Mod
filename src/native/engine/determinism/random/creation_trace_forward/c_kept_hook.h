/* The Rust hook receives the return address of the ship generator. */
uintptr_t x4ctf_creation_generate(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d, unsigned char e,
                                  uintptr_t f, uintptr_t g, unsigned h, unsigned char i, unsigned char j);
#define creation_generate x4ctf_creation_generate
