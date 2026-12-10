/* Pilot foot slots, part: the pins of X4's functions it calls and follows (C only; Rust: pins_verify.rs). */

/* ---- Pins ---- */

static const struct {
    unsigned rva, size;
    const char *sha;
} pfslot_pin_table[] = {
        {0x716d80u, 0xa0,
         "799f73503d1970523fe2e4f5e9d49765d5f064ee1075a5165a386c928d13d1db"}, /* may stand up */
        {0x70eee0u, 0xc5,
         "cbfda6c137772e7a8e953f36f47af499bd3fcf7ec7e6a208c1024f7377810e39"}, /* the FPC unless the singleton has one */
        {0xd7f8d0u, 0x1a6f,
         "e703bcdc053ab3b42cbb1bdf1269fa90eb5cadb7b07b981b47cf0d251db47e1d"}, /* the walking update */
        {0xd81ec0u, 0x46f,
         "b1214c17c25e0ce8060da52b5d4a69159dfd89d74975f6bffd3092ec5f77ae8c"}, /* the FPC's pose (first update at +0x80) */
        {0x717c30u, 0x298,
         "91972c68e91f771f7366c9522d6864ee3bdb8782ade6955fad7f22964e1a06a5"}, /* the direct placement */
        {0x8d3f60u, 0xa6,
         "6be169d571c8b043238d1fccd2b6854f18dc42f11ebddd3a7043568fbd8c70bd"}, /* control position -> connection type */
        {0x455f90u, 0x8a,
         "c8e8ac2a8a45a68206392e25ce4d0c5d8fe3c54eb5a30f3aa99fef8f39b7fc9c"}, /* the ship's stand-up connection */
        {0x771430u, 0x8a,
         "5334855facc9ccec856d9a78ebfc0da5220958b8c4f470c4cc4bbafc45d6f5e5"}, /* the dock's */
        {0x7176f0u, 0x391,
         "7d20eeec5b27c2a81840902abef34d6bd28c9023a91cd1ebab6c904c7b682d74"}, /* the placement of a tagged connection */
        {0x455f20u, 0x6b,
         "1e6b432c3a126d022e34fee5d94b2c42a7f5bc3d060850101f47443879f3a654"}, /* the ship's connection record */
        {0x7713c0u, 0x6b,
         "21d7e35b1eda7bb38a1f68e271b99e70a8845783df4d9511a60e2b2b54ddd79e"}, /* the dock's */
        {0xcb170u, 0x7e,
         "15bdf418895812f828a0e1ccec525e68d5afa9bf0edda94ebf87978ae79062af"}, /* a tag in a record's tags */
        {0x7172dau, 0xce,
         "226d36091a9a390a1a7160d252042b0320751337051b8ca18d174d4e12c644fc"}, /* 716e20's placement and control position none */
        {0xd7d2e0u, 0x84,
         "bb97323466584f509d5a158283f79a6a71e421b05b9a6593f1ac88ea64d7c5be"}, /* in its seat: the camera, a control position */
        {0xd83220u, 0xfd,
         "53a8b16b72bb867d2eb6a54d59ea18a15bd1c623533de2237c6418a550c10582"}, /* the FPC's base pose: the camera's (pfslot_seed) */
        {0x75d110u, 0x142,
         "5dda1ded31999c6c7984952e2fef76d8d458d3571186e2e78740e8a3f3180c57"}, /* the seat's UI anchor */
        {0x706cc0u, 0x39, "-"}}; /* GetUpEvent's handler (bytes checked below) */
/* 706cc0: 716d80, the conversation manager idle, then 716e20(player, 1, 0). */
static const unsigned char pfslot_handler_bytes[0x39] = {
        0x48, 0x3b, 0xd1, 0x75, 0x33, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0xd9, 0xe8, 0xae,
        0x00, 0x01, 0x00, 0x84, 0xc0, 0x74, 0x1d, 0x48, 0x8b, 0x05, 0x53, 0x75, 0x1e, 0x03, 0x83,
        0xb8, 0xa0, 0x01, 0x00, 0x00, 0x01, 0x75, 0x0d, 0x45, 0x33, 0xc0, 0xb2, 0x01, 0x48, 0x8b,
        0xcb, 0xe8, 0x2d, 0x01, 0x01, 0x00, 0x48, 0x83, 0xc4, 0x20, 0x5b, 0xc3};
