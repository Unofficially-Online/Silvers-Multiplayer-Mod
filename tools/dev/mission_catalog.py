"""Every start and every mission of the stock game (base and DLCs), for the multiplayer tests (tools/dev/mission_sweep.py).

    python tools/dev/mission_catalog.py [--gamedata DIR] [--family generic,plot] [--scope universal] [--json OUT]
    python tools/dev/mission_catalog.py starts [--gamedata DIR]

Read from the game data the launcher unpacks (src/lockstep/launcher/gamedata.py: .local/x4ls/gamedata, never in git);
nothing here is copied into the repository, only the scripts' and cues' identifiers are named. An XML comment is no
part of a script: every rule reads the scripts without them (a commented-out signal, variant or submission is none).

What counts as a mission (each one gets an id; the sweep's ledger keys its results by that id, the player and the start):
  generic   one variant of one of X4's generic mission generators (md.GenericMissions' weight table plus the
            generators outside it: md.<GM>.GenerateGenericMission with $MissionVariant = N); `gm:<script>:<N>`.
            A generator without a variant cue answers 'no variant' to whoever asks it: no id
  npc       one NPC location variant: when a station's NPC slots are validated, md.NPC_Missions.SelectMission asks
            md.<GM>.GenerateNPCMission and the client offers the mission in person there; `gmnpc:<script>:<N>`
  guild     one thread of a guild subscription, as each subscription file defines its threads (a $ThreadID set in the
            thread's register cue), with the submissions it can draw (its pool); `guild:<script>:<thread cue>`
  plot      one story script (story_*.xml, terraforming, the crises, the headquarters plot), with its chapters;
            `plot:<script>`; each research mission of the headquarters plot `plot:<script>:<cue>`
  start     one gamestart a person can pick in the menus, with its own script (gs_*.xml, the tutorials' scenario
            scripts); `start:<gamestart>`
  emergent  missions a script makes from events (signal leaks, boarding, diplomacy, the mad scientist ...);
            `emergent:<script>`
  tutorial  the tutorial missions X4 offers inside the main game (tutorial_*.xml); `tutorial:<script>`
EXCLUDED lists what is deliberately left out, and why: the Timelines scenarios and hub, the station designer, debug and
test starts, scripts nothing runs, debug missions, catalogue ids that are no mission (--json: under 'excluded').
RENAMED lists catalogue ids that were wrong with what replaced them, for the tools that carry ledger rows and playbooks
over. A cue a game never reaches (a debug or force shortcut, a cue switched off by check_value false, a cue that waits
for a signal no stock script sends) makes no mission here and changes nothing in a script's evidence.

Scope: who a mission belongs to once it runs, and so what its test checks.
  individual  the player who took it: its offer, objectives, speech, reward and end are that player's only; every
              player can take the same mission for itself (decision of 1 Nov 2026: personal missions per player)
  faction     the player's faction: in coop the shared player faction (one run, every player sees the result, e.g. a
              research unlock or the HQ), in factions mode each player's own faction
  universal   the shared world: its outcome changes what every player has (NPC factions' relations or existence,
              station owners, gates, planets, unique objects); it runs once per session and either player can drive it
The scope of a plot comes from DECISIONS (named plots, with the reason), else from what its script does (EVIDENCE).

Starts: every gamestart a person can pick in the main game's menus (not debug, not Timelines, not the station
designer), with whether it can be player 1's (the session's base start) and player 2's (a player's own start) today,
and why not; the tutorial starts are single player only (worlds of their own).
"""
import argparse
import json
import re
import sys
import xml.etree.ElementTree as ET
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EXTENSIONS = ('base', 'ego_dlc_boron', 'ego_dlc_mini_01', 'ego_dlc_mini_02', 'ego_dlc_pirate', 'ego_dlc_split',
              'ego_dlc_terran', 'ego_dlc_timelines')
FAMILIES = ('generic', 'npc', 'guild', 'plot', 'start', 'emergent', 'tutorial')
SCOPES = ('individual', 'faction', 'universal')

# How each family is tested by tools/dev/mission_sweep.py today ('-' : listed, no test yet: the ledger shows it open).
# npc: the sweep's gm_force asks GenerateGenericMission only; an NPC variant needs its station's NPC slots validated.
TESTS = {'generic': 'force', 'npc': '-', 'start': 'start', 'plot': '-', 'guild': '-', 'emergent': '-', 'tutorial': '-'}
# (the families plot, guild, emergent and tutorial get their test from tools/dev/mission_chains.py: 'chain' begun by
# the sweep's chains session, 'watch' only watched, '-' nothing to watch)

# Plots whose scope is a decision (user, 23 Nov 2026: "some missions are going to have to be universal ie when completed
# effects all players like some of the boron story line stuff other things will be individual, like some of the
# starting storylines"; the rest left to judgement). The reason is printed with each one.
DECISIONS = {
    'story_boron': ('universal', 'the Boron plot changes the shared galaxy (stations made and taken over, gates switched on)'),
    'story_boron_prelude': ('universal', 'the opening of the Boron plot (one plot for the session)'),
    'story_boron_epilogue': ('universal', 'the end of the Boron plot (one plot for the session)'),
    'story_paranid': ('universal', "the Paranid plot changes NPC factions' relations, their existence and station owners"),
    'story_split': ('universal', "the Split families' plot changes NPC factions' relations, their existence and station owners"),
    'story_yaki': ('universal', "the Yaki plot changes NPC factions' relations and their existence"),
    'story_covert_operations': ('universal', "the Terran covert operations change NPC factions' relations"),
    'story_terraforming': ('universal', 'terraforming changes planets of the shared galaxy'),
    'terraforming': ('universal', 'terraforming changes planets of the shared galaxy'),
    'crisis_xenon_khaak_combo': ('universal', 'a crisis is a galaxy event every player is in'),
    'story_hq_discovery': ('faction', "the player faction's headquarters (coop: one HQ, decision of 17 Nov; factions: each its own)"),
    'x4ep1_mentor_subscription': ('faction', "the headquarters plot (missiongroup.story_boso): the player faction's "
                                  "one HQ and its research (coop: one HQ, decision of 17 Nov; factions: each its own)"),
    'story_diplomacy_intro': ('faction', "it opens diplomacy for the player faction"),
    'story_thefan': ('faction', 'research and blueprints for the player faction, stations of the player'),
    'story_timelines_epilogue': ('faction', 'blueprints and stations for the player faction'),
    'story_research_abandoned_ships': ('faction', 'a research unlock of the player faction (Timelines content in the main game)'),
    'story_research_embassy': ('faction', 'a research of the player faction (the HQ)'),
    'story_criminal': ('individual', "the pirate starts' own storyline (the start's player)"),
    'story_hyperion': ('universal', "the Hyperion DLC's story in every start but the Hyperion start (its Start "
                       "needs player.module != 'x4ep1_gamestart_hyperion'): its end gives the Hyperion to the Paranid "
                       "faction the player sides with (that NPC faction's expeditionary patrol jobs in the shared "
                       "galaxy, the player faction's hyperion_access licence) and sends the one original Hyperion to "
                       "that faction"),
    'story_unbihexium': ('universal', "the second mini DLC's story in every main-galaxy start (its Start tests no "
                         "start): it opens the Scarlet Star gate (set_object_active on a gate of the shared galaxy) and "
                         "its end activates the envoys (NPC factions' envoy jobs, the player faction's envoy_access "
                         "licences)"),
    'story_buccaneers': ('individual', "a player's own storyline: it changes nothing every player shares"),
    'story_ventures': ('individual', "a player's own ventures"),
}
# Plot scripts that are not named story_*: terraforming, the crises, and the headquarters plot, which lives in the file
# of the mentor's subscription (missiongroup.story_boso; it defines no guild thread).
PLOT_SCRIPTS = ('terraforming', 'crisis_xenon_khaak_combo', 'x4ep1_mentor_subscription')
HQ_PLOT = 'x4ep1_mentor_subscription'
HQ_MISSION = re.compile(r'^(RM_[A-Za-z0-9_]+|Datavaults)$')   # the HQ plot's research missions (cues of its Start)
HQ_RESEARCH_WHY = ('an HQ research mission of the player faction (coop: one HQ, decision of 17 Nov; factions: each '
                   'its own)')
