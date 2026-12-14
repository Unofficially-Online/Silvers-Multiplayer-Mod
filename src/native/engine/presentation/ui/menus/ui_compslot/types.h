/* UI compslot, part: X4's code it needs, the action classes, and the module's types (C and Rust share them;
 * tests and neighbours read them). A class is the RVA of the action's vtable. */

/* ---- X4 code this module needs ---- */

/* The containers' perform functions: one action at +0x10, or a vector of them. */
#define UICS_SINGLE_PERFORM 0x3508e0u
#define UICS_MULTI_PERFORM 0x350d60u
/* Ours: the longest connection name an event carries. */
#define UICS_NAME_MAX 60u
/* The UI message of an id, a leaf: PerformAction's and GetMessageDetails3's lookup. */
#define UICS_MESSAGE 0xad6ec0u
#define UICS_MESSAGE_SIZE 0xa8u
#define UICS_MESSAGE_SHA "702af72b68385c061cd08d4123bc8738bf5fc8e6cf2a962b8fb9c194dc125be2"
#define UICS_MESSAGE_CONTAINER 0x90u      /* the message's action container */
/* The export GetMessageDetails3(out, id): poi, component, type, connection, flags. */
#define UICS_DETAILS 0xb03b70u
#define UICS_DETAILS_SIZE 0x58u
#define UICS_DETAILS_SHA "05ab4aa71add2181c1018dce0f59aa5190f636ce859a347561a5edc8a79af98c"
#define UICS_CONTAINER_PERFORM 0x90u      /* a container's vtable: perform(index) */
#define UICS_CONTROL_POSSIBLE 0x35b400u /* U::ControlPositionAction: possible (vtable +8), execute (+0x10) */
#define UICS_CONTROL_POSSIBLE_SIZE 0x49au
#define UICS_CONTROL_POSSIBLE_SHA "b4e25d68763e96d1be629507cacde97cd1765ea9e4d5a021f4c2325a1e38f0d1"
#define UICS_CONTROL_EXECUTE 0x35b8a0u
#define UICS_CONTROL_EXECUTE_SIZE 0x534u
#define UICS_CONTROL_EXECUTE_SHA "21cf3cb1237650c26747101f4d94f94b8a13205850af9ec3d0bcae9da596d357"
#define UICS_SHADOW_SLOTS 16u /* the class has 14; what follows is copied and never called */
/* A peeked ControlPositionAction's control position. */
#define UICS_ACTION_POSITION 0x1cu
/* GetMessageDetails3's answer. */
typedef struct {
    uint64_t poi, component;
    const char *type, *connection;
    unsigned char flags[8];
} uics_message_details;
/* What the perform hooks do in a call of ours: pass, peek or apply. */
enum {
    UICS_PASS = 0,
    UICS_PEEK = 1,
    UICS_APPLY = 2
};
/* A verdict row: the class, the slots that may use it, its name. */
enum {
    UICS_SLOT_ONE = 1u,
    UICS_SLOT_OTHERS = 2u
};
typedef struct {
    uint32_t klass;
    unsigned slots;
    const char *name;
} uics_verdict_row;
/* The classes a slot may use; a row is added with the handling its class needs.
 *   CycleAirlockAction     slot 1: X4's own eject into a spacesuit; the walking pass adopts the suit as the
 *                          slot's ship and takes the seat X4 gives after it (players/slots/pilot_death.h).
 *                          Slots 2..N: their own ship's, while they walk (uics_slot_airlock).
 *   ControlPositionAction  slot 1: X4 seats its own player; its own ship's seat was adopted before, another
 *                          ship's is now. */
#define UICS_CLASS_AIRLOCK 0x2b45758u
#define UICS_CLASS_CONTROL 0x2b45548u
/* U::ActivateTransporterRoomAction: its execute opens the transporter menu */
#define UICS_CLASS_TRANSPORTER 0x2b45a38u
/* U::TransportPlayerToTargetAction: the menu's command (slot 1's event) */
#define UICS_CLASS_TRANSPORT 0x2c49cb8u
/* the event's class for TeleportPlayerTo (header, go to): U::TeleportEvent's vtable,
 * the event X4's TeleportTo posts; no action has it, so no peek can name it */
#define UICS_CLASS_TELEPORT 0x2ba9890u
#define UICS_TELEPORT_NAME "ship" /* the event's connection name for it */
/* A station's control panel (header, hack): U::HackPanelAction, its execute, and GetControlPanelInfo, which
 * answers whether a panel's type is a hack: the flag the execute tests before it opens the question. */
#define UICS_CLASS_HACK 0x2b45600u
#define UICS_HACK_EXECUTE 0x362b40u
#define UICS_HACK_EXECUTE_SIZE 908u
#define UICS_HACK_EXECUTE_SHA "0f684100f9070c874b9342329212bf8daf925461049e51de23ebf98ec354132e"
#define UICS_PANEL_INFO 0x18ad60u
#define UICS_PANEL_INFO_SIZE 1234u
#define UICS_PANEL_INFO_SHA "2035fd6ce6020e139b433ebc2e4e9f03473f19fc7286da9c5d8cfff43510ab63"
/* ControlPanelInfo, the Lua FFI's: type, name, desc, hackeddesc, price, numrequiredwares, ishack, hacked,
 * and more. */
#define UICS_PANEL_ISHACK 0x2cu
#define UICS_PANEL_INFO_BYTES 0x40u
#define UICS_TYPE_MAX 40u /* a control panel type's id ("hack_shieldgenerators") */
#define UICS_CLASS_SCAN 0x2b87b90u /* U::BasicScanAction: the deep scan's start (header, scan) */
#define UICS_CLASS_PERSON 0x2ae9150u /* U::FirstPersonAction: a person's one action on foot (header, talk) */
#define UICS_CLASS_COMM 0x2ae91f0u /* U::CommAction: what it holds at +8 */
#define UICS_ZONE_CLASS 0x6d /* a zone: the transporter menu's spacesuit target (IsClass, vtable +0x11e8) */
/* the event's connection name for a spacesuit asked through the menu */
#define UICS_TRANSPORT_NAME "transporter"
/* A placed bomb's interact menu: detonate it, every bomb of the player, defuse it, detach it. Each acts as
 * X4's player: slot 1's canonically, slot k's in its scope, on every client at the same tick (uics_run). */
#define UICS_CLASS_BOMB_TRIGGER 0x2abafb0u
#define UICS_CLASS_BOMB_TRIGGER_ALL 0x2abc200u
#define UICS_CLASS_BOMB_DEFUSE 0x2b65e58u
#define UICS_CLASS_BOMB_DETACH 0x2abc2a0u
/* The export's argument, a UIComponentSlot, and the functions this module calls through trampolines. */
typedef struct {
    uint64_t component;
    const char *connection;
} uics_slot_arg;
typedef unsigned char (*uics_export_fn)(const uics_slot_arg *, uint32_t);
typedef unsigned char (*uics_perform_fn)(void *, unsigned);
/* TeleportPlayerTo(ship, allowcontrolling, instant, force). */
typedef unsigned char (*uics_teleport_fn)(uint64_t ship, unsigned char allowcontrolling,
                                          unsigned char instant, unsigned char force);
