/* Path transforms, part: the thread-local the C tests read; it stays C's in both builds (the Rust module
 * reaches it by imports). Variables only. */

static _Thread_local unsigned ptf_dock_depth; /* this thread is inside a dock site's walk */