# Each research mission of the headquarters plot: what starts it and how a person takes it (checked against the 9.00
# script, 23 Nov 2026); a research mission not named here gets a text made from its cue.
HQ_MISSIONS = {
    'Datavaults': {
        'scope': 'universal',
        'why': "the data vaults are objects of the shared galaxy (md.PlacedObjects): a vault one player opens is open "
               "for every player, and the mission counts the galaxy's vaults",
        'trigger': "the player unlocks a data vault (the object signal 'datavault_unlocked' on the player) while the "
                   "HQ plot is past its signal-leak phase: after Boso's lines a find mission counts the galaxy's "
                   "vaults (md.PlacedObjects.Place_DataVaults) until the last one is open",
        'take': 'unlock the data vaults of the galaxy',
        'part': "Boso's count of the galaxy's data vaults",
    },
    'RM_DeliverResources': {
        'trigger': "Research_Started signals it when an HQ research starts that waits for resources (not one of the "
                   "research missions' own wares) and the HQ's storage cannot hold them: a mission to build storage "
                   "at the HQ (md.RML_BuildStation)",
        'take': "start an HQ research whose resources the HQ cannot store, then build the storage the mission names",
        'part': "storage at the HQ for a research's resources",
    },
    'RM_EngineMod': {'part': 'a time trial in Grand Exchange, then inv_antimatter_injection_sensor delivered'},
    'RM_ShieldMod': {'part': "combat data: the player's ship's shield takes hits from other launchers"},
    'RM_ShipMod': {'part': 'inv_nanite_fabricator from a contact, delivered to the HQ'},
    'RM_WeaponMod': {'part': 'a lockbox cache guarded by laser towers, then inv_charged_particle_regulator delivered'},
    'RM_SETA': {'part': "inv_damagedsingularityengine, inv_programmablefieldarray and inv_fluxcapacitor delivered (an "
                        "inv_timewarp in the player's inventory researches it at once)"},
    'RM_Warp_HQ': {
        'trigger': "RM_Warp_HQ_Wait (every 20 s) finds research_teleportation_range_03 researched and "
                   "research_warp_hq_01 not, waits for a quiet moment (no attack for 30 s, no conversation, Boso "
                   "silent for 10 min) and signals it: Boso asks for a talk face to face",
        'take': "talk to Boso in the HQ and pick the HQ warp choice (section hq_warp_ask), research "
                "research_warp_hq_01, launch the beacon and pick the destination",
        'part': 'research_warp_hq_01, then a beacon the HQ warps to',
    },
}

# Emergent sources: scope by what they are about.
EMERGENT_SCOPE = {
    'boarding': ('faction', "the player faction's boarding operations"),
    'diplomacy': ('faction', "the player faction's diplomacy"),
    'upkeep': ('faction', "the player faction's ships and stations (upkeep)"),
    'gmc_madscientist': ('individual', 'deliveries three characters offer in a talk to the player at their station '
                                       '(md.GM_BringItems.Start), every 1500 s'),
}
EMERGENT = ('signal_leaks', 'boarding', 'diplomacy', 'playerreputation', 'upkeep', 'guidance', 'gmc_madscientist')

# What a station's NPC location variant needs, besides the station (checked against the 9.00 scripts, 23 Nov 2026).
NPC_NEEDS = {
    ('GM_Assassinate', 1): "a pirate faction's station (md.$PirateFactions), and a trade, build or mining ship of "
                           "another active faction (not Xenon or Kha'ak) within 2 clusters of the player",
    ('GM_DeployInPlace', 1): "entry points of the player's sector (LIB_Generic.FindSectorEntryPoints): a satellite near "
                             "one, else laser towers or mines at one or at a station",
    ('GM_Destroy_Objects', 1): "half the time pirate mines or rigged asteroids in the player's sector; else, at a Scale "
                               "Plate or Hatikvah station, an enemy L or XL ship within 2 clusters of the player",
    ('GM_Patrol', 1): "3 stations of the station's owner to patrol, and commandeerable enemy fight ships (S, M, L) "
                      "within 1 cluster of the player",
    ('GM_Patrol', 2): "a sector of the station's owner within 1 jump of it, and commandeerable enemy S or M ships "
                      "within 1 cluster of the player",
    ('GM_RepairObject', 1): "satellites of the station's owner in its cluster with their hull under 80 %",
    ('GM_RepairSignalLeaks', 1): 'a target station (Setup_FindCivilianStation) with data leaks or room for them',
    ('GM_RetrieveItem', 1): "a commandeerable S or M ship of the station's owner within 2 clusters of the station (the "
                            "item is taken from it), and a corridor and room of the station to deliver it to",
    ('GM_Scan', 1): "an enemy faction of the station's owner and something of it to scan (ship, station, module, "
                    "person or ware)",
}
NPC_OFFERED = ("in person at a station: when its NPC slots are validated (NPC_Instantiation fills them as the player "
               "comes to it; the generic manager on; the station not the player's; its owner not civilian, Kha'ak or "
               "Xenon; under 3 location missions there), md.NPC_Missions.SelectMission picks one of its generators at "
               "random; the client stands in a generic NPC slot and offers it in a talk (not on the mission board)")

# Scripts and catalogue ids left out on purpose, each checked against the 9.00 scripts (23 Nov 2026): id -> (files,
# why). The rules add what they find themselves (a generator without a variant, a thread without submissions, a mission
# or NPC variant nothing asks for, a generic mission library nothing runs, the starts that are no main game).
LEFT_OUT = {
    'emergent:mc_management': (('base/md/mc_management.xml',),
                               "no mission source: md.MC_Management.Thread_Manager runs the guild threads for the "
                               "subscription scripts (their missions are the guild entries); its Sequential_Test and "
                               "Parallel_Test are developer tests no script signals"),
    'emergent:showcases': (('base/md/showcases.xml',),
                           "developer showcase scenarios: every cue is a force cue no stock script signals"),
    'emergent:npc_agent': (('base/md/npc_agent.xml',),
                           "it places the diplomacy agents; its one create_mission is DEBUG_Guidance (only with "
                           "$DebugChance 100); the agents' missions are emergent:diplomacy's"),
    'emergent:we_distress_call': (('base/md/we_distress_call.xml',),
                                  "no stock script signals its StartGeneric in 9.00 (no script names "
                                  "md.WE_Distress_Call)"),
    'script:GenericMissions': (('base/md/genericmissions.xml',),
                               "the generic missions' manager: its own create_missions are guidance helpers to an "
                               "offer, not missions; the missions it offers are the generic entries"),
    'tutorial:tutorial_stations_operations': (('base/md/tutorial_stations_operations.xml',),
                                              "its Trigger checks false (unimplemented in 9.00): it never offers"),
    'tutorial:tutorial_global': (('base/md/tutorial_global.xml',),
                                 "the in-game hints (help messages near stations, anomalies, leaks): no offer and no "
                                 "mission"),
    'script:Tutorials': (('base/md/tutorials.xml',),
                         "the tutorials' shared helper (their register, the hint reset): no offer and no mission"),
    'script:GMC_Dynamic': (('base/md/gmc_dynamic.xml',),
                           "dynamic mission chains: its Manager's PlayerChangedSector is switched off (check_value "
                           "false) and its Mission_Prison and Mission_FetchItem are signalled by no script; other "
                           "scripts use only its helper libraries"),
    'script:GM_Ambush': (('base/md/gm_ambush.xml',),
                         "only GMC_Dynamic's Ambush_Player_Once evaluation runs it, and that evaluation is commented "
                         "out of the evaluation register (whose manager is switched off too)"),
}
# Catalogue ids that were wrong, with what replaced them: the first new id takes the old entry's ledger rows and
# playbook, the others were inside it; no new id: the old entry is no mission (EXCLUDED says why; the generator of the
# phantom gm:GM_AchieveCoverage:1 is EXCLUDED as gm:GM_AchieveCoverage).
RENAMED = {
    'guild:x4ep1_mentor_subscription': (
        'plot:x4ep1_mentor_subscription', 'plot:x4ep1_mentor_subscription:Datavaults',
        'plot:x4ep1_mentor_subscription:RM_DeliverResources', 'plot:x4ep1_mentor_subscription:RM_EngineMod',
        'plot:x4ep1_mentor_subscription:RM_ShieldMod', 'plot:x4ep1_mentor_subscription:RM_ShipMod',
        'plot:x4ep1_mentor_subscription:RM_WeaponMod', 'plot:x4ep1_mentor_subscription:RM_SETA',
        'plot:x4ep1_mentor_subscription:RM_Warp_HQ'),
    'gm:GM_AchieveCoverage:1': (),
    'emergent:mc_management': (),
    'emergent:showcases': (),
    'emergent:npc_agent': (),
    'emergent:we_distress_call': (),
    'tutorial:tutorial_stations_operations': (),
    'tutorial:tutorial_global': (),
}

