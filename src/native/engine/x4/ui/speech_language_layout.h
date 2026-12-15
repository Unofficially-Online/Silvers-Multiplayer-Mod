/* The call of the duration counter inside the SpeakNextLine pin. */
#define SPEAK_DURATION_SITE 0x5617b7u
#define SLANG_SITE SPEAK_DURATION_SITE
#define SLANG_COUNT \
    0x1263650u /* (database, &text, start, factor) -> code points x factor x the language's factor */
#define SLANG_SPEAK_PAGE 0x28u /* speak data: the line's text page */
#define SLANG_SPEAK_LINE 0x2cu /* ... and line */
#define SLANG_FACTOR_LOAD 0x5617a1u /* Load of the stock duration factor. */
#define SLANG_FACTOR 0.08
#define SLANG_MISS 40u /* code points of a line the table lacks (3.2 s) */
#define SLANG_MAX 2000000u
#define SLANG_STUB 0x00u /* Entry point on the module page. */

typedef double (*slang_count_fn)(void *database, void *text, size_t start, double factor);
#ifndef X4MP_RUST_SPEAK_TIMER
static int speak_duration_matches(const unsigned char *expected) {
    return memcmp(X4P(SPEAK_DURATION_SITE), expected, 5) == 0;
}
#endif
