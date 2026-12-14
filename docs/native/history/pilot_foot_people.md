# Foot people: history

What was found, and why the code is the way it is. The module: `players/on_foot/pilot_foot_people.h`, a part of the
foot bodies' room change (`pilot_foot_body.h`). Newest last.

## 6 Dec 2026: people player 2 could not click

Player 2, on foot in a station during a story mission, could neither highlight nor click a person the mission needed.
Player 2's click on a transporter worked in the same minute.

What X4 does (9.00; the same bytes in the hotfix build): the crosshair and the click are rays into the physics scene
(0x717ed0, 0x718d50). A person has a body there (NPC +0x5f0) only for them. NPC::Move (0x6bc420) makes the body in its
first lines when the person's attention is 10 or more (its room, or the one beside it) and X4's player is on foot (the
player's control position +0x6ab8 is "none", tested at 0x6bc494), and takes it away when not. NPC::Move is
simulation, so X4's player there is player 1 on every client: with player 1 in its seat no person anywhere had a body,
and players 2..N on foot pointed through all of them. Seats, doors and terminals are parts of the room or the ship and
have bodies of their own, which is why the transporter worked.

## The fix

The test's answer is also yes while any slot 2..N's player walks. The five bytes after the compare (0x6bc49a:
`sete al; test al,al`, inside one 16-byte block) become a call to a stub that does `sete al`, then ORs in the cell
`pfppl_cell`; the `je` after them (0x6bc49f) reads the flags as before. The stub uses `al` and `rcx`, which the code
after it loads again before reading them. The cell is set on the main thread before each person's Move
(`determinism/random/move_rng.h` `mrng_npc`) from who walks, which is simulation state: the same on every client, as
the bodies are.

Not covered: who is greeted (0x6c5690 asks for X4's player too).

Status: the bodies row carries `people=installed/cell/changes of the cell`.
