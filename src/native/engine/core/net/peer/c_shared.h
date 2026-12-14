/* Peer links, kept C part: the NAT traversal core's state on the peer socket (nat.h's record; the glue in
 * peer/c_traversal.h and the tests use it). Included by core/net/peer.h at this spot, and by peer/rust.h. */
/* The real modules' state (below): the NAT core on the peer socket, the wire crypto's peer keys. */
static nat_core peer_traversal;
static unsigned peer_rendezvous; /* P; 0: the stub's routes (NGPADDR) */
static int peer_traversal_started;