COMMENT = re.compile(r'<!--.*?-->', re.S)
CUE = re.compile(r'<cue\s+name="([^"]+)"([^>]*)>')
MDSCRIPT = re.compile(r'<mdscript\s+name="([^"]+)"')
GENERATOR = re.compile(r'<cue\s+name="GenerateGenericMission"[\s>/]')
VARIANT = re.compile(r'^GenerateGenericMission_Variant_(\d+)$')
NPC_VARIANT = re.compile(r'^GenerateNPCMission_Variant_(\d+)$')
FORCED = re.compile(r'\$MissionVariant\s*==\s*(\d+)')
WEIGHTS = re.compile(r'\{md\.([A-Za-z0-9_]+)\.GenerateGenericMission\}\s*=')
CHAPTER = re.compile(r'^Ch(\d+)_(\d+_)?[A-Za-z]')
PHASE = re.compile(r'^Phase_[A-Za-z]')
RELATIONS = ('set_faction_relation', 'add_faction_relation')
UNLOCKS = ('add_research', 'add_blueprints', 'add_licence')
WORLD = ('set_owner', 'create_station', 'set_object_active', 'set_faction_active')
COUNTED = WORLD + UNLOCKS + ('destroy_object', 'create_mission', 'create_offer')
MISSION_SITES = ('create_mission', 'create_offer', 'create_mission_thread_offer')
WORD = re.compile(r'[A-Za-z_][A-Za-z0-9_]*')
QUALIFIED = re.compile(r'\bmd\.([A-Za-z_][A-Za-z0-9_]*)\.([A-Za-z_][A-Za-z0-9_]*)')
LIBRARY_START = re.compile(r'^md\.([A-Za-z_][A-Za-z0-9_]*)\.Start$')
DEBUG_NAME = re.compile(r'debug|_force$|^force_', re.I)          # the scripts' own test shortcuts (as mission_chains)
DEBUG_CHECK = re.compile(r'^\s*(player\.debug|\$DebugChance\s*==\s*100)\s*$')
NOT_SIGNALS = ('cancel_cue', 'reset_cue', 'remove_cue', 'debug_text')   # they name a cue to stop it, or only log
NOT_SIGNAL_KEYS = ('comment', 'sel')   # a note, and a DLC diff's selector (it names a cue to patch it)
SIGNALS = ('signal_cue', 'signal_cue_instantly')
SUBMISSION = re.compile(r'\$Cue\s*=\s*md\.([A-Za-z_][A-Za-z0-9_]*)\.([A-Za-z_][A-Za-z0-9_]*)')
MISSION_TYPE = re.compile(r'\$MissionType\s*=\s*missiontype\.([A-Za-z_]+)')
SUBMISSION_LIB = re.compile(r'\$SubMissionLib\s*=\s*([A-Za-z_][A-Za-z0-9_]*)')
SITUATIONS = re.compile(r'\$ThreadConditionLibs\s*=\s*\[([^\]]*)\]')
RESEARCH_WARE = re.compile(r'^ware\.([a-z0-9_]+)$')
TIMELINES = 'ego_dlc_timelines'


def gamedata(path=None):
    """The unpacked tree to read: a folder given (a tree, or a launcher cache: its newest tree), else this checkout's
    launcher cache (src/lockstep/launcher/gamedata.py: one tree per set of catalogs in it)."""
    sys.path.insert(0, str(ROOT / 'src'))
    from lockstep.launcher.gamedata import current
    path = current(Path(path) if path else ROOT / '.local/x4ls/gamedata')
    if not (path / 'base/md').is_dir():
        raise SystemExit(f'{path}: no unpacked game data (run `python tools/x4ls.py starts` once: it unpacks it)')
    return path


def scripts(root):
    """{file stem: [(extension, path, text, is_diff)]} for every md/*.xml, base first."""
    out = {}
    for ext in EXTENSIONS:
        for path in sorted((root / ext / 'md').glob('*.xml')) if (root / ext / 'md').is_dir() else ():
            text = path.read_text(encoding='utf-8', errors='replace')
            out.setdefault(path.stem, []).append((ext, path, text, '<diff' in text[:400] and not MDSCRIPT.search(text)))
    return out


def uncommented(text):
    """A script's text without its XML comments (a commented-out line is no part of the script)."""
    return COMMENT.sub('', text)


def parse_text(text):
    """The XML tree of one script's text (the parser drops its comments), or None when it does not parse."""
    try:
        return ET.fromstring(text.encode('utf-8'))
    except ET.ParseError:
        return None


def file_list(versions):
    return ['%s/md/%s.xml' % (ext, path.stem) for ext, path, _, _ in versions]


def script_name(versions):
    """The MD script name of a file's versions (its <mdscript name>), or None when every version is a diff."""
    for _, _, text, _ in versions:
        found = MDSCRIPT.search(text)
        if found:
            return found.group(1)
    return None


def waits_for_own_signal(conditions):
    """True when a cue's only event is its own signal (event_cue_signalled without a cue): it runs when signalled."""
    events = [element for element in conditions.iter() if element.tag.startswith('event_')]
    return len(events) == 1 and events[0].tag == 'event_cue_signalled' and not events[0].get('cue')


