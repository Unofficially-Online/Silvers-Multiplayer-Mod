/* Conversation owner, part kept in C in both builds: the table of the four dispatch wrappers the event
 * vtables are aimed at (tests call through it). The wrappers are C's in the C build, the Rust hooks in
 * the Rust build. */

static const cvo_dispatch_fn cvo_wrappers[CVO_EVENTS] = {cvo_dispatch_0, cvo_dispatch_1, cvo_dispatch_2,
                                                         cvo_dispatch_3};
