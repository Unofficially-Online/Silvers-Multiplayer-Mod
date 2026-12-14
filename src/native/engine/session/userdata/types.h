/* Userdata view part: the constants and types tests, neighbours and the kept C part use. Included first by
 * session/userdata.h and by the generated rust.h. */

#define UDV_STOP_REASON 147u /* docs/LOCKSTEP-REGISTRY.txt */
#define UDV_PROFILE 0x6cf1520u /* the profile object (pointer) */
#define UDV_DOC_A 0x178u
#define UDV_DOC_B 0x1a8u
#define UDV_LOOKUP 0x1229060u
#define UDV_SET 0x1265170u /* (document, key, const std::string *value) -> bool: X4's MD set */
#define UDV_REMOVE 0x1265360u /* (document, key): X4's MD remove */
#define UDV_EXPORT_GET 0x1ad670u
#define UDV_EXPORT_GET_SIGNED 0x1ad7e0u
#define UDV_EXPORT_SET 0x1ba0b0u
#define UDV_SHADOW 1024u
#define UDV_KEY 256u /* longest key kept (X4's longest stock key is under 64) */
#define UDV_VALUE 4096u
#define UDV_STATE_MAX 262144u
#define UDV_EXPORTS 3u
#define UDV_STUB 16u /* bytes per jump on the page */
typedef struct {
    char *key, *value;
} udv_entry_t;
typedef const char *(*udv_get_fn)(const char *);
typedef void (*udv_set_export_fn)(const char *, const char *);
typedef char (*udv_doc_set_fn)(void *, const char *, const void *);
typedef void (*udv_doc_remove_fn)(void *, const char *);
/* An MSVC std::string over text (X4's set copies it). */
typedef struct {
    union {
        char buf[16];
        const char *ptr;
    } u;
    uint64_t size, cap;
} udv_string_t;