class Reach:
    """Which cues of the stock scripts a game can run. A cue whose only event is its own signal runs when a script names
    it where a cue can be handed a signal (a signal_cue, a parameter, a value, a table: the same script by its bare
    name, any script as md.<Script>.<Cue>); naming it to cancel or reset it, to wait for it or to read its state is no
    signal. A cue named for a developer's shortcut (debug, force), switched off (check_value false) or checking
    player.debug or a debug chance of 100 is never reached by play. The parser drops the XML comments."""

    def __init__(self, md):
        self.versions = {}       # stem -> [(extension, root element)]
        self.names = {}          # stem -> words its attribute values name
        self.qualified = {}      # 'Script.Cue' -> [(stem, root, element)] that name md.Script.Cue
        self.by_script = {}      # MD script name -> the 'Script.Cue' names of it that some script names
        self.script_names = {}   # stem -> MD script name
        self.stems = {}          # MD script name -> stem
        self.cue_index = {}      # stem -> {cue name: cue element} (made when first asked)
        self.parent_maps = {}    # id(root) -> {child: parent}
        for stem, versions in md.items():
            words = set()
            trees = []
            for ext, _, text, _ in versions:
                root = parse_text(text)
                if root is None:
                    continue
                trees.append((ext, root))
                if root.tag == 'mdscript' and root.get('name'):
                    self.script_names[stem] = root.get('name')
                    self.stems[root.get('name')] = stem
                self.collect(stem, root, words)
            self.versions[stem] = trees
            self.names[stem] = words

    def collect(self, stem, root, words):
        """The words and md.<Script>.<Cue> names of one tree's attribute values that can hand a cue a signal."""
        for element in root.iter():
            if element.tag.startswith(('event_', 'check_')) or element.tag in NOT_SIGNALS:
                continue
            for key, value in element.attrib.items():
                if key in NOT_SIGNAL_KEYS or (key == 'name' and element.tag in ('cue', 'library')):
                    continue
                if key == 'cue' and element.tag not in SIGNALS:
                    continue    # create_mission, create_cue_actor, update_mission ...: the cue that owns the thing
                words.update(WORD.findall(value))
                for script, cue in QUALIFIED.findall(value):
                    qualified = '%s.%s' % (script, cue)
                    self.qualified.setdefault(qualified, []).append((stem, root, element))
                    self.by_script.setdefault(script, set()).add(qualified)
            if element.tag in SIGNALS and element.get('cue') == 'parent':
                self.add_parent_signal(root, element, words)

    def add_parent_signal(self, root, element, words):
        """signal_cue cue="parent" in a cue signals the cue above that cue."""
        cues = [node for node in self.ancestors(root, element) if node.tag == 'cue']
        if len(cues) >= 2:
            words.add(cues[1].get('name'))

    def parent_map(self, root):
        key = id(root)
        if key not in self.parent_maps:
            self.parent_maps[key] = {child: parent for parent in root.iter() for child in parent}
        return self.parent_maps[key]

    def ancestors(self, root, element):
        parents = self.parent_map(root)
        node = parents.get(element)
        while node is not None:
            yield node
            node = parents.get(node)

    def roots(self, stem):
        return self.versions.get(stem, [])

    def named(self, stem, cue_name):
        """True when a stock script names this cue where it can hand it a signal."""
        if cue_name in self.names.get(stem, ()):
            return True
        return '%s.%s' % (self.script_names.get(stem), cue_name) in self.qualified

    def why_never(self, stem, node):
        """Why play never runs what is inside this element (a cue, a library, a do_if), or None."""
        if node.tag in ('do_if', 'do_elseif'):
            value = node.get('value') or ''
            if value.strip() == 'false':
                return 'a do_if false'
            if DEBUG_CHECK.match(value):
                return 'only with ' + value.strip()
            return None
        if node.tag not in ('cue', 'library'):
            return None
        name = node.get('name') or ''
        if DEBUG_NAME.search(name):
            return 'debug cue %s' % name
        conditions = node.find('conditions')
        if conditions is None:
            return None
        for check in conditions:
            value = check.get('value') or ''
            if check.tag == 'check_value' and value.strip() == 'false':
                return 'cue %s is switched off (check_value false)' % name
            if check.tag == 'check_value' and DEBUG_CHECK.match(value):
                return 'cue %s only with %s' % (name, value.strip())
        if node.tag == 'cue' and waits_for_own_signal(conditions) and not self.named(stem, name):
            return 'cue %s waits for a signal no stock script sends' % name
        return None

    def why_unreached(self, stem, root, element):
        """Why play never runs this element (the first reason on its way up to the script), or None."""
        for node in self.ancestors(root, element):
            reason = self.why_never(stem, node)
            if reason:
                return reason
        return None

    def callers(self, qualified, skip=None):
        """Script names that name md.<qualified> on a path a game can reach (not the script `skip`)."""
        out = set()
        for stem, root, element in self.qualified.get(qualified, ()):
            if stem == skip:
                continue
            if self.why_unreached(stem, root, element) or self.why_never(stem, element):
                continue
            out.add(self.script_names.get(stem, stem))
        return sorted(out)

    def callers_of_script(self, name, skip=None):
        """Script names that name anything of md.<name> on a path a game can reach (not the script `skip`)."""
        out = set()
        for qualified in self.by_script.get(name, ()):
            out.update(self.callers(qualified, skip))
        return sorted(out)

    def cue(self, script, cue_name):
        """(stem, root, cue element) of a cue of an MD script, or None."""
        stem = self.stems.get(script)
        if stem is None:
            return None
        if stem not in self.cue_index:
            index = {}
            for _, root in self.roots(stem):
                for node in root.iter('cue'):
                    index.setdefault(node.get('name'), (stem, root, node))
            self.cue_index[stem] = index
        return self.cue_index[stem].get(cue_name)


def evidence(stem, reach):
    """What a script does to the world on paths a game can reach: NPC-faction relations, existence, owners, unlocks
    (counts); a developer's shortcut changes nothing a player sees and is not counted."""
    seen = Counter()
    for _, root in reach.roots(stem):
        for element in root.iter():
            if element.tag not in COUNTED and element.tag not in RELATIONS:
                continue
            if reach.why_unreached(stem, root, element):
                continue
            if element.tag in RELATIONS:
                factions = [element.get(key) for key in ('faction', 'otherfaction') if element.get(key) is not None]
                npc_only = factions and not any('player' in faction for faction in factions)
                seen['npc_relations' if npc_only else 'player_relations'] += 1
            else:
                seen[element.tag] += 1
    return seen


def judged(name, seen):
    """(scope, reason) of a plot: the decision if there is one, else from its evidence."""
    if name in DECISIONS:
        return DECISIONS[name]
    if seen['npc_relations'] or seen['set_faction_active']:
        return 'universal', "it changes NPC factions' relations or existence"
    if any(seen[u] for u in UNLOCKS):
        return 'faction', 'it unlocks research, blueprints or licences for the player faction'
    return 'individual', 'it changes nothing every player shares'


def entry(eid, family, script, files, scope, why, part='', **more):
    return {'id': eid, 'family': family, 'script': script, 'files': files, 'part': part, 'scope': scope, 'why': why,
            'test': TESTS[family], **more}


def leave_out(excluded, eid, files, why):
    """One EXCLUDED row (when the caller keeps the list)."""
    if excluded is not None:
        excluded.append({'id': eid, 'files': list(files), 'why': why})


# ---------------------------------------------------------------- generic and NPC location missions

def weight_table(md):
    """The generators md.GenericMissions' weight table names (in its order)."""
    table = []
    for _, _, text, _ in md.get('genericmissions', ()):
        for name in WEIGHTS.findall(uncommented(text)):
            if name not in table:
                table.append(name)
    return table


def generator_variants(reach, stem):
    """The variants a generator has: its GenerateGenericMission_Variant_N cues and the $MissionVariant == N its
    GenerateGenericMission cue dispatches on."""
    variants = set()
    for _, root in reach.roots(stem):
        for node in root.iter('cue'):
            found = VARIANT.match(node.get('name') or '')
            if found:
                variants.add(int(found.group(1)))
            if node.get('name') == 'GenerateGenericMission':
                for test in node.iter():
                    if test.tag in ('do_if', 'do_elseif'):
                        variants.update(int(number) for number in FORCED.findall(test.get('value') or ''))
    return sorted(variants)


def own_force_cues(reach, stem):
    """The script's own developer force cues (<force>) that ask its generator."""
    names = []
    for _, root in reach.roots(stem):
        for node in root.iter('cue'):
            if node.find('force') is None:
                continue
            for signal in node.iter():
                if signal.tag in SIGNALS and signal.get('cue') == 'GenerateGenericMission':
                    names.append(node.get('name'))
                    break
    return names


def offered_text(reach, name, stem, in_table):
    """How stock play offers a generator's missions."""
    if in_table:
        return 'in the weight table'
    askers = reach.callers(name + '.GenerateGenericMission', skip=stem)
    if askers:
        return 'outside the weight table: asked by %s' % ', '.join(askers)
    starters = reach.callers(name + '.Start', skip=stem)
    if starters:
        return ('outside the weight table: no stock script asks its generator (the sweep forces it); stock play '
                'reaches its missions only through %s (md.%s.Start)' % (', '.join(starters), name))
    forces = own_force_cues(reach, stem)
    own = ' (its own debug cue %s)' % ', '.join(forces) if forces else ''
    return 'outside the weight table and reached by no stock script: force only%s' % own


def generic(md, reach=None, excluded=None):
    """Every variant of every generic mission generator (forced by the test: $MissionVariant = N); a generator without
    a variant cue answers 'no variant' to whoever asks and gets no id."""
    reach = reach or Reach(md)
    table = weight_table(md)
    out = []
    for stem, versions in sorted(md.items()):
        name = script_name(versions)
        if not name or not any(GENERATOR.search(uncommented(text)) for _, _, text, _ in versions):
            continue
        files = file_list(versions)
        variants = generator_variants(reach, stem)
        if not variants:
            leave_out(excluded, 'gm:%s' % name, files,
                      'its generator has no variant cue (it answers MISSION_NO_VARIANT to every ask); its missions '
                      'come from other scripts through md.%s.Start' % name)
            continue
        offered = offered_text(reach, name, stem, name in table)
        for variant in variants:
            out.append(entry('gm:%s:%d' % (name, variant), 'generic', name, files, 'individual',
                             "a generic mission is the player's own (decision of 1 Nov 2026)", 'variant %d' % variant,
                             generator='md.%s.GenerateGenericMission' % name, variant=variant, offered=offered))
    return out


def npc_generators(reach):
    """The generators md.NPC_Missions.SelectMission asks (its $Cue = md.<GM>.GenerateNPCMission choices)."""
    asked = []
    for _, root in reach.roots('npc_missions'):
        for node in root.iter('cue'):
            if node.get('name') != 'SelectMission':
                continue
            for element in node.iter('set_value'):
                for script, cue in QUALIFIED.findall(element.get('exact') or ''):
                    if cue == 'GenerateNPCMission' and script not in asked:
                        asked.append(script)
    return asked


