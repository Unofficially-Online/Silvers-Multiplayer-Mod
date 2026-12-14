/* Join sref, kept C part: the variables tests set in place (the saver's notes buffer, the joiner's package
 * notes, the stand-ins for X4's four functions). Included by session/join/join_sref.h at this spot, and by
 * join_sref/rust.h. */
static join_sref_rec *join_sref_buf; /* the saver's notes of its join save (JOIN_SREF_CAP records) */
static const join_sref_rec *join_sref_rx; /* the joiner's load: the package's notes */
static void *(*join_sref_test[4])(void *, void *, void *); /* tests replace the engine's four functions */
