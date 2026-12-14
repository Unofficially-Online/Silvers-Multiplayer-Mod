# players: players 2..N as X4's own player

X4 has one player. These modules let every client's player do what player 1 does, with X4's own handlers:

- top: the player records, origins, colours, observers and timers
- `slots/` the pilot slots: join, start, presence, fire, death, travel, helm and turrets of each player
- `input/` each player's inputs and their prediction; `camera/` each player's eye and HUD zone
- `on_foot/` walking, seats, doors and the transporter; `missions/` mission owners and offers
- `factions/` a player's own faction and company; `inventory/` each player's inventory

Tests of each folder are in its `tests/`; the script-facing functions (`gate.*`) of its modules in its `lua/`
(a module split into parts keeps them in its parts folder).