def npc_variants(reach, stem):
    variants = set()
    for _, root in reach.roots(stem):
        for node in root.iter('cue'):
            found = NPC_VARIANT.match(node.get('name') or '')
            if found:
                variants.add(int(found.group(1)))
    return sorted(variants)


def npc(md, reach=None, excluded=None):
    """Every NPC location variant of a generator md.NPC_Missions.SelectMission asks (`gmnpc:<GM>:<N>`); the NPC
    variants of a generator it does not ask make nothing and are left out."""
    reach = reach or Reach(md)
    asked = npc_generators(reach)
    selector_text = ''.join(text for _, _, text, _ in md.get('npc_missions', ()))
    out = []
    for stem, versions in sorted(md.items()):
        name = script_name(versions)
        variants = npc_variants(reach, stem)
        if not name or not variants:
            continue
        files = file_list(versions)
        if name not in asked:
            commented = 'md.%s.GenerateNPCMission' % name in selector_text
            why = ("md.NPC_Missions.SelectMission does not ask its generator in 9.00 (%s)"
                   % ('its line there is commented out' if commented else 'it is not among the choices'))
            for variant in variants:
                leave_out(excluded, 'gmnpc:%s:%d' % (name, variant), files, why)
            continue
        for variant in variants:
            needs = NPC_NEEDS.get((name, variant), 'the checks of its cue GenerateNPCMission_Variant_%d' % variant)
            out.append(entry('gmnpc:%s:%d' % (name, variant), 'npc', name, files, 'individual',
                             "a generic mission is the player's own (decision of 1 Nov 2026)",
                             'NPC variant %d' % variant, generator='md.%s.GenerateNPCMission' % name, variant=variant,
                             offered=NPC_OFFERED, needs=needs))
    return out


# ---------------------------------------------------------------- guild threads

def submission_library(reach, script, cue_name):
    """The generic mission library a submission cue starts (its ref="md.<GM>.Start"), or None."""
    found = reach.cue(script, cue_name)
    if found is None:
        return None
    for element in found[2].iter():
        started = LIBRARY_START.match(element.get('ref') or '')
        if started:
            return started.group(1)
    return None


def submissions(reach, library):
    """[{key, cue, type, library}] a thread can draw: the $Submissions.$<key> its submission library sets."""
    out = []
    if library is None:
        return out
    for element in library.iter('set_value'):
        name = element.get('name') or ''
        value = element.get('exact') or ''
        submission = SUBMISSION.search(value)
        if not name.startswith('$Submissions.$') or not submission:
            continue
        mission_type = MISSION_TYPE.search(value)
        script = submission.group(1)
        cue_name = submission.group(2)
        out.append({'key': name[len('$Submissions.$'):], 'cue': '%s.%s' % (script, cue_name),
                    'type': mission_type.group(1) if mission_type else None,
                    'library': submission_library(reach, script, cue_name)})
    return out


def commented_submissions(text, library_name):
    """True when the raw text of a submission library holds submission lines that are all commented out."""
    start = text.find('<library name="%s"' % library_name)
    if start < 0:
        return False
    end = text.find('</library>', start)
    raw = text[start:end]
    return '$Submissions.$' in raw and '$Submissions.$' not in uncommented(raw)


def threads(reach, stem, root):
    """[{thread, cue, register, guild, library, type, when}] of every thread one subscription file defines."""
    libraries = {node.get('name'): node for node in root.iter('library')}
    out = []
    for element in root.iter('set_value'):
        if element.get('name') != '$ThreadID':
            continue
        cues = [node for node in reach.ancestors(root, element) if node.tag == 'cue']
        if len(cues) < 3:
            continue
        register = cues[0]
        actions = reach.parent_map(root).get(element)
        definition = ''
        for sibling in actions.iter('set_value'):
            if sibling.get('name') == '$Thread':
                definition = sibling.get('exact') or ''
        library = SUBMISSION_LIB.search(definition)
        mission_type = MISSION_TYPE.search(definition)
        out.append({'thread': (element.get('exact') or '').strip("'").lstrip('$'), 'cue': cues[1].get('name'),
                    'register': register.get('name'), 'guild': cues[2].get('name'),
                    'library': library.group(1) if library else None,
                    'library_node': libraries.get(library.group(1)) if library else None,
                    'type': mission_type.group(1) if mission_type else None,
                    'when': thread_situations(definition)})
    return out


def thread_situations(definition):
    """The situations a thread is offered in ($ThreadConditionLibs: Situation__Cold_War ... -> Cold_War ...)."""
    found = SITUATIONS.search(definition)
    if not found:
        return []
    out = []
    for item in found.group(1).split(','):
        name = item.strip().split('.')[-1]       # a DLC's thread names the base's libraries as md.<Script>.<Lib>
        if name:
            out.append(name.replace('Situation__', ''))
    return out


def thread_part(thread):
    """'<guild> / <thread>' (the thread cue without its guild's prefix)."""
    prefix = thread['guild'] + '_'
    name = thread['cue']
    return '%s / %s' % (thread['guild'], name[len(prefix):] if name.startswith(prefix) else name)


def empty_pool_why(thread, text):
    """Why a thread without submissions is left out (its library's lines commented out, or none at all)."""
    library = thread['library'] or 'its submission library'
    if commented_submissions(text, thread['library'] or ''):
        state = 'has every submission commented out'
    else:
        state = 'sets no submission'
    return ('its submission pool is empty in 9.00 (%s %s), so the thread manager cleans its offer up: it makes no '
            'mission' % (library, state))


def guild(md, reach=None, excluded=None):
    """Every thread a guild subscription defines (a $ThreadID set in the thread's register cue, the thread's cue its
    parent, the guild's cue above that), with the submissions it can draw. A thread whose pool is empty never makes an
    offer (MC_Management's Thread_Manager cleans up a thread without submission keys) and is left out."""
    reach = reach or Reach(md)
    out = []
    for stem, versions in sorted(md.items()):
        texts = {ext: text for ext, _, text, _ in versions}
        for ext, root in reach.roots(stem):
            if root.tag != 'mdscript':
                continue
            for thread in threads(reach, stem, root):
                eid = 'guild:%s:%s' % (stem, thread['cue'])
                files = ['%s/md/%s.xml' % (ext, stem)]
                pool = submissions(reach, thread['library_node'])
                if not pool:
                    leave_out(excluded, eid, files, empty_pool_why(thread, texts.get(ext, '')))
                    continue
                libraries = sorted({item['library'] for item in pool if item['library']})
                out.append(entry(eid, 'guild', stem, files, 'individual', "a guild's missions are its subscriber's own",
                                 thread_part(thread), thread=thread['thread'], register=thread['register'],
                                 guild=thread['guild'], missiontype=thread['type'], when=thread['when'],
                                 submissions=pool, pool=libraries))
    return out


# ---------------------------------------------------------------- plots and the headquarters plot's research missions

def top_cue(reach, stem):
    """The script's root cue: the top cue named Start, else its first top cue (as mission_chains reads a plot)."""
    for _, root in reach.roots(stem):
        top = root.find('cues')
        if root.tag != 'mdscript' or top is None:
            continue
        cues = top.findall('cue')
        for node in cues:
            if node.get('name') == 'Start':
                return node
        if cues:
            return cues[0]
    return None


def plot_part(versions, root_cue):
    """'N chapters, M parts' of a plot (cues Ch<N>_... and Ch<N>_<M>_...), and its phases (the headquarters plot's
    Phase_* cues of its root that make a mission)."""
    chapters = set()
    parts = set()
    for _, _, text, _ in versions:
        for name, _ in CUE.findall(uncommented(text)):
            match = CHAPTER.match(name)
            if match and match.group(2):
                parts.add(name)
            elif match:
                chapters.add(int(match.group(1)))
    phases = []
    for node in root_cue.findall('cues/cue') if root_cue is not None else ():
        if PHASE.match(node.get('name') or '') and node.find('.//create_mission') is not None:
            phases.append(node.get('name'))
    part = '%d chapters, %d parts' % (len(chapters), len(parts))
    if phases:
        part += '; %d phases' % len(phases)
    return part


