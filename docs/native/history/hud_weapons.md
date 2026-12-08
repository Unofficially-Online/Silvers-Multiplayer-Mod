# HUD weapons: history

What was found, and why the code is the way it is. The module: `src/native/engine/presentation/ui/hud_weapons.h`. Newest last.

## 25 Nov: grey weapons on player 2's panel

On release line 15, a player 2 in a fighter, in a game continued from a save: the weapon panel's selected weapons
and their bars were grey where the stock game (and earlier releases) has them blue.

## What X4 does (X4.exe 9.00, read in the image)

The panel (ui/core/lua/crosshair handling.lua, updateWeaponPanel) colours a weapon's icon, its reload or heat bar and
its clip bar by GetWeaponDetails3's active flag (with the damage state, the ship's stance block
IsObjectShootingDisabledByStanceOnly, the heat and the reload): active is the weapon colour (azure) and its bars'
active colours, inactive is grey (crosshair_weapon_inactive, grey_64) and the bars' inactive ones.

GetWeaponDetails3 (0xb08750) takes the weapon of X4's player's occupied ship (the universe's player +0x230, up its
+0x70 parents to the first of class 0x75) and its active flag from 0x81d530 (primary) or 0x81d590 (secondary). The
weapon's shoot controller (+0x318) is a PlayerBombLauncherShootController (class 5: primary yes), or a
PlayerShootController (class 6) with its primary flag +0xa1 or its secondary flag +0xa2. X4 gives those to the weapons
of a ship a player pilots when they come into its active group (0x4e62b0: Weapon slots 999/1000, 0x81a6e0/0x81a760:
PlayerShootController(primary, secondary) through Launcher::SetShootController) and takes the flag or the controller
away when they leave it (0x4e6030: 0x81a7e0/0x81a8b0). So in the stock game the panel's weapon is active exactly when
it is in its ship's active primary group (ship +0x638 groups, +0x668 the active one; 0x4e4800) or secondary group
(+0x650, +0x66c; 0x4e4850). GetPrimaryWeapon, GetSecondaryWeapon, GetWeaponDetails and GetWeaponDetails2 read the same
two tests.

## What went wrong

In a session every player's guns of the active primary group carry the gate's MindlessShootController (pilot_fire, the
lease: class 3, X4's shooting from the replayed trigger on every client), and the other weapons none, or the missiles'
BasicShootController while firing (pilot_fire). Neither is class 5 or 6, so the panel showed every weapon inactive on
every client, the selected ones too. The simulation was right (the lease is what fires the guns the same on every
client); only the panel's question went to the controller.

## The fix

Presentation only, on every client for the player its HUD presents (in client k's presentation scope X4's player is
slot k's, pilot_present): the eight calls of the two tests in the five UI readers go through a trampoline on this
module's page near the image (a jump to hudw_primary or hudw_secondary). Each calls X4's test as it is and keeps a yes.
A no for a weapon whose controller is not X4's PlayerShootController (whose flags are X4's own answer) becomes X4's
group rule: yes when the weapon's ID is in the active primary (secondary) group of X4's player's occupied ship, found as
the readers find it. On the UI thread only; any other caller and every other read of the controllers keep X4's answer;
nothing is written; the simulation never asks these readers.

Pins (they refuse the arming): the two tests, the readers' ship walk in GetWeaponDetails3, the group getters 0x4e4800
and 0x4e4850, and each site's call as X4 has it. The sites are checked at every gate tick (stop 248, why site_lost);
the stop puts X4's calls back. The Linux gate has no twin: the panel there stays as before.
