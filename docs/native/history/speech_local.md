# Speech local: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/ui/speech_local.h`. It shares the speak timer's
(determinism/scripts/npc/speak_timer) stop reason 139 and pinned block. Newest last.

## Why (10 Nov 2026)

X4 speaks for one player: scripts start a line because of where the player is (slot 1's ship on every client), and
U::EntitySpeakData::SpeakNextLine 0x561330 starts its voice sound on whatever PC runs it. So every client played slot
1's comm chatter, wherever its own player was, and a hot joiner played the session's past chatter again while it
replayed the ticks since its save (reported 10 Nov: the first instance's combat chatter on the second). The
simulation does not need the sound: with the speak timer every line ends on its text timer.

## The mute rule

This client starts no voice sound (speak_timer's second site, the je at 0x56163b as two nops) while it is a hot joiner
before its handover (the replay of the session's past), or while its own slot is not slot 1 and its ship is in another
sector (class 0x58) than slot 1's player: the lines are about slot 1's surroundings. In slot 1's sector a client hears
what slot 1 hears. Decided once per step in the probe's frame (gate.speech_local_frame: the simulation's own thread,
canonical state, so no line is being started while the site changes), by a 16-bit CAS. A site that holds neither value
is a failure of the speak timer's (its tick check stops, 139). An unseated slot (dead, in a suit, walking) keeps the
last answer. Not covered: lines X4 would speak for another player's own surroundings (never started: the scripts ask
about slot 1), and other sounds of the replay (positional, at slot 1's camera until the handover).

## Owned lines

A line that belongs to a player is that player's. While an MD frame of a cue slot k owns runs (mission_owners: a
mission slot k accepted, the story of the start slot k took), the site holds the owner's answer: client k starts the
voice, every other client does not, a hot joiner's catch-up never. The frame's end puts the step's answer back
(spl_owner_enter / spl_owner_leave, called by the frame rule on the simulation's thread). So slot 2's wingmate speaks
on client 2, wherever slot 1 is, and not on client 1. Slot 1's own missions the same way: client 1 alone hears them.
A line the speaker's own queue starts later, outside a frame (the second line of a dialogue, a line that waited for
another), is its owner's too: the speaker is noted when the line is requested.

## A player's own computer voice: the target readout

X4 reads the name of a newly selected target aloud (the game option speaktargetname; U::Player's 0x705b80 queues the
line on the speaker 0x703ac0 finds among the player's children, call 0x561a10 at 0x705e7c). A slot's selection is
replayed on every client, so every client read it aloud (found in a playtest, 14 Nov). The line itself stays on every
client (its queue and timers are simulation state); only the voice sound is the selecting player's:
- the routine's own check of the option (call 0x1265960 at 0x705bc0) is where the speaker is noted: when the option is
  on, the speaker of the player the routine runs for (0x703ac0 on the singleton: the scope's player, slot 1 outside
  every scope) is noted by its runtime ID with that slot. The queueing call at 0x705e7c lies across two 16-byte
  blocks, which the patcher does not write; a first build hooked it there and installed nothing.
- SpeakNextLine 0x561330 starts the sound later, from its own queue: its four call sites run it for a noted speaker
  (speak data +8 is the entity's ID) with the mute site holding that owner's answer (this client plays its own slot's,
  a hot joiner's catch-up nothing), and put the step's answer back after it.

## A mission's speaker

U::EntitySpeakData's request 0x561a10 (the speak action, an entity's own lines) starts a line at once only when the
speaker is silent; every further line starts later from the speaker's queue, in a frame of nobody's, and took the
step's answer: player 1 heard the rest of player 2's dialogue, and player 2, in another sector, did not (the stock
dialogue library speaks all lines of a call with one action). The request's entry now jumps to spl_queue (its first
instruction runs from a trampoline on the slots' near page; with the speech diagnostic's own hook on that entry,
npc_enqueue, that hook calls spl_queue_note instead): a request made in a frame of a player's own cue notes the
speaker for that player, as the readout's is noted; a request made in nobody's frame while the speaker is silent
(speak data +0x10 zero) takes a cue's note away again.

## Subtitles (22 Nov 2026)

A line whose voice X4 does not start (a text line, or a line this module muted) goes into X4's set of text lines
(SpeakNextLine: its voice handle +0x14 stays 0, 0x5b65f0 inserts the speak data into the set at 0x2f57660), and every
frame the universe's update (0x9fdf29 -> 0x563a10) shows the line 0x563bb0 picks from that set as the HUD's subtitle
(U::VoiceOutputEvent). So a line muted here was still read out on this screen: player 1's docking confirmation on
player 2's, and a mission call's subtitles on every screen (docs/PLAYTEST.md, 11 Nov).

The picker 0x563bb0 is now ours (its entry jumps to spl_pick on the slots' near page; X4's own code is never called):
the same walk over the set in the same order with the same choices (states 0, 2, 6, 7 left out; +0x61 left out
unless state 4; the first with +0x5e clear at once; else the highest +0x58 among those with +0x60 clear), and a speak
data whose last line started here under this module's mute is left out. The set itself, the lines and their timers
are X4's, untouched. The set's nodes: +0 parent, +8 left, +0x10 right, +0x20 the speak data.

## One comm line at a time, per player (29 Nov 2026)

A request to speak to the player (0x561a10; not one NPC to another, +0x5e) first ends one other line in progress: its
second walk of the set (a tree keyed by the speak data's address) takes the first one it meets that is not the
requester's, not NPC to NPC, in a state (+0x10) and with lines left (+0x50 below the count of +0x38..+0x40;
0x5620a1..0x5620d9), and ends it through 0x562ba0 (state 8, OnSpeakFinished cut: its finished events, its cue's next
steps). The tree's order is the heap's, each client's own, so with two players' dialogues at once which line a request
ended was each client's. In a release check with both players in the same story step, at tick 6,784 player 2's
wingmate asked to speak while player 1's wingmate and player 2's mission contact were both in progress; on some
clients the contact's line ended there unheard and its finished event came at once, on the others it started at
6,795 and finished later; the runtime IDs parted in that window and two ships the mission made later took other
created keys (four of six runs). It also ended other players' lines: player 1's wingmate cut player 2's comm.

The walk's call is now ours (0x562212 through the slots' near page): of the lines X4's walk accepts, the requesting
player's are candidates (each line's speaker owner as spl_next reads it, an unnoted one slot 1's: X4's own player
outside every scope; the request's owner noted as for its voice, else the open scope's slot, else slot 1), and the one
whose speaker has the lowest portable key is ended through X4's 0x562ba0. Another player's line goes on: in a game of
one, every line to the player is that player's. The higher-priority test of the first walk stays X4's for the player's
own lines.

## The request's first walk, per player too

X4 refuses a new line to the player while any line in progress in its set (the walk 0x561fcd..0x56203f) has a
priority (+0x58) above the request's (its priority, one less without the interrupt flag), whoever's line that is. On
29 Nov both players crossed into a hazard region in one tick; player 1's computer started its warning and player 2's
computer's request of the same line in that tick was refused: player 2 had the warning's notice and click but no voice.
The test of one line (0x562028: state 7 skipped, then X4's compare and its jl 0x561e87, the refusal path) now goes
through ours: another player's line never holds the request back; the requesting player's lines, and every line outside
a request of ours, meet X4's own compare. Canonical: the owners come from MD frames and scopes, noted the same on every
client, and the request's owner as for its cut; never this client's own slot.

## Rows (SPEECH_REQUEST, SPEECH_START, SPEECH_CUT, SPEECH_END, SPEECH_DUR)

Requests and starts are a few a minute, so each is a row: the request (tick, speaker ID, first line as page:id, line
count, whose frame, the open scope, the MD cue of the frame) and the start (speaker, noted owner, muted). Where a line
ends: OnSpeakFinished 0x562590 (this, interrupted) is reached from the 0.05 s ticker at the line's deadline (start +
duration on the unpaused clock), from a request that ends a line (0x562ba0) and from interruptions (0x55c9d0:
InterruptSpeakAction, the conversation manager, StopVoiceSequence; Lua's InterruptPlayerComputer); its entry jumps to
spl_finish, one SPEECH_END row per call with the caller chain. A line's duration changed after its start: spl_frame
compares every speak data of the set with the frame before; the lipsync store did that until 26 Nov (speak_timer),
and with the speak timer's lipsync site there is none left, so a SPEECH_DUR row names a new writer.

## The site, lazily (6 Dec 2026)

Every change of the site is a CAS between two VirtualProtect calls and a FlushInstructionCache on X4's image: about
160 us on a desktop PC. An owned MD frame of another slot's cue changes the answer twice (enter, leave), and a busy save
runs a few of those every step: 6.4 changes a step, 1.0-1.1 ms of the simulation thread's step in a busy save. The site
matters only while SpeakNextLine runs (the je lies inside it, 0x561330..0x561a0b), and X4 calls that function from
four places only, which spl_lines_install hooks (spl_next). So once those four are in place (spl_lazy), spl_muted is
the answer and spl_site_muted what the site holds: the frames change the answer alone, and the site takes the answer
where a line starts, at an owned frame's end after such a start, and once per step in the probe's frame. Without the
four hooks (a session of one, a refused pin) every change goes to the site at once, as before.

## 7 Dec 2026: conversations and lines in a player's scope

Player 2's comm got no reply: it went to player 1. The person a player comms answers with lines of the conversation
manager and of md/conversations.xml's shared section handler: no cue of that player's runs them, so they took the
step's answer, which a client far from slot 1 mutes and client 1 plays. At the apply of a conversation start (every
client, the same tick: the Lua core, gate.speech_conv_note) the person is now noted as the starting player's speaker:
its lines then sound on that player's client only. A note of this kind stays until the person is noted again or its
row is reused.

The same day some missions' audio was missing for player 2: mission lines were requested inside slot 2's scope in
frames of no cue of player 2's own, so they took the step's answer, muted on client 2 away from player 1. In slot k's
scope X4's player is player k's, so its lines are: a request's owner is now the player whose own cue's frame runs,
else the player whose input feedback runs (input_feedback), else the player 2..N whose scope is open.
