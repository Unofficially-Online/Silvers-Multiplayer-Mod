/* Leave part: the stop reason, the relay copies and X4's game client numbers and code shape (tests use them).
 * Included first by session/leave.h and by the generated rust.h. */

#define LEAVE_STOP_REASON 6u
#define LEAVE_COPIES 3u
#define LEAVE_CLIENT 0x6cf1520u /* X4::GameClient * */
#define LEAVE_MODULE 0x2a0u /* the running module */
#define LEAVE_STATE 0x70u /* the module's state: 2 ended, 3 ended with what comes next named */
#define LEAVE_QUIT_MODULE 0xef38d0u /* U::QuitModuleAction: the three offsets above, in code */
#define LEAVE_UNIVERSE 0x3d198f8u /* g_Universe */
/* From LEAVE_QUIT_MODULE+7, after mov rax,[rip+d32]: mov rcx,[rax+0x2a0]; mov al,1; test rcx,rcx; je +7; mov
 * dword [rcx+0x70],2; ret. */
static const unsigned char leave_shape[22] = {0x48, 0x8b, 0x88, 0xa0, 0x02, 0x00, 0x00, 0xb0,
                                              0x01, 0x48, 0x85, 0xc9, 0x74, 0x07, 0xc7, 0x41,
                                              0x70, 0x02, 0x00, 0x00, 0x00, 0xc3};
