/* World census, kept C part: the one name the Rust state cannot give C by itself. world_sha_roots is C's
 * array of the four root hash handles; the Rust state keeps them as four cells in a row (the first is
 * world_sha_root0), and this is that row under C's name and type (tests create, destroy and clear the
 * handles by it). Gone when the core can hand C an array of SHA-256 handles from a state field (card
 * session-world_hash, "Kept C part ported"). */

#define world_sha_roots (*(BCRYPT_HASH_HANDLE(*)[WORLD_HASH_DOMAINS]) & world_sha_root0)