def plots(md, reach=None):
    """Every plot script (story_*.xml and PLOT_SCRIPTS), its scope (DECISIONS, else its evidence) and its root cue."""
    reach = reach or Reach(md)
    out = []
    for stem, versions in sorted(md.items()):
        if not (stem.startswith('story_') or stem in PLOT_SCRIPTS):
            continue
        seen = evidence(stem, reach)
        root_cue = top_cue(reach, stem)
        scope, why = judged(stem, seen)
        out.append(entry('plot:%s' % stem, 'plot', stem, file_list(versions), scope, why, plot_part(versions, root_cue),
                         evidence=dict(seen), root=root_cue.get('name') if root_cue is not None else None,
                         patched_by=[ext for ext, _, _, diff in versions if diff]))
    return out


def first_cue_element(node, tag, wanted=None):
    """The first cue at or under `node` whose own actions hold `tag` (with type `wanted`), or None."""
    for cue in node.iter('cue'):
        actions = cue.find('actions')
        if actions is None:
            continue
        for element in actions.iter(tag):
            if wanted is None or element.get('type') == wanted:
                return cue
    return None


def first_cue_with(node, tag, wanted=None):
    """The name of the first cue at or under `node` whose own actions hold `tag` (with type `wanted`), or None."""
    found = first_cue_element(node, tag, wanted)
    return found.get('name') if found is not None else None


def readable_cue(research, cue):
    """The name of the cue nearest to `cue` (a cue at or under the research mission's cue `research`) whose state the
    chains watch can read from outside: `cue` itself when neither it nor a cue between it and `research` is instantiated
    or a library, else the cue right above the highest one that is (an instance's state, or a library copy's, cannot be
    read: RM_ShipMod_StartMission, RM_WeaponMod_StartMission and RM_SETA_StartMission are instantiated, so their static
    parent <mission>_Mission is read). None when `research` itself is hidden."""
    parents = {child: parent for parent in research.iter() for child in parent}
    chain = []
    node = cue
    while node is not None:
        if node.tag in ('cue', 'library'):
            chain.append(node)
        if node is research:
            break
        node = parents.get(node)
    readable = cue
    for position, node in enumerate(chain):
        if node.tag == 'library' or node.get('instantiate') == 'true':
            # chain runs from `cue` up to `research`: the last hidden one found is the highest
            readable = chain[position + 1] if position + 1 < len(chain) else None
    return readable.get('name') if readable is not None else None


def mission_end_cue(node):
    """The cue under `node` that ends its mission as done: one that removes it as completed, else the EndSignalCue
    a mission library (RML) signals when its objective is met, else the first that removes it."""
    completed = first_cue_with(node, 'remove_mission', 'completed')
    if completed:
        return completed
    removers = {cue.get('name') for cue in node.iter('cue') if cue.find('actions/remove_mission') is not None}
    for param in node.iter('param'):
        if param.get('name') == 'EndSignalCue' and param.get('value') in removers:
            return param.get('value')
    return first_cue_with(node, 'remove_mission')


def research_ware(node):
    for element in node.findall('actions/set_value'):
        if element.get('name') == '$ResearchWare':
            found = RESEARCH_WARE.match(element.get('exact') or '')
            if found:
                return found.group(1)
    return None


def research_trigger(ware, mission_cue):
    """What starts a research mission whose cue waits for the HQ research to open (UnlockResearch) and names its
    research ware."""
    return ("once the HQ research is open (UnlockResearch completes) and no precursor of %s is researched yet: the "
            "player starts research %s at the HQ, Boso speaks, and the mission begins (cue %s)"
            % (ware, ware, mission_cue))


def hq_mission(node, script, files):
    """The entry of one research mission of the headquarters plot (its cue `node`), with its own chain fields; its watch
    list names the cues the chains watch can read (readable_cue): the mission's cue, the cue that makes its mission (or
    the static cue above it) and its end cue."""
    name = node.get('name')
    known = HQ_MISSIONS.get(name, {})
    ware = research_ware(node)
    mission_element = first_cue_element(node, 'create_mission')
    mission_cue = mission_element.get('name') if mission_element is not None else name
    end_cue = mission_end_cue(node)
    cues = {cue.get('name'): cue for cue in node.iter('cue')}
    if known.get('trigger'):
        trigger = known['trigger']
    elif ware:
        trigger = research_trigger(ware, mission_cue)
    else:
        trigger = 'cue %s of the HQ plot (its own conditions)' % name
    if known.get('take'):
        take = known['take']
    elif ware:
        take = 'start research %s at the HQ, then play the mission Boso gives' % ware
    else:
        take = 'play the mission cue %s gives' % mission_cue
    watch = []
    for cue_name in (name, mission_cue, end_cue):
        readable = readable_cue(node, cues[cue_name]) if cue_name in cues else None
        if readable and readable not in watch:
            watch.append(readable)
    part = known.get('part') or ('research %s' % ware if ware else 'an HQ mission')
    item = entry('plot:%s:%s' % (HQ_PLOT, name), 'plot', HQ_PLOT, files, known.get('scope', 'faction'),
                 known.get('why', HQ_RESEARCH_WHY), part, root=name, trigger=trigger, research=ware,
                 begins=trigger, take=take, ends='cue %s completes' % end_cue if end_cue else 'no end cue',
                 watch=watch, md_script=script, offer=None, accept=None, end_cue=end_cue, kind=None)
    item['test'] = 'watch' if end_cue else '-'
    return item


def hq_missions(md, reach=None, excluded=None):
    """Each research mission of the headquarters plot (the cues RM_* and Datavaults of its Start that make a mission),
    with what starts it; one that waits for a signal no stock script sends makes nothing and is left out. The chain
    fields (begins, take, ends, watch) are its own: mission_chains reads a plot from its root."""
    reach = reach or Reach(md)
    root_cue = top_cue(reach, HQ_PLOT)
    if root_cue is None:
        return []
    script = reach.script_names.get(HQ_PLOT)
    files = file_list(md[HQ_PLOT])
    out = []
    for node in root_cue.findall('cues/cue'):
        name = node.get('name') or ''
        if not HQ_MISSION.match(name) or node.find('.//create_mission') is None:
            continue
        never = reach.why_never(HQ_PLOT, node)
        if never:
            leave_out(excluded, 'plot:%s:%s' % (HQ_PLOT, name), files,
                      'it makes no mission in 9.00: %s (only its own cues cancel it)' % never)
            continue
        out.append(hq_mission(node, script, files))
    return out


# ---------------------------------------------------------------- emergent sources and tutorials

def started_libraries(reach, stem):
    """The generic mission libraries a script starts (ref="md.<GM>.Start") on paths a game can reach, not its own."""
    own = reach.script_names.get(stem)
    found = set()
    for _, root in reach.roots(stem):
        for element in root.iter():
            started = LIBRARY_START.match(element.get('ref') or '')
            if not started or started.group(1) == own or not started.group(1).startswith(('GM_', 'GMC_')):
                continue
            if not reach.why_unreached(stem, root, element):
                found.add(started.group(1))
    return sorted(found)


def emergent(md, reach=None):
    reach = reach or Reach(md)
    out = []
    for stem in EMERGENT:
        versions = md.get(stem, ())
        if not versions:
            continue
        seen = evidence(stem, reach)
        pool = started_libraries(reach, stem)
        scope, why = EMERGENT_SCOPE.get(stem, ('individual', 'missions made for the player an event happened to'))
        part = '%d mission(s) made' % seen['create_mission'] + ('; starts %s' % ', '.join(pool) if pool else '')
        out.append(entry('emergent:%s' % stem, 'emergent', stem, file_list(versions), scope, why, part,
                         evidence=dict(seen), pool=pool))
    return out


def tutorials(md):
    out = []
    for stem, versions in sorted(md.items()):
        if stem.startswith('tutorial_') and 'tutorial:%s' % stem not in LEFT_OUT:
            out.append(entry('tutorial:%s' % stem, 'tutorial', stem, file_list(versions),
                             'individual', "a tutorial teaches the player who took it"))
    return out


# ---------------------------------------------------------------- starts

def start_catalog(root):
    sys.path.insert(0, str(ROOT / 'tools/dev'))
    import native_gate_gamestarts as gamestarts
    return gamestarts.Catalog(root, root)


