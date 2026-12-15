# Other mods in a multiplayer game

The host picks the mods of a game; every player runs exactly those, the same files; a player without them is told which
mod is missing and where to get it, before X4 starts. With no mod picked, nothing changes.

## What counts as a mod
Any extension that is not an official DLC and not X4 Online's own (`x4_lan_lab`, `x4online_menu`):

- a folder in X4's `extensions\`: a download from a mod site unpacked there, or a Steam Workshop item.

X4 installs Workshop items ITSELF, not Steam (seen in the game's code and on a player's PC, 11 Dec 2026): at every start
without `-noworkshopsync` X4 shows its Workshop sync, lists the account's subscribed items, downloads each new item (and
each one whose Steam update time differs from the `lastupdate` in its `content.xml`) through Steam's old
remote-storage call into `extensions\ws_<item>\`, writes `id="ws_<item>"` and `lastupdate` into its `content.xml` and
renames the folder after the item's file (After the Fall: `extensions\after_the_fall`). Steam itself keeps nothing for
X4 (`steamapps\workshop\content\392160` stays empty; it is read all the same, after X4's folder). So an installed
Workshop mod is a folder of X4's `extensions\` whose `content.xml` id is `ws_<item>`; X4's own copy (with `lastupdate`)
wins over a hand copy of the same item.

A folder `ws_<item>` that holds only a `content.xml` with an `error` attribute is X4's stub, not a mod: error 6 = a
dependency of another installed mod that is not subscribed (other codes: X4 could not install the item at its last
start); a joiner's line says so for the game's mods.

A mod keeps its folder name in a game's views: a mod's Lua and XML may name their own folder in paths
(`extensions\<folder>\...`), so a view never renames one. X4 takes a Workshop item's folder name from the item's own file
(`extensions/<folder>_v<version>...`, set by its author), so every PC with X4's copy has the same name; the game's list
carries the host's name. Any copy of a Workshop item is the same mod (matched by the item, then version and content
hash): a joiner's copy under another folder name (a hand copy) is linked under the HOST's name. A host's hand copy under
another name than X4's makes that name the game's (a mod that names its folder in paths then breaks for everyone, as it
does in single-player). A host's choice kept from before as `ws_<item>` still picks the item. A copy of X4 outside Steam (GOG) has no Workshop: mods are copied by hand into X4's
`extensions\`.

## The game's mod list
Each mod: its view folder name, `content.xml` id, name, version, Workshop item (if any) and a content hash: SHA-256 over
the sorted relative paths (in lower case), sizes and SHA-256 of every file of the mod's folder except `content.xml` (its id
differs between Steam's download and X4's copy of the same item; its version is compared by itself). Loose text files
(`.xml`, `.lua`, `.txt`, ...) count with LF line ends, so a copy that went through a tool writing CRLF is the same mod;
catalogs and other data count as they are. The same files give the same hash on every PC, in any folder order. File hashes are cached in
`.local\x4ls\mod-hashes.json`. The list is part of the game's recipe (`play-recipe.json`, key `mods`), so the session
files a joiner downloads carry it, and saved games keep it in their sidecar.

## Host
The Host form lists the mods that are On (`Mod: <name> (version v)`, On / Off) and an **Add a mod ...** button that opens
every mod installed for this PC's X4 (at most 20 rows at a time; **Find a mod** filters by a part of the name, on Enter;
**Done** closes the list). Each change is one request (`MOD|<folder>|on` or `off`: short, whatever the number of mods
On; `MODS|<folder>,...` still sets the whole list). The choice is kept in `launcher-settings.json` (`host_mods`) for the
next games. Hosting makes them the game's mods: every game view links
them, the profile enables them, X4 Online's extension loads after them (optional dependencies, so our patches apply on
top of a mod's patches of the same files), the start list reads their game starts, and the session is made with them
(kept apart from sessions without mods).

A mod is listed when its folder name is one X4 Online can link safely (letters, digits, `_`, `.`, `-`, space); its id
and name may hold any character (written escaped, as UTF-8).

## Joiner
After the session files arrive and before X4 starts, the launcher compares the game's list with this PC's mods:

- the same mod, version and content hash: the game runs with this PC's copies, every other mod of this PC stays off;
- missing, another version or other files: the join stops with one line per mod, e.g. "This game uses the mod After the
  Fall (version 315), which this PC does not have: get it from Steam Workshop item 3306781107, then join again."

For Workshop mods the page offers **Get this game's mods** ("Subscribes you to these Workshop items in Steam, then X4
starts once so that its Workshop sync fetches them: ..."). The player's click, each time:

1. A short child process loads the player's own `steam_api64.dll` from the X4 folder, starts the Steam API as X4 (app
   392160) and subscribes to each listed item that is not subscribed yet, until Steam confirms it ("Steam: subscribing
   you to ..."). Nothing is ever unsubscribed; no download is asked of Steam (X4 does that).
2. X4 fetches them: in the X4 Online helper (the page of a Steam-started X4) the page says "Steam: subscribed ... X4
   closes now and starts again in your own profile", X4 quits, and the helper starts the player's own X4 from its folder
   as Steam's Play does (no switches, so its Workshop sync runs). The page reads "Steam: subscribed. X4 is fetching the
   game's mods ..." while the helper watches X4's `extensions\` until every item is there in the host's version (20
   minutes at most; X4 ending first is a failure). Then the page (open Multiplayer in that X4) says the mods are
   installed and offers **Try again**. Where the launcher cannot start X4's sync itself (an X4 already in its
   multiplayer profile), the page says: start X4 from Steam once (Single-player if Steam's Play starts X4 Online), wait
   for its Workshop sync, then join again.

If Steam refuses, the page names why and gives the items' Steam pages. A copy of X4 outside Steam gets no button. A
version or file mismatch of a Workshop mod is offered the same button: X4's sync updates an item at its start.

## The mod's own starts
A game mod's own game starts (After the Fall's three: a carrier or a scrapper with a fleet, crews, stations, known space)
are the host's alone: the host's start decides the galaxy. They are in the Host form's Start list while their mod is On,
after the base game's. Player 1 (the host) gets the start exactly as X4 makes it in single player: the session's save is
made by X4's own new game with that start (the capture), so the fleets, stations and crews are X4's and every player
loads them. The other players do not get copies of it: each starts in a start of the base game that places a player (its
ship, place and kit, beside the mod's galaxy), chosen on the Host form's **Other players** row (default Discover; a
start with a story gives each of them their own copy of it). In coop the host's fleets and stations are the shared
company's; with own companies they are player 1's. New players of a continued game take the start player 2 took.

A start in a galaxy of its own (a total conversion's, as SW Interworlds' starts: their location names the mod's galaxy
macro) is hosted too: the session's galaxy follows the host's start. The other players then take a start of that same
galaxy (its ship, place and kit: the host's own start when it fits, else another of that galaxy; the **Other players**
row lists only those, every other start greyed with "Another galaxy than the host's"). A galaxy whose starts all need
parts a copy cannot take (a zone whose name does not name its sector) is greyed with that reason. The default galaxy
behaves as before.

What does not work: another player in a copy of the mod's start (its crews, fleets and owned stations cannot be made per
player); a mod start that begins docked or on foot (the hosted capture takes those for no start yet).

The starts are found, not listed by hand: the launcher reads the game's data as the game's mods make it, the way X4
does (`gamedata.py`: the base game's and each DLC's catalogs, every mod's catalogs and its loose files over them, the
mods in X4's load order: a mod after the mods it depends on, else by folder name; each extension's language file
merged for the names), applies every diff to `libraries/gamestarts.xml` (`native_gate_gamestarts.Catalog`), and names
each start by its own text. So any mod's starts appear, also of mods nobody tested, and no line of code names a mod.
A mod's diff operation that does not apply is skipped as X4 skips it (the rest of the mod still counts); the base game's
and the DLCs' data stay strict. Every start of X4's own New Game menu is in the Start list: the ones a hosted game
cannot give yet are greyed, the reason in their tooltip (a tutorial, a cutscene start, a docked or on-foot start, a
mod start whose definition this reader cannot read). The developers' test starts X4 keeps out of its menu stay out.

## No mod picked
A game without mods is made exactly as before the mods feature: `tests/test_launcher_mods_none.py` runs
`tools/dev/mods_none_probe.py` on this tree and on the files of the commit the feature was made on (`X4MP_MODS_BASE`,
default b1c63e34b, the release base the mods were taken onto) and compares, byte for byte, our extension's `content.xml`, a game view's links, the profile's
extensions, the catalogs the start list reads, the start list, the session keys and the new-session command, with a mod
installed but not picked; the recipe's code only adds its `mods` key when there are mods.

## Continue, resync, hot join
A continued game uses the mods its save's sidecar names (compared like a join), else the extensions its save names.
Players who join or rejoin go through the joiner's check again. An X4 waiting on the Multiplayer page that started with
other mods starts again for the game (X4 reads its extensions only at its start).

## Not done yet
Sending mod files from the host to joiners; a check that a Steam-started X4's sync brings an item when Steam's
"Steam client is required" refuses a directly started X4; the game list showing a game's mods before joining; the start list reading a
mod's patches of DLC scripts; a link field for non-Workshop mods on the page.
