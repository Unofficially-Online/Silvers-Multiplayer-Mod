/* Standalone and Linux builds have no gate.release. The Windows gate includes mem_count.h first. */
#ifndef SESSION_BUFFER
#define SESSION_BUFFER(var) ((void)0)
#define SESSION_HEAP(var) ((void)0)
#endif