def playable(row):
    """A start a person can pick in the main game: not debug/test, not Timelines, not the station designer."""
    reasons = set(row['reasons'])     # the catalog's own reason lines (native_gate_gamestarts.REFUSED_TAGS and its checks)
    return not (row['id'].startswith(('test_', 'scenario_')) or row['id'] in ('default', 'thevoid', 'testbed1', 'x4ep1_gamestart_hub')
                or reasons & {'debug start', 'Timelines hub', 'test or Timelines scenario start'} or row['id'] == 'x4ep1_gamestart_workshop')


def start_sector(row):
    """The sector macro a start puts the player in (its location's sector, or the sector of its zone), or None."""
    location = (row.get('player') or {}).get('location') or {}
    if location.get('sector'):
        return location['sector']
    zone = location.get('zone') or ''
    found = re.fullmatch(r'zone\d+_(cluster_\d+_sector\d+_macro)', zone)
    return found.group(1) if found else None


def own_script_file(source):
    """True for an MD file a start's own script lives in (gs_*.xml, the tutorials' and scenarios' scenario_*.xml)."""
    return re.fullmatch(r'[a-z0-9_]+/md/(gs|scenario)_[a-z0-9_]+\.xml', source) is not None


def versions_of(root, source):
    """Every extension's version of one MD file (its base and its DLC diffs), as 'ext/md/file.xml'."""
    name = source.split('/')[-1]
    return ['%s/md/%s' % (ext, name) for ext in EXTENSIONS if (Path(root) / ext / 'md' / name).is_file()]


def start_script(root, catalog, sid):
    """(script, files, keyed) of one start: its own script (the story Catalog.story finds, else a cue of a gs_ or
    scenario_ file keyed on it: module first, then a player.module test), the files of that script, and the other MD
    files with cues keyed on the start."""
    keys = catalog.md.get(sid, ())
    sources = sorted({key['source'] for key in keys})
    story = catalog.story(sid)
    script = '-'
    own = None
    if story:
        script = story['script']
        own = '%s/md/%s' % (story['extension'], story['file'])
    else:
        for how in ('module', 'test'):
            mine = [key for key in keys if key['how'] == how and key.get('script') and own_script_file(key['source'])]
            if mine:
                script = mine[0]['script']
                own = mine[0]['source']
                break
    files = versions_of(root, own) if own else []
    keyed = [source for source in sources if source not in files]
    return script, files, keyed


def tutorial_reasons(record):
    """(saves, why not player 1, why not player 2) of a tutorial start, from its tags and its galaxy."""
    saves = 'nosave' not in record['tags']
    location = (record['player'] or {}).get('location') or {}
    other_galaxy = [reason for reason in record['refused'] if reason.startswith('galaxy ')]
    # 741ae16d2: a start of another galaxy is no longer refused; its record names the galaxy instead
    if not other_galaxy and record.get('galaxy'):
        import native_gate_gamestarts as gamestarts
        if record['galaxy'] != gamestarts.MAIN_GALAXY:
            other_galaxy = [f"galaxy {record['galaxy']} (not the shared main galaxy)"]
    if saves:
        world = other_galaxy[0] if other_galaxy else 'a world of its own'
        why_1 = ("its tags are 'tutorial' only (no 'nosave': X4's no-save rule does not block it), but its world is "
                 "%s: no session base" % world)
    else:
        why_1 = "tags 'tutorial nosave': X4 does not save it, and a session starts from a save of the main galaxy"
    sector = ' (%s)' % location.get('sector') if location.get('sector') and other_galaxy else ''
    why_2 = ('single player only: a tutorial start is a world of its own%s, no start for a player in a shared '
             'session' % sector)
    return saves, why_1, why_2


def start_row(root, catalog, row):
    """The catalogue's row of one playable start."""
    record = catalog.records[row['id']]
    tutorial = row['id'].startswith('tutorial_') or 'tutorial' in row['reasons']
    as2 = 'yes' if not row['per_player'] and row['class'] in ('a', 'c') else (
        ('ship+story' if row.get('story') else 'ship-only') if not row['ship_only'] else 'no')
    script, files, keyed = start_script(root, catalog, row['id'])
    out = {'id': row['id'], 'class': row['class'], 'tutorial': tutorial, 'single_player': tutorial, 'saves': True,
           'as_player1': 'yes' if not row['base'] else 'no', 'why_not_1': row['base'] or '',
           'as_player2': as2, 'why_not_2': row['ship_only'] or row['per_player'] or '' if as2 == 'no' else '',
           'story': (row.get('story') or {}).get('script'), 'script': script, 'files': files, 'keyed': keyed,
           'reasons': row['reasons'], 'ship': ((row.get('player') or {}).get('ship') or {}).get('macro'),
           'sector': start_sector(row), 'money': (row.get('player') or {}).get('money')}
    if tutorial:
        saves, why_1, why_2 = tutorial_reasons(record)
        out.update(saves=saves, as_player1='no', why_not_1=why_1, as_player2='no', why_not_2=why_2)
    return out


def starts(root, catalog=None, excluded=None):
    """[{id, class, tutorial, single_player, saves, as_player1, why_not_1, as_player2, why_not_2, story, script, files,
    keyed, reasons, ship, sector, money}] of every start a person can pick; the others are left out with the
    gamestarts catalogue's reasons."""
    catalog = catalog or start_catalog(root)
    out = []
    for row in catalog.rows():
        if playable(row):
            out.append(start_row(root, catalog, row))
            continue
        _, files, _ = start_script(root, catalog, row['id'])
        leave_out(excluded, 'start:%s' % row['id'], files, '; '.join(row['reasons']) or 'not a main-game start')
    return out


def start_entries(rows):
    """The catalogue's start entries: a start, and its own chain, belong to the player who chose it; a tutorial start
    is single player only (no session can hold it: the sweep's start test does not run it)."""
    out = []
    for row in rows:
        single = row.get('single_player', False)
        why = ('a tutorial start is a world of its own for one person (single player only)' if single else
               'a start, and its own chain, belong to the player who chose it')
        item = entry('start:%s' % row['id'], 'start', row.get('script') or '-', row.get('files', []), 'individual', why,
                     row['id'], as_player1=row['as_player1'], as_player2=row['as_player2'],
                     why_not_1=row.get('why_not_1', ''), why_not_2=row.get('why_not_2', ''), single_player=single,
                     saves=row.get('saves', True), keyed=row.get('keyed', []))
        if single:
            item['test'] = '-'
        out.append(item)
    return out


# ---------------------------------------------------------------- what is left out

def timelines_scenarios(md, excluded):
    """The Timelines scenarios and their hub: worlds and games of their own, not the main game."""
    files = []
    for stem, versions in sorted(md.items()):
        if stem.startswith('scenario_'):
            files += [name for name in file_list(versions) if name.startswith(TIMELINES + '/')]
    if files:
        leave_out(excluded, 'timelines:scenarios', files,
                  'the Timelines scenarios and their hub are worlds and games of their own, not the main game (the '
                  "Timelines DLC's main-game scripts: its plots, placed objects and faction logic, are in)")


def has_start_library(reach, stem):
    """True when a script defines the library Start (a generic mission's way in: md.<GM>.Start)."""
    for _, root in reach.roots(stem):
        for node in root.iter('library'):
            if node.get('name') == 'Start':
                return True
    return False


def dead_libraries(md, reach, found, excluded):
    """Generic mission libraries (GM_*, GMC_*: a script with a library Start) with no catalogue entry that no stock
    script runs on a path a game can reach (their md.<GM>.Start named by nothing, or only from cues play never
    reaches)."""
    listed = {Path(name).stem for item in found for name in item.get('files', [])}
    left = {item['id'] for item in excluded}
    for stem, versions in sorted(md.items()):
        name = script_name(versions)
        if not name or not name.startswith(('GM_', 'GMC_')) or stem in listed or 'script:%s' % name in left:
            continue
        if not has_start_library(reach, stem):
            continue
        if 'gm:%s' % name in left or reach.callers(name + '.Start', skip=stem):
            continue
        leave_out(excluded, 'script:%s' % name, file_list(versions), dead_library_why(reach, name, stem))


def dead_library_why(reach, name, stem):
    """Why nothing runs md.<name>.Start: no script names it, or each place that does is never reached (and why)."""
    reasons = set()
    for other, root, element in reach.qualified.get(name + '.Start', ()):
        if other == stem:
            continue
        reason = reach.why_unreached(other, root, element) or reach.why_never(other, element)
        if reason:
            reasons.add(reason)
    if not reasons:
        return 'nothing runs md.%s.Start on a path a game reaches (no stock script names it)' % name
    return 'nothing runs md.%s.Start on a path a game reaches: %s' % (name, '; '.join(sorted(reasons)))


