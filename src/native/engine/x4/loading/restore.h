/* Image view and teardown callbacks. The load hooks are defined after the steering tables. */
static void lstr_restore(void); /* Defined after the join steering tables. */
static void lkey_restore(void);
static int lkey_overlaps(const void *source, size_t bytes);
static void lkey_unpatch_copy(const void *source, void *copy, size_t bytes);