def debug_missions(md, reach, covered, excluded):
    """Scripts outside the catalogue whose every create_mission is a developer's shortcut (debug helpers)."""
    for stem, versions in sorted(md.items()):
        if stem in covered:
            continue
        sites = []
        for _, root in reach.roots(stem):
            for element in root.iter('create_mission'):
                sites.append(reach.why_unreached(stem, root, element))
        if sites and all(sites):
            leave_out(excluded, 'debug:%s' % stem, file_list(versions),
                      'developer shortcuts only: ' + '; '.join(sorted(set(sites))))


def unlisted(md, reach, found, excluded):
    """MD scripts that make missions on a path a game can reach but are no catalogue source, not run from one and not
    left out: each one is a gap of the catalogue (none in a complete one)."""
    covered = {Path(name).stem for item in found + excluded for name in item.get('files', [])}
    sources = {reach.script_names.get(stem) for stem in covered}
    out = []
    for stem, versions in sorted(md.items()):
        if stem in covered:
            continue
        sites = 0
        for _, root in reach.roots(stem):
            for element in root.iter():
                if element.tag in MISSION_SITES and not reach.why_unreached(stem, root, element):
                    sites += 1
        name = script_name(versions)
        if not sites or (name and sources & set(reach.callers_of_script(name, skip=stem))):
            continue
        out.append({'script': stem, 'files': file_list(versions), 'sites': sites})
    return out


def left_out(root, md, reach, found, excluded):
    """The EXCLUDED table: the checked list, then what the rules found, then the scripts that make only debug missions;
    a row that answers for a dropped catalogue id (RENAMED to nothing) names it under 'was'."""
    out = []
    for eid, (files, why) in LEFT_OUT.items():
        if any((Path(root) / name).is_file() for name in files):
            leave_out(out, eid, files, why)
    timelines_scenarios(md, out)
    out += excluded
    dead_libraries(md, reach, found, out)
    covered = {Path(name).stem for item in found + out for name in item.get('files', [])}
    debug_missions(md, reach, covered, out)
    for item in out:
        dropped = [old for old, new in RENAMED.items() if not new and answers_for(item['id'], old)]
        if dropped:
            item['was'] = dropped
    return out


def answers_for(excluded_id, old_id):
    """True when an EXCLUDED row is the dropped id itself, or the generator of it (gm:GM_X for gm:GM_X:1)."""
    return old_id == excluded_id or old_id.startswith(excluded_id + ':')


def build(root):
    """{missions, excluded, unlisted} of one game data set."""
    md = scripts(root)
    reach = Reach(md)
    excluded = []
    found = (generic(md, reach, excluded) + npc(md, reach, excluded) + guild(md, reach, excluded) + plots(md, reach)
             + hq_missions(md, reach, excluded) + emergent(md, reach) + tutorials(md))
    found += start_entries(starts(root, start_catalog(root), excluded))
    # how each plot, guild mission, emergent source and tutorial begins, is taken and ends (tools/dev/mission_chains.py);
    # an entry that brings its own watch list (an HQ research mission) is not read from its script's root again: the
    # ends read in its script are added to its own fields
    import mission_chains
    own_chains = [item for item in found if 'watch' in item]
    mission_chains.annotate([item for item in found if 'watch' not in item], root)
    mission_chains.annotate_own(own_chains)
    excluded = left_out(root, md, reach, found, excluded)
    return {'missions': found, 'excluded': excluded, 'unlisted': unlisted(md, reach, found, excluded)}


def missions(root):
    return build(root)['missions']


# ---------------------------------------------------------------- output

def show_missions(found, out=print):
    width = max(len(e['id']) for e in found) + 2
    for family in FAMILIES:
        rows = [e for e in found if e['family'] == family]
        if not rows:
            continue
        out('%s (%d)' % (family, len(rows)))
        for e in rows:
            out('  %-*s %-10s test=%-5s %s%s' % (width, e['id'], e['scope'], e['test'], e['part'] + ': ' if e['part'] else '', e['why']))
    counts = Counter((e['family'], e['scope']) for e in found)
    out('%d missions: ' % len(found) + ', '.join('%s %d' % (f, sum(v for (g, _), v in counts.items() if g == f)) for f in FAMILIES)
        + '; ' + ', '.join('%s %d' % (s, sum(v for (_, t), v in counts.items() if t == s)) for s in SCOPES))


def excluded_kind(item):
    return item['id'].split(':', 1)[0]


def show_excluded(excluded, listed=True, out=print):
    """The EXCLUDED rows (the left-out starts grouped by their reason) and their count per kind."""
    if listed:
        out('excluded (%d)' % len(excluded))
        starts_by_why = {}
        for item in excluded:
            if excluded_kind(item) == 'start':
                # grouped by the reason, without the galaxy each scenario has of its own
                why = '; '.join(reason for reason in item['why'].split('; ') if not reason.startswith('galaxy '))
                starts_by_why.setdefault(why, []).append(item['id'].split(':', 1)[1])
                continue
            out('  %s: %s' % (item['id'], item['why']))
        for why, names in starts_by_why.items():
            out('  start (%d) %s: %s' % (len(names), why, ' '.join(names)))
    kinds = Counter(excluded_kind(item) for item in excluded)
    per_kind = ', '.join('%s %d' % (kind, count) for kind, count in sorted(kinds.items()))
    out('%d left out (EXCLUDED): %s' % (len(excluded), per_kind))


def show_unlisted(rows, out=print):
    if not rows:
        out('every MD script that makes missions is a catalogue source, run from one, or left out')
        return
    out('%d MD scripts make missions but are neither catalogued, run from a catalogued script, nor left out: %s'
        % (len(rows), ' '.join(row['script'] for row in rows)))


def show_starts(rows, out=print):
    for r in rows:
        if r['tutorial']:
            continue
        out('%-30s player 1: %-3s player 2: %-10s%s' % (r['id'], r['as_player1'], r['as_player2'],
                                                     '  (%s)' % '; '.join(x for x in (r['why_not_1'] and 'not 1: ' + r['why_not_1'], r['why_not_2'] and 'not 2: ' + r['why_not_2']) if x)
                                                     if r['why_not_1'] or r['why_not_2'] else ''))
    tutorial_rows = [r for r in rows if r['tutorial']]
    unsaved = [r['id'] for r in tutorial_rows if not r['saves']]
    saved = [r['id'] for r in tutorial_rows if r['saves']]
    out('%d starts; %d tutorial starts are single player only (worlds of their own, no session start)'
        % (len(rows) - len(tutorial_rows), len(tutorial_rows)))
    out('  %d that X4 does not save (tag nosave): %s' % (len(unsaved), ' '.join(unsaved)))
    if saved:
        out('  %d without the nosave tag, in a galaxy of their own: %s' % (len(saved), ' '.join(saved)))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('what', nargs='?', choices=('missions', 'starts'), default='missions')
    parser.add_argument('--gamedata', type=Path, help='the unpacked game data (default .local/x4ls/gamedata)')
    parser.add_argument('--family', help='comma separated: ' + ','.join(FAMILIES))
    parser.add_argument('--scope', help='comma separated: ' + ','.join(SCOPES))
    parser.add_argument('--json', type=Path,
                        help='also write it as JSON (missions: {missions, excluded, renamed, unlisted}; starts: the rows)')
    args = parser.parse_args(argv)
    root = gamedata(args.gamedata)
    if args.what == 'starts':
        rows = starts(root)
        show_starts(rows)
        written = rows
    else:
        made = build(root)
        found = made['missions']
        if args.family:
            found = [e for e in found if e['family'] in args.family.split(',')]
        if args.scope:
            found = [e for e in found if e['scope'] in args.scope.split(',')]
        show_missions(found)
        show_excluded(made['excluded'], listed=not (args.family or args.scope))
        show_unlisted(made['unlisted'])
        written = {'missions': found, 'excluded': made['excluded'],
                   'renamed': {old: list(new) for old, new in RENAMED.items()}, 'unlisted': made['unlisted']}
    if args.json:
        args.json.write_text(json.dumps(written, indent=1), encoding='utf-8')
    return 0


if __name__ == '__main__':
    sys.exit(main())
