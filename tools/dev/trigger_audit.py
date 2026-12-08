"""Every mission-script trigger of the stock game that refers to the player, counted, with how a script owned by player
2..N gets it in this build (the trigger audit, 4 Dec 2026).

    python tools/dev/trigger_audit.py inventory [--gamedata DIR] [--json OUT] [--md OUT]
    python tools/dev/trigger_audit.py table --inventory JSON [--live ROWS.json ...] --md OUT

Read from the game data the launcher unpacks (src/lockstep/launcher/gamedata.py: .local/x4ls/gamedata, never in git);
only identifiers (event keywords, script, cue and library names) and counts leave it, never Egosoft's text.

A trigger is anything a cue waits on that names the player, directly or through what it stored:
  player     event_player_<x>: X4 posts the event on the player object; MD takes it only while its source is the
             universe's player (the singleton, slot k's inside slot k's scope).
  object     event_<x> whose source attribute (object=, group=, space=, actor=, scanner=, attacker=, container=, ...)
             names a per-player expression (player.entity, player.ship, player.occupiedship, player.sector, ...):
             the expression is evaluated when the cue starts waiting, so the listener sits on the player of THAT frame.
  stored     the same with a variable the script filled from a per-player expression (set_value, a library param whose
             default is one, a group it filled): the reference is kept, in saves too (the 3 Dec ApproachObject case).
  group      the same with one of md.Setup's four global player groups (native_gate_player_groups: every player's).
  implicit   events that name no player but only a player raises (conversations, briefings, mission aborts, menu
             events, offers, guidance, the autopilot).
  poll       a cue with no event whose checks read a per-player expression or a stored one (checked every frame or
             every checkinterval, in the frame of whoever owns the cue).
  filter     a per-player expression in the checks after an event (read at the event, in the listener's frame).
  handler    a library ref whose library keeps a per-player default (md.LIB_Generic.ApproachObject_Handler ...): the
             step watches whoever was the player when it started.

Ownership of the script decides whose player the expressions are (players/missions/mission_owners.h): an accepted mission, a
generic offer made for a slot, a start's story and a plot copy run in their owner's scope; every other script belongs
to nobody and reads player 1 outside the forwards (players/slots/pilot_death.h 'Scripts nobody owns hear every player').
"""
import argparse
import collections
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import mission_catalog as mc   # noqa: E402  (gamedata(), scripts(), parse_text(), uncommented())

# --- what a player.<property> is ---------------------------------------------------------------------------------
# Per player: the object, where it is, what it controls; inside slot k's scope X4's singleton answers them as P_k's.
PER_PLAYER = ('entity', 'ship', 'occupiedship', 'primaryship', 'controlled', 'container', 'room', 'zone', 'sector',
              'cluster', 'computer', 'target', 'activity', 'spacesuit', 'isinconversation', 'conversationactor',
              'conversation', 'hasactivemission', 'activemissionwaypoint', 'activemissiontype', 'isincontrolposition',
              'platform', 'station', 'isdockuiactive', 'canteleportto', 'copilot', 'timewarp', 'flightassist')
# The player faction's (coop: one; factions mode: x4lan_player<k> inside slot k's mission scope, C3).
PER_FACTION = ('money', 'relation', 'relationto', 'hasrelation', 'haslicence', 'canholdlicence', 'heldlicences',
               'blueprints', 'headquarters', 'hasdiscount', 'influence')
# Each client's own presentation/UI state (never simulation; the menu state is the gate's: presentation/ui/menus/md_presentation.h).
PER_CLIENT = ('input', 'holomap', 'isinfullscreenmenu', 'isscreenshotmode', 'camera', 'isinfullscreencutscene',
              'ismessageunread', 'ismapeditoractive', 'longrange')
PLAYER_PROP = re.compile(r'\bplayer\.([a-z]+)\b')
VARIABLE = re.compile(r'\$([A-Za-z_][A-Za-z0-9_]*)')
PLAYER_EXACT = re.compile(r'^player\.([a-z]+)$')
# What a kept reference can be: a player object (its entity, its ship, its suit, its computer, its room), not a place
# snapshot (player.sector) or another object it pointed at (player.target).
STORED_PROPS = ('entity', 'ship', 'occupiedship', 'primaryship', 'controlled', 'container', 'computer', 'spacesuit', 'room')
VARIABLE_EXACT = re.compile(r'^(?:[A-Za-z_.]*\.)?\$([A-Za-z_][A-Za-z0-9_]*)$')
GLOBAL_GROUP = re.compile(r'global\.\$(Player(?:Container|OccupiedShip|Controlled|Ships)Group)\b')
# Event attributes that pick the source the listener is registered on (evaluated when the cue starts waiting).
SOURCE_ATTRS = ('object', 'group', 'space', 'actor', 'scanner', 'attacker', 'container', 'entity', 'sector', 'previous',
                'target', 'list', 'faction', 'owner')
# Events no attribute ties to the player that only a player raises (the player's own interaction).
IMPLICIT = {
    'event_conversation_started': 'conversation', 'event_conversation_next_section': 'conversation',
    'event_conversation_returned_to_section': 'conversation', 'event_conversation_finished': 'conversation',
    'event_briefing_started': 'briefing', 'event_briefing_cancelled': 'briefing',
    'event_briefing_submission_selected': 'briefing', 'event_briefing_submission_unselected': 'briefing',
    'event_briefing_interact_button_clicked': 'briefing', 'event_mission_aborted': 'mission',
    'event_offer_accepted': 'offer', 'event_guidance_enabled': 'guidance', 'event_guidance_disabled': 'guidance',
    'event_ui_triggered': 'ui', 'event_autopilot_target_set': 'autopilot', 'event_autopilot_deactivated': 'autopilot',
}
# Libraries of md.LIB_Generic (and others) whose params default to a per-player expression: found from the scripts
# (library params with such a default); this list only names the ones the 3 Dec watch (native_gate_plot_copies.py
# library_steps) already looks after in plot copies.
WATCHED_LIBRARIES = ('ApproachObject_Handler', 'ApproachLocation_Handler', 'ReachedSector', 'LeftSector', 'ReachedSameSector')


def category(stem):
    """What kind of script a file is, by its name (mission_catalog's families, coarser)."""
    if stem.startswith('rml_'):
        return 'mission-library'
    if stem.startswith(('gm_', 'gmc_')):
        return 'generic'
    if stem.startswith('gs_'):
        return 'start-story'
    if stem in ('x4ep1_mentor_subscription', 'story_yaki'):
        return 'plot-copied'
    if stem.startswith('story_') or stem in ('terraforming', 'crisis_xenon_khaak_combo', 'yaki_supply', 'plot'):
        return 'plot'
    if stem.startswith('x4ep1_') and ('subscription' in stem or stem.startswith(('x4ep1_war_', 'x4ep1_trade_'))):
        return 'guild'
    if stem.startswith('tutorial_'):
        return 'tutorial'
    if stem.startswith('scenario_') or stem in ('lib_scenario', 'tutorials', 'gs_tutorial'):
        return 'scenario'
    if stem.startswith('lib_'):
        return 'library'
    if stem in ('notifications', 'npc_usecases', 'modes'):
        return 'notices'
    return 'manager'


# Whose frames a category's cues run in (players/missions/mission_owners.h), for the table's 'owner' column.
OWNERSHIP = {
    'mission-library': 'owned',    # under an accepted mission (claim) or a slot's offer (generation)
    'generic': 'owned',            # the same: offers made in the slot's scope are claimed, an accept takes it over
    'guild': 'mixed',              # thread missions owned once accepted; the subscription managers nobody's
    'start-story': 'owned',        # gate.mpp_story / plot copies (a start's story for the player who took the start)
    'plot-copied': 'mixed',        # the stock script nobody's (player 1's); a slot with a copy has its own, owned
    'plot': 'unowned',             # world plots: nobody's; a place tree claims what a slot's place event fired (once)
    'tutorial': 'owned',           # offered by md.Tutorials, owned once accepted
    'scenario': 'out',             # tutorial/Timelines scenarios: worlds of their own, not in a session
    'library': 'caller',           # lib_*: run as the caller's
    'notices': 'notices',          # nobody's; a frame about slot k's ship/player is slot k's (native_gate_notices_per_player)
    'manager': 'unowned',          # nobody's
}


def prop_kind(prop):
    if prop in PER_PLAYER:
        return 'player'
    if prop in PER_FACTION:
        return 'faction'
    if prop in PER_CLIENT:
        return 'client'
    return 'global'


def player_props(text):
    return [m.group(1) for m in PLAYER_PROP.finditer(text or '') if prop_kind(m.group(1)) == 'player']


class Script:
    """One script (all its versions: base file and the DLCs' diffs) with its stored player references."""

    def __init__(self, stem, versions):
        self.stem = stem
        self.category = category(stem)
        self.trees = []
        for ext, path, text, is_diff in versions:
            tree = mc.parse_text(mc.uncommented(text))
            if tree is not None:
                self.trees.append((ext, tree))
        self.stored = self.stored_vars()

    def stored_vars(self):
        """{variable: player property} for variables a script fills with a player object itself (set_value
        exact="player.entity", a library param whose default is one, a group or list it adds one to, a copy of such a
        variable). Derived values (player.entity.sector, player.target.owner) are snapshots of a property, not a kept
        reference to a player object, and are left out. Approximate: by name across the script (MD keeps them per
        namespace); a member variable ($MissionCue.$X) is its last name."""
        out = {}
        changed = True
        while changed:   # a variable filled from a stored one is stored too
            changed = False
            for _, tree in self.trees:
                for el in tree.iter():
                    if not isinstance(el.tag, str):
                        continue
                    name = None
                    if el.tag in ('set_value', 'append_to_list') and el.get('name'):
                        name = el.get('name')
                    elif el.tag == 'param' and el.get('name') and el.get('default') is not None:
                        name = '$' + el.get('name')
                    elif el.tag == 'add_to_group' and el.get('groupname'):
                        name = el.get('groupname')
                    if not name or '$' not in name:
                        continue
                    var = VARIABLE.findall(name)[-1] if VARIABLE.findall(name) else None
                    if not var or var in out:
                        continue
                    for key in ('exact', 'value', 'default', 'object'):
                        value = (el.get(key) or '').strip().lstrip('@')
                        exact = PLAYER_EXACT.match(value)
                        if exact and exact.group(1) in STORED_PROPS:
                            out[var] = exact.group(1)
                            changed = True
                            break
                        copied = VARIABLE_EXACT.match(value)
                        if copied and copied.group(1) in out and copied.group(1) != var:
                            out[var] = out[copied.group(1)]
                            changed = True
                            break
        return out

    def refs_stored(self, text):
        for v in VARIABLE.findall(text or ''):
            if v in self.stored:
                return v, self.stored[v]
        return None


def libraries_with_player_defaults(md):
    """{library name: [param names whose default is per-player]} over every script."""
    out = {}
    for stem, versions in md.items():
        for ext, path, text, is_diff in versions:
            tree = mc.parse_text(mc.uncommented(text))
            if tree is None:
                continue
            for lib in tree.iter('library'):
                params = []
                ps = lib.find('params')
                if ps is None:
                    continue
                for p in ps.findall('param'):
                    if player_props(p.get('default')):
                        params.append(p.get('name'))
                if params:
                    out.setdefault(lib.get('name'), set()).update(params)
    return {k: sorted(v) for k, v in out.items()}


def cue_path(parents, el):
    names = []
    node = el
    while node is not None:
        if isinstance(node.tag, str) and node.tag in ('cue', 'library') and node.get('name'):
            names.append(node.get('name'))
        node = parents.get(node)
    return '.'.join(reversed(names))


def inventory(root):
    md = mc.scripts(root)
    scripts = {stem: Script(stem, versions) for stem, versions in md.items()}
    player_libs = libraries_with_player_defaults(md)
    uses = []   # one dict per use

    def add(kind, family, script, ext, path, **more):
        uses.append(dict(kind=kind, family=family, script=script.stem, category=script.category, ext=ext, cue=path, **more))

    for stem, script in scripts.items():
        for ext, tree in script.trees:
            parents = {c: p for p in tree.iter() for c in p}
            for cond in tree.iter('conditions'):
                events = [e for e in cond.iter() if isinstance(e.tag, str) and e.tag.startswith('event_')]
                checks = [e for e in cond.iter() if isinstance(e.tag, str) and e.tag.startswith('check_')]
                owner = parents.get(cond)
                path = cue_path(parents, cond)
                for ev in events:
                    tag = ev.tag
                    bound = False
                    if tag.startswith('event_player_'):
                        add(tag, 'player', script, ext, path)
                        bound = True
                    for attr, value in ev.attrib.items():
                        if attr == 'comment':
                            continue
                        group = GLOBAL_GROUP.search(value)
                        props = player_props(value)
                        stored = script.refs_stored(value)
                        is_source = attr in SOURCE_ATTRS
                        if group and is_source:
                            add(f'{tag} @{group.group(1)}', 'group', script, ext, path, attr=attr)
                            bound = True
                        elif props and is_source and value.strip().startswith('player.'):
                            add(f'{tag} @player.{props[0]}', 'object', script, ext, path, attr=attr)
                            bound = True
                        elif stored and is_source:
                            add(f'{tag} @stored', 'stored', script, ext, path, attr=attr, var=stored[0], prop=stored[1])
                            bound = True
                        elif props and is_source:   # player.X inside a longer source expression (player.entity.station)
                            add(f'{tag} @player.{props[0]}+', 'object', script, ext, path, attr=attr, expr=value)
                            bound = True
                    if not bound and tag in IMPLICIT:
                        add(tag, 'implicit', script, ext, path, what=IMPLICIT[tag])
                # checks: a poll when the conditions hold no event, a filter after an event
                text = ' '.join(v for c in checks for k, v in c.attrib.items() if k != 'comment')
                family = 'filter' if events else 'poll'
                interval = owner.get('checkinterval') if owner is not None else None
                seen = set()
                for prop in player_props(text):
                    if prop not in seen:
                        seen.add(prop)
                        add(f'{family} player.{prop}', family, script, ext, path, interval=interval)
                stored = script.refs_stored(text)
                if stored:
                    add(f'{family} @stored', family, script, ext, path, var=stored[0], prop=stored[1], interval=interval)
            # library refs with a per-player default kept by the library
            for cue in tree.iter('cue'):
                ref = cue.get('ref')
                if not ref:
                    continue
                name = ref.split('.')[-1]
                if name not in player_libs:
                    continue
                given = {p.get('name'): p.get('value') for p in cue.findall('param')}
                for param in player_libs[name]:
                    value = given.get(param)
                    how = 'default' if value is None else ('player' if player_props(value) and value.strip().startswith('player.')
                                                          else ('stored' if script.refs_stored(value) else 'other'))
                    if how == 'other':
                        continue
                    add(f'handler {name}.{param}', 'handler', script, ext, cue_path(parents, cue) or cue.get('name'),
                        how=how, library=ref, watched=name in WATCHED_LIBRARIES)
    return uses, player_libs, scripts


def summarize(uses):
    kinds = collections.OrderedDict()
    for u in uses:
        k = kinds.setdefault(u['kind'], dict(kind=u['kind'], family=u['family'], uses=0, scripts=collections.Counter(),
                                             categories=collections.Counter(), ownership=collections.Counter()))
        k['uses'] += 1
        k['scripts'][u['script']] += 1
        k['categories'][u['category']] += 1
        k['ownership'][OWNERSHIP[u['category']]] += 1
    rows = []
    for k in kinds.values():
        rows.append(dict(kind=k['kind'], family=k['family'], uses=k['uses'], files=len(k['scripts']),
                         scripts=dict(k['scripts'].most_common()), categories=dict(k['categories'].most_common()),
                         ownership=dict(k['ownership'].most_common())))
    order = {f: i for i, f in enumerate(('player', 'object', 'stored', 'group', 'implicit', 'handler', 'poll', 'filter'))}
    rows.sort(key=lambda r: (order.get(r['family'], 9), -r['uses'], r['kind']))
    return rows


# --- the live audit's listeners (tools/dev/native_gate_ui_replay.xml, between the TRIG_AUDIT markers) ---------------
# One listener cue per binding, each waiting on every kind of that binding at once (check_any), in two trees: 'owned'
# under the fixture mission's accept (a mission of the player who accepted it: its frames run in that player's scope)
# and 'global' (a tree nobody owns, started by the fixture's canonical event: it registers on player 1, as the stock
# managers, story activators and encounter scripts do at the game's start). Every row names the frame's player, so a
# script owned by slot k shows whether its own player's action reached it, and the global tree whose action it heard.
PLAYER_KINDS = (
    'activated_cockpit_view activated_external_target_view activated_external_view activated_floating_view '
    'activated_platform_trigger activated_weapon activated_weapongroup alert assigned_hired_actor attacked_object '
    'blueprint_added bomb_attached bomb_defused boost_charging_started boost_started boost_stopped build_added '
    'build_cancelled build_finished build_finished_components build_plot_changed build_started built_ship built_station '
    'changed_activity changed_target collect_ware_failed collected_ammo collected_ware commission_added crafted_ammo '
    'created_signal_leaks cycled_active_weapon_ammo deactivated_platform_trigger detected_object discount_added '
    'discovered_mission_offer discovered_object ejected ejecting entered_anomaly entered_gate fired_empty_weapon_group '
    'gravidar_factor_changed hacked_object influence_updated interaction killed_object launched_missile licence_added '
    'lost_volatile_wares money_updated opened_crate opened_lockbox out_of_ammo owned_attacked owned_attacked_object '
    'owned_claimed_object owned_collected_resource owned_destroyed owned_dropped_objects owned_killed_object '
    'owned_money_updated paid_build_plot_changed production_cancelled production_finished production_started '
    'recyclable_processed recyclable_processing_started relation_changed repaired_object repaired_signal_leak '
    'research_unlocked ship_hit signal_unlock_failed signal_unlock_finished signal_unlock_impossible '
    'signal_unlock_started started_control stopped_control teleport_successful toggled_cockpit '
    'towed_recyclable_near_furnace trade_completed travelmode_charge_aborted travelmode_charge_started '
    'travelmode_started travelmode_stopped unlocked_platform_trigger warning').split()
ENTITY_KINDS = ('object_changed_sector object_changed_zone object_changed_room object_changed_object object_signalled '
                'object_destroyed inventory_added inventory_removed long_range_scan_sent object_docked object_undocked '
                'object_dock_assigned object_docking_started control_entity_added control_entity_removed scan_started '
                'object_enemy_found object_changed_assignment entity_transport_finished character_animation_finished '
                'speak_finished').split()
# the kinds whose source attribute is not object= (group= for the groups): md.xsd
SOURCE_ATTR = {'scan_started': 'scanner', 'scan_finished': 'scanner', 'scan_aborted': 'scanner', 'attack_started': 'target',
               'entity_transport_finished': 'entity', 'speak_finished': 'actor'}
SHIP_KINDS = ('object_changed_sector object_changed_zone object_docked object_undocked object_docking_started '
              'object_dock_assigned object_attacked object_attacked_object object_killed_object object_launched_satellite '
              'object_launched_missile scan_started scan_finished scan_aborted object_collected_ware object_weaponmode_changed '
              'object_took_area_damage object_destroyed long_range_scan_sent object_signalled object_hull_damaged '
              'object_shield_damaged boost_started attack_started object_incoming_missile').split()
STORED_KINDS = ('object_changed_sector object_changed_zone object_changed_room object_changed_object object_signalled '
                'object_destroyed object_docked').split()
GROUP_KINDS = {
    'PlayerOccupiedShipGroup': 'object_docked object_undocked object_attacked attack_started object_killed_object '
                               'object_incoming_missile object_dock_assigned boost_started object_signalled '
                               'object_docking_denied object_docking_impossible object_hull_damaged object_attacked_object',
    'PlayerContainerGroup': 'object_docked object_undocked object_attacked object_changed_sector object_changed_zone '
                            'object_hull_damaged long_range_scan_sent scan_finished object_attacked_object object_collected_ware',
    'PlayerControlledGroup': 'object_hull_damaged object_undocked object_docked scan_finished object_collected_ware object_attacked',
    'PlayerShipsGroup': 'object_docked object_killed_object object_signalled object_attacked object_destroyed object_undocked',
}
TRIG_BEGIN, TRIG_END = '<!-- TRIG_AUDIT_%s BEGIN (generated by tools/dev/trigger_audit.py, its md command) -->', '<!-- TRIG_AUDIT_%s END -->'
# The poll's readings: what a cue without an event sees of its player every second (old>new on a change).
POLL = (('Sector', 'player.sector'), ('Zone', 'player.zone'), ('Room', 'player.room'), ('Ship', 'player.occupiedship'),
        ('Ctl', 'player.controlled'), ('Act', 'player.activity'), ('Conv', 'player.isinconversation'),
        ('Target', 'player.target'), ('Entity', 'player.entity'))
# The deeds (slot k's ping 100+k, owned tree only): X4's own actions in that player's scope, each raising its event
# the way a stock mission's reward or step does (a synthetic trigger; the event's post is X4's).
DEED_WARE = 'inv_securitydecryptionsystem'
DEED_BLUEPRINTS = ('module_gen_conn_observationdeck_01', 'module_gen_conn_observationdeck_02', 'module_gen_conn_observationdeck_03')
# the coverage part (action_tests.py Triggers --part cover): one research per slot (a new unlock for the player faction
# each time), and the size of the wall of targets in front of a slot's ship
COVER_RESEARCH = ('research_mod_engine_mk1', 'research_mod_weapon_mk1', 'research_mod_shield_mk1', 'research_mod_ship_mk1',
                  'research_module_storage', 'research_module_dock', 'research_module_defence', 'research_module_habitation')
COVER_WALL = 3


def md_listener(tree, name, bind, conditions):
    """One listener cue: a row per event (the first 4 of each kind, then every 25th), counted per kind (and per acting
    player in the global tree)."""
    key = ("'$%s/%s/%%s/%%s'.[event.name, player.entity]" % (tree, bind)) if tree == 'global' else ("'$%s/%s/%%s'.[event.name]" % (tree, bind))
    cond = conditions[0] if len(conditions) == 1 else '<check_any>' + ''.join(conditions) + '</check_any>'
    return (
        f'<cue name="{name}" instantiate="true">\n'
        f' <conditions>{cond}</conditions>\n'
        f' <actions>\n'
        f'  <set_value name="$TrigKey" exact="{key}"/>\n'
        f'  <do_if value="@$TrigCount.{{$TrigKey}}"><set_value name="$TrigCount.{{$TrigKey}}" exact="$TrigCount.{{$TrigKey}} + 1"/></do_if>\n'
        f'  <do_else><set_value name="$TrigCount.{{$TrigKey}}" exact="1"/></do_else>\n'
        f'  <do_if value="$TrigCount.{{$TrigKey}} le 4 or ($TrigCount.{{$TrigKey}} / 25) * 25 == $TrigCount.{{$TrigKey}}">\n'
        f"   <debug_text text=\"'[X4LAN] TRIG_AUDIT tree={tree} bind={bind} event=%s n=%s owner=%s player=%s on=%s p=%s p2=%s sector=%s time=%s'"
        f'.[event.name, $TrigCount.{{$TrigKey}}, $TrigOwner, player.entity, @event.object, @event.param, @event.param2, @player.sector, player.age]"/>\n'
        f'  </do_if>\n'
        f' </actions>\n'
        f'</cue>\n')


def md_tree(tree):
    """The listener cues of one tree (P: the cue name prefix, unique in the script)."""
    P = 'TrigO_' if tree == 'owned' else 'TrigG_'
    out = []
    out.append(md_listener(tree, P + 'Player', 'player', ['<event_player_%s/>' % k for k in PLAYER_KINDS]))
    on = lambda kind, value, attr='object': '<event_%s %s="%s"/>' % (kind, SOURCE_ATTR.get(kind, attr), value)
    out.append(md_listener(tree, P + 'Entity', 'entity', [on(k, 'player.entity') for k in ENTITY_KINDS]))
    out.append(md_listener(tree, P + 'Ship', 'ship', [on(k, 'player.occupiedship') for k in SHIP_KINDS]))
    out.append(md_listener(tree, P + 'Stored', 'stored', [on(k, '$TrigEntity') for k in STORED_KINDS]))
    for group, kinds in GROUP_KINDS.items():
        out.append(md_listener(tree, P + group, 'group:' + group, [on(k, 'global.$' + group, 'group') for k in kinds.split()]))
    conv = ('<event_conversation_started actor="$Client"/>', '<event_conversation_next_section actor="$Client"/>',
            '<event_conversation_finished actor="$Client"/>') if tree == 'owned' else (
            '<event_conversation_started conversation="X4LAN_Talk"/>', '<event_conversation_next_section sectionprefix="x4lan_talk_"/>',
            '<event_conversation_finished/>')
    out.append(md_listener(tree, P + 'Conversation', 'conversation', list(conv)))
    if tree == 'owned':
        out.append(md_listener(tree, P + 'Mission', 'mission', ['<event_briefing_started cue="$Mission"/>', '<event_briefing_cancelled cue="$Mission"/>',
                                                                 '<event_mission_aborted cue="$Mission"/>', '<event_guidance_enabled cue="$Mission"/>',
                                                                 '<event_guidance_disabled cue="$Mission"/>']))
    # who is who: the ping's number is the slot (its owner's player and the frame's player)
    out.append(f'<cue name="{P}Who" instantiate="true">\n'
               f''' <conditions><event_ui_triggered screen="'X4LAN_Audit'" control="'Ping'"/></conditions>\n'''
               f''' <actions><debug_text text="'[X4LAN] TRIG_WHO tree={tree} k=%s owner=%s player=%s sector=%s time=%s'.[event.param3, $TrigOwner, player.entity, @player.sector, player.age]"/></actions>\n'''
               f'</cue>\n')
    # the poll: a cue with no event, every second, reading its player's place and state
    changed = ' or '.join('%s != $Poll%s' % (expr, n) for n, expr in POLL)
    fields = ' '.join('%s=%%s>%%s' % n.lower() for n, _ in POLL)
    values = ', '.join('$Poll%s, %s' % (n, expr) for n, expr in POLL)
    sets = ''.join('  <set_value name="$Poll%s" exact="%s"/>\n' % (n, expr) for n, expr in POLL)
    out.append(f'<cue name="{P}Poll" instantiate="true" checkinterval="1s">\n'
               f' <conditions><check_value value="{changed}"/></conditions>\n'
               f' <actions>\n'
               f"""  <debug_text text="'[X4LAN] TRIG_POLL tree={tree} owner=%s player=%s {fields} time=%s'.[$TrigOwner, player.entity, {values}, player.age]"/>\n"""
               f'{sets}'
               f' </actions>\n'
               f'</cue>\n')
    # the handlers with a per-player default (md.LIB_Generic): the step watches whoever was the player when it started
    out.append(f'<cue name="{P}Left" ref="md.LIB_Generic.LeftSector">\n'
               f' <param name="TargetSector" value="$TrigSector"/>\n'
               f' <param name="SuccessSignalCue" value="{P}LeftDone"/>\n'
               f'</cue>\n'
               f'<cue name="{P}LeftDone">\n'
               f' <conditions><event_cue_signalled/></conditions>\n'
               f''' <actions><debug_text text="'[X4LAN] TRIG_HANDLER tree={tree} lib=LeftSector owner=%s player=%s object=%s left=%s p=%s sector=%s time=%s'.[$TrigOwner, player.entity, @{P}Left.$TargetObject, $TrigSector, @event.param, @player.sector, player.age]"/></actions>\n'''
               f'</cue>\n')
    if tree == 'owned':
        out.append(f'<cue name="{P}Approach" ref="md.LIB_Generic.ApproachObject_Handler">\n'
                   f' <param name="ApproachTarget" value="$TrigShip"/>\n'
                   f' <param name="ApproachDistance" value="5km"/>\n'
                   f' <param name="SuccessSignalCue" value="{P}ApproachDone"/>\n'
                   f'</cue>\n'
                   f'<cue name="{P}ApproachDone">\n'
                   f' <conditions><event_cue_signalled/></conditions>\n'
                   f''' <actions><debug_text text="'[X4LAN] TRIG_HANDLER tree={tree} lib=ApproachObject_Handler owner=%s player=%s object=%s target=%s sector=%s time=%s'.[$TrigOwner, player.entity, @{P}Approach.$ApproachObject, $TrigShip, @player.sector, player.age]"/></actions>\n'''
                   f'</cue>\n')
        wares = ', '.join('ware.' + w for w in DEED_BLUEPRINTS)
        out.append(f'<cue name="{P}Deeds" instantiate="true">\n'
                   f''' <conditions><event_ui_triggered screen="'X4LAN_Audit'" control="'Ping'"/><check_value value="event.param3 ge 100 and event.param3 lt 200"/></conditions>\n'''
                   f' <actions>\n'
                   f'  <set_value name="$TrigK" exact="event.param3 - 100"/>\n'
                   f'''  <debug_text text="'[X4LAN] TRIG_DEEDS step=start k=%s owner=%s player=%s time=%s'.[$TrigK, $TrigOwner, player.entity, player.age]"/>\n'''
                   f'''  <signal_objects object="player.entity" param="'x4lan_trig'"/>\n'''
                   f'  <add_inventory entity="player.entity" ware="ware.{DEED_WARE}" exact="1"/>\n'
                   f'  <remove_inventory entity="player.entity" ware="ware.{DEED_WARE}" exact="1"/>\n'
                   f'  <reward_player money="1Cr"/>\n'
                   f'  <add_faction_relation faction="faction.player" otherfaction="faction.antigone" value="0.001" reason="relationchangereason.missioncompleted"/>\n'
                   f'  <do_if value="$TrigK ge 1 and $TrigK le {len(DEED_BLUEPRINTS)}"><add_blueprints wares="[{wares}].{{$TrigK}}"/></do_if>\n'
                   f'''  <debug_text text="'[X4LAN] TRIG_DEEDS step=done k=%s owner=%s player=%s money=%s time=%s'.[$TrigK, $TrigOwner, player.entity, player.money, player.age]"/>\n'''
                   f' </actions>\n'
                   f'</cue>\n')
    return out


def md_setup(indent):
    """The actions that fill a tree's variables (in the frame that starts it: the accept's, or the fixture's)."""
    rows = [('TrigOwner', 'player.entity'), ('TrigEntity', 'player.entity'), ('TrigShip', 'player.occupiedship'),
            ('TrigSector', 'player.sector'), ('TrigCount', 'table[]')] + [('Poll' + n, expr) for n, expr in POLL]
    return ''.join('%s<set_value name="$%s" exact="%s"/>\n' % (indent, n, expr) for n, expr in rows)


def md_block(tree, indent):
    pad = lambda text: ''.join(indent + line + '\n' for line in text.rstrip('\n').split('\n'))
    research = ', '.join('ware.' + w for w in COVER_RESEARCH)
    if tree == 'owned':
        # only in a fixture with keep: other tests' fixtures (no keep) never start these listeners and handlers
        body = pad('<cue name="TrigOwned" onfail="cancel">\n <conditions><check_value value="$Keep"/></conditions>\n <cues>\n' +
                   ''.join(''.join(' ' * 2 + line + '\n' for line in c.rstrip('\n').split('\n')) for c in md_tree('owned')) +
                   ' </cues>\n</cue>\n')
    else:
        body = pad(
            '<!-- The trigger audit\'s global tree: nobody owns it; it starts at the first fixture with keep (canonical, outside\n'
            '     every scope), so its listeners sit on player 1 as a stock manager\'s or story activator\'s do. -->\n'
            '<cue name="TrigGlobal">\n'
            ''' <conditions><event_ui_triggered screen="'X4LAN_UiMissions'" control="'Fixture'"/><check_value value="@event.param3.$keep == 'keep'"/></conditions>\n'''
            ' <actions>\n' + md_setup('  ') +
            '''  <debug_text text="'[X4LAN] TRIG_GLOBAL_START player=%s sector=%s time=%s'.[player.entity, @player.sector, player.age]"/>\n'''
            ' </actions>\n'
            ' <cues>\n' + ''.join(''.join(' ' * 2 + line + '\n' for line in c.rstrip('\n').split('\n')) for c in md_tree('global')) +
            ' </cues>\n'
            '</cue>\n'
            '<!-- Per fixture: a global approach step on that fixture\'s slot ship with the library\'s default object (player 1). -->\n'
            '<cue name="TrigGlobalApproach" instantiate="true" namespace="this">\n'
            ''' <conditions><event_ui_triggered screen="'X4LAN_UiMissions'" control="'Fixture'"/><check_value value="@event.param3.$keep == 'keep'"/></conditions>\n'''
            ' <actions><set_value name="$Loc" exact="event.param3.$location"/></actions>\n'
            ' <cues>\n'
            '  <cue name="TrigG_Approach" ref="md.LIB_Generic.ApproachObject_Handler">\n'
            '   <param name="ApproachTarget" value="$Loc"/>\n'
            '   <param name="ApproachDistance" value="5km"/>\n'
            '   <param name="SuccessSignalCue" value="TrigG_ApproachDone"/>\n'
            '  </cue>\n'
            '  <cue name="TrigG_ApproachDone">\n'
            '   <conditions><event_cue_signalled/></conditions>\n'
            '''   <actions><debug_text text="'[X4LAN] TRIG_HANDLER tree=global lib=ApproachObject_Handler owner=none player=%s object=%s target=%s sector=%s time=%s'.[player.entity, @TrigG_Approach.$ApproachObject, $Loc, @player.sector, player.age]"/></actions>\n'''
            '  </cue>\n'
            ' </cues>\n'
            '</cue>\n'
            '<!-- The coverage part (action_tests.py Triggers, part cover), each in the frame of the ping (its player\'s scope):\n'
            '     ping 400 + k: a research for the player faction (one per slot) and a wall of ownerless scouts without shields\n'
            '     at 1 % hull 75 m ahead of the player\'s ship, for its guns; ping 500 + k: a data leak of the nearest station\n'
            '     where the ship is, and the ship 40 m back from it, facing it, for the scan mode. -->\n'
            '<cue name="TrigC_Kill" instantiate="true" namespace="this">\n'
            ''' <conditions><event_ui_triggered screen="'X4LAN_Audit'" control="'Ping'"/><check_value value="event.param3 ge 400 and event.param3 lt 500"/></conditions>\n'''
            ' <actions>\n'
            '  <set_value name="$K" exact="event.param3 - 400"/>\n'
            '  <set_value name="$Ship" exact="player.occupiedship"/>\n'
            f'  <do_if value="$K ge 1 and $K le {len(COVER_RESEARCH)}"><add_research ware="[{research}].{{$K}}"/></do_if>\n'
            '  <set_value name="$Made" exact="0"/>\n'
            '  <do_if value="@$Ship.exists">\n'
            f'   <do_all exact="{COVER_WALL}" counter="$I">\n'
            f'    <do_all exact="{COVER_WALL}" counter="$J">\n'
            '     <transform_position name="$At" refposition="$Ship.position" refrotation="$Ship.rotation">\n'
            f'      <position x="($I - {(COVER_WALL + 1) // 2}) * 25m" y="($J - {(COVER_WALL + 1) // 2}) * 25m" z="75m"/>\n'
            '     </transform_position>\n'
            '     <create_ship name="$One" macro="macro.ship_arg_s_scout_01_a_macro" zone="$Ship.zone">\n'
            '      <owner exact="faction.ownerless"/>\n'
            '      <position value="$At"/>\n'
            '     </create_ship>\n'
            '     <do_if value="$One">\n'
            '      <set_object_shield object="$One" exact="0"/>\n'
            '      <set_object_hull object="$One" exact="1"/>\n'
            '      <set_value name="$Made" operation="add"/>\n'
            '     </do_if>\n'
            '    </do_all>\n'
            '   </do_all>\n'
            '  </do_if>\n'
            '''  <debug_text text="'[X4LAN] TRIG_COVER step=kill k=%s player=%s ship=%s made=%s sector=%s time=%s'.[$K, player.entity, @$Ship, $Made, @player.sector, player.age]"/>\n'''
            ' </actions>\n'
            '</cue>\n'
            '<cue name="TrigC_Leak" instantiate="true" namespace="this">\n'
            ''' <conditions><event_ui_triggered screen="'X4LAN_Audit'" control="'Ping'"/><check_value value="event.param3 ge 500 and event.param3 lt 600"/></conditions>\n'''
            ' <actions>\n'
            '  <set_value name="$K" exact="event.param3 - 500"/>\n'
            '  <set_value name="$Ship" exact="player.occupiedship"/>\n'
            '  <set_value name="$Station" exact="null"/>\n'
            '  <set_value name="$Leak" exact="null"/>\n'
            '  <do_if value="@$Ship.exists">\n'
            '   <find_station name="$Stations" space="$Ship.sector" multiple="true"/>\n'
            '   <do_all exact="$Stations.count" counter="$i">\n'
            '    <do_if value="not $Station or $Stations.{$i}.distanceto.{$Ship} lt $Station.distanceto.{$Ship}">\n'
            '     <set_value name="$Station" exact="$Stations.{$i}"/>\n'
            '    </do_if>\n'
            '   </do_all>\n'
            '  </do_if>\n'
            '  <do_if value="$Station and $Station.distanceto.{$Ship} lt 20km">\n'
            '   <create_position name="$There" space="$Station" object="$Ship"/>\n'
            '   <create_signal_leak name="$Leak" macro="macro.dataleak_s_standard_01_macro" type="signalleaktype.data" object="$Station">\n'
            '    <position value="$There"/>\n'
            '   </create_signal_leak>\n'
            '   <transform_position name="$Back" refposition="$Ship.position" refrotation="$Ship.rotation">\n'
            '    <position z="-40m"/>\n'
            '   </transform_position>\n'
            '   <warp object="$Ship" zone="$Ship.zone">\n'
            '    <position value="$Back"/>\n'
            '    <rotation value="$Ship.rotation"/>\n'
            '   </warp>\n'
            '  </do_if>\n'
            '''  <debug_text text="'[X4LAN] TRIG_COVER step=leak k=%s player=%s ship=%s station=%s leak=%s distance=%s sector=%s time=%s'.[$K, player.entity, @$Ship, $Station, $Leak, @$Leak.distanceto.{$Ship}, @player.sector, player.age]"/>\n'''
            ' </actions>\n'
            '</cue>\n'
            '<!-- (c) chains: slot k\'s ping (300 + k) starts an instance in this script nobody owns; its later steps, a LIB_Generic\n'
            '     approach step with the library\'s default object and a poll of player.*, bind the player of the ping\'s frame\n'
            '     (the starter): slot k\'s with native_gate_shared_chains, player 1 without it. The step stays after it succeeds\n'
            '     (the poll reads its object; with the chains its object is its own target, so it succeeds at once). -->\n'
            '<cue name="TrigG_Chain" instantiate="true" namespace="this">\n'
            ''' <conditions><event_ui_triggered screen="'X4LAN_Audit'" control="'Ping'"/><check_value value="event.param3 ge 300 and event.param3 lt 400"/></conditions>\n'''
            ' <actions>\n'
            '  <set_value name="$K" exact="event.param3 - 300"/>\n'
            '  <set_value name="$Starter" exact="player.entity"/>\n'
            '''  <debug_text text="'[X4LAN] TRIG_CHAIN step=start k=%s starter=%s sector=%s time=%s'.[$K, $Starter, @player.sector, player.age]"/>\n'''
            ' </actions>\n'
            ' <cues>\n'
            '  <cue name="TrigG_ChainApproach" ref="md.LIB_Generic.ApproachObject_Handler">\n'
            '   <param name="ApproachTarget" value="$Starter"/>\n'
            '   <param name="ApproachDistance" value="5km"/>\n'
            '   <param name="SuccessSignalCue" value="TrigG_ChainDone"/>\n'
            '   <param name="CancelOnSuccess" value="false"/>\n'
            '  </cue>\n'
            '  <cue name="TrigG_ChainDone">\n'
            '   <conditions><event_cue_signalled/></conditions>\n'
            '  </cue>\n'
            '  <cue name="TrigG_ChainPoll" checkinterval="1s">\n'
            '   <conditions><check_value value="@TrigG_ChainApproach.$ApproachObject"/></conditions>\n'
            '''   <actions><debug_text text="'[X4LAN] TRIG_CHAIN step=poll k=%s starter=%s object=%s player=%s sector=%s time=%s'.[$K, $Starter, @TrigG_ChainApproach.$ApproachObject, player.entity, @player.sector, player.age]"/></actions>\n'''
            '  </cue>\n'
            ' </cues>\n'
            '</cue>\n')
    return body


def md_write(path):
    """Writes both generated blocks into the script between their markers; the owned tree's variables are set in the
    accept's actions between the TRIG_AUDIT_SETUP markers."""
    text = path.read_text(encoding='utf-8')
    for tree, tag in (('owned', 'OWNED'), ('global', 'GLOBAL'), ('setup', 'SETUP')):
        begin, end = TRIG_BEGIN % tag, TRIG_END % tag
        a, b = text.index(begin), text.index(end)
        line_start = text.rindex('\n', 0, a) + 1
        indent = text[line_start:a]
        block = md_setup(indent) if tree == 'setup' else md_block(tree, indent)
        text = text[:a + len(begin)] + '\n' + block + indent + text[b:]
    path.write_text(text, encoding='utf-8')


# --- how a script owned by slot k gets each kind (read from src/native/engine and tools/dev, 4 Dec) -------------------
# Mechanism groups: one fix per group covers every kind (and every mission) in it.
GROUPS = {
    'S': ('scoped call', "X4's own code that posts the event runs inside slot k's scope (a replayed UI/flight call, an MD "
                         "action of a frame slot k owns): X4 posts it on P_k itself"),
    'G': ('gate post', 'the gate posts or re-dispatches the event on P_k inside scope k (pvehk_event_now/raw, the did '
                       'table, the place sites, patk, ptrv, scan posts, research per faction, conversation slots)'),
    'O': ('real object', 'the source is a real object (a ship, a group of every player\'s objects, an actor): X4 posts on '
                         'it whoever acts; the binding decides whose (bound in the owner\'s frame: its own)'),
    'P': ("X4 asks 'the universe's player'", "X4's code decides 'did the player do it' outside any scope (the ship's "
                                              "control entity, X4's player only), or runs only for X4's player: P_k never gets it"),
    'F': ('faction notice on player 1', 'a company/faction-level notice X4 posts on the universe\'s player of a frame '
                                        'that has no slot scope (build, trade, owned assets): player 1\'s listeners only'),
    'U': ('client UI / presentation', 'raised by one client\'s UI or view (interaction, view events): by design local or refused'),
    'B': ('stored binding', 'a reference or default taken when the step starts (handler default, stored variable, '
                            'poll, filter): correct when the step starts in the owner\'s frame, player 1 forever otherwise'),
    '?': ('none found', 'no mechanism in our source; whether X4 posts it on P_k is not known'),
}
# kind -> (group, note). Kinds not named here take their family's default (KIND_DEFAULT).
MECHANISM = {
    'event_player_changed_activity': ('S', 'activity setter in scope (ui_replay travel/scan/seta) + uirep_activity_tell'),
    'event_player_travelmode_started': ('G', 'ptrv: travel routines in scope, posts forwarded (players/slots/pilot_travel.h)'),
    'event_player_travelmode_stopped': ('G', 'ptrv'),
    'event_player_travelmode_charge_started': ('G', 'ptrv'),
    'event_player_travelmode_charge_aborted': ('G', 'ptrv'),
    'event_player_boost_started': ('S', "X4's deferred post on the control entity; due delivery opens scope k (pvehk_deliver_enter)"),
    'event_player_boost_stopped': ('S', 'as boost_started'),
    'event_player_boost_charging_started': ('S', 'as boost_started (not proven)'),
    'event_player_changed_target': ('S', 'target family in scope; deferred post delivered in scope k + forward'),
    'event_player_started_control': ('G', 'pvehk_event_now ControlStarted at the gate\'s seat changes'),
    'event_player_stopped_control': ('G', 'pvehk_event_now ControlStopped'),
    'event_player_teleport_successful': ('G', 'pvehk_event_now TeleportSuccessful'),
    'event_player_killed_object': ('G', 'did table: kill notice 0x3e5563'),
    'event_player_repaired_signal_leak': ('G', 'did table: leak repaired 0x651249'),
    'event_player_collected_ammo': ('G', 'did table: ammo 0x3cd1b0'),
    'event_player_bomb_defused': ('G', 'did table: 0x8468e1'),
    'event_player_repaired_object': ('G', 'did table: destructible repaired (ctor 0x518158)'),
    'event_player_signal_unlock_finished': ('G', 'scan routine 0x71cf10 in scope + its posts forwarded'),
    'event_player_signal_unlock_started': ('G', 'scan routine in scope + forwarded'),
    'event_player_signal_unlock_impossible': ('G', 'scan routine in scope + forwarded'),
    'event_player_signal_unlock_failed': ('G', 'scan routine in scope; this post (0x71d90d) is NOT forwarded to shared scripts'),
    'event_player_attacked_object': ('G', 'patk_post on P_k (players/slots/pilot_attack.h)'),
    'event_player_owned_attacked_object': ('G', 'patk_owner_post: P_k when the attacker is slot k\'s ship; coop fleet ships: P_1'),
    'event_player_owned_attacked': ('F', 'owned victim notice: "Not ported" (players/slots/pilot_attack.h)'),
    'event_player_hacked_object': ('S', 'compslot hack in scope k (presentation/ui/menus/ui_compslot.h)'),
    'event_player_interaction': ('U', 'raised by the UI (RaisePlayerInteractionEvent) in the probe frame: P_1'),
    'event_player_activated_weapon': ('P', "ship's control entity asked outside scopes (0x44d680); also only at a seat takeover"),
    'event_player_activated_weapongroup': ('P', 'weapons path; event itself not handled'),
    'event_player_cycled_active_weapon_ammo': ('P', 'weapons path; event itself not handled'),
    'event_player_fired_empty_weapon_group': ('P', 'guns fire through leased controllers for every slot'),
    'event_player_out_of_ammo': ('P', 'as fired_empty_weapon_group'),
    'event_player_launched_missile': ('P', 'missiles through an AI shoot controller for every slot'),
    'event_player_ship_hit': ('P', 'control entity asked outside scopes'),
    'event_player_collected_ware': ('P', '"collect" is one of the control-entity paths'),
    'event_player_collect_ware_failed': ('P', 'as collected_ware'),
    'event_player_opened_crate': ('P', 'crate actions refused for every slot (compslot verdicts)'),
    'event_player_opened_lockbox': ('P', 'as opened_crate'),
    'event_player_ejected': ('P', "X4's eject 0x70efd0 runs only for X4's player; slots 2+ get an MD suit"),
    'event_player_ejecting': ('P', 'as ejected'),
    'event_player_entered_gate': ('P', "posted on X4's player when aboard (players/slots/pilot_transit.h: slot 1 only)"),
    'event_player_bomb_attached': ('F', "posted when the bomb's owner is the player faction: the universe's player"),
    'event_player_relation_changed': ('S', 'faction relation change; posted on the universe\'s player of the frame that changed it'),
    'event_player_money_updated': ('S', 'company money; the frame\'s player'),
    'event_player_blueprint_added': ('S', 'the frame\'s player'),
    'event_player_licence_added': ('S', 'the frame\'s player (licence bought by inventory kind 4 in scope)'),
    'event_player_discount_added': ('S', 'the frame\'s player'),
    'event_player_commission_added': ('S', 'the frame\'s player'),
    'event_player_influence_updated': ('S', 'the frame\'s player'),
    'event_player_production_started': ('G', 'research per faction: on P_k for its faction\'s research'),
    'event_player_production_finished': ('G', 'research per faction'),
    'event_player_production_cancelled': ('G', 'research per faction'),
    'event_player_research_unlocked': ('G', 'research per faction'),
    'event_player_crafted_ammo': ('S', 'inventory craft (kind 1) in scope'),
    'event_player_assigned_hired_actor': ('S', 'the conversation owner\'s hire click in scope k'),
    'event_player_discovered_object': ('S', 'scan finish 0x735550 in scope (scm); other discoveries unknown'),
    'event_player_detected_object': ('?', ''),
    'event_player_discovered_mission_offer': ('?', ''),
    'event_player_build_started': ('F', 'build batches run canonical in the probe frame (no slot scope)'),
    'event_player_build_finished': ('F', 'as build_started'),
    'event_player_build_finished_components': ('F', 'as build_started'),
    'event_player_build_added': ('F', 'as build_started'),
    'event_player_build_cancelled': ('F', 'as build_started'),
    'event_player_build_plot_changed': ('F', 'as build_started'),
    'event_player_paid_build_plot_changed': ('F', 'as build_started'),
    'event_player_built_station': ('F', 'as build_started'),
    'event_player_built_ship': ('F', 'wharf build of a player ship: no slot scope'),
    'event_player_trade_completed': ('F', 'trade family: faction scope, no slot scope'),
    'event_player_owned_killed_object': ('F', 'owned assets: P_1'),
    'event_player_owned_destroyed': ('F', 'owned assets: P_1'),
    'event_player_owned_collected_resource': ('F', 'owned assets: P_1'),
    'event_player_owned_dropped_objects': ('F', 'owned assets: P_1'),
    'event_player_owned_money_updated': ('F', 'owned assets: P_1'),
    'event_player_owned_claimed_object': ('F', 'claim_ship: only its faction is redirected'),
    'event_player_activated_cockpit_view': ('U', 'view events dropped in sessions (determinism/attention/view_events.h)'),
    'event_player_activated_external_view': ('U', 'view events dropped in sessions'),
    'event_player_activated_external_target_view': ('U', 'view events dropped in sessions'),
    'event_player_activated_floating_view': ('U', 'view events dropped in sessions'),
    'event_player_toggled_cockpit': ('U', 'view'),
    'event_player_alert': ('P', 'enemy alert is player 1\'s (docs/PLAYTEST.md)'),
    'event_player_warning': ('P', 'as alert'),
    'event_object_changed_sector @player.entity': ('G', 'pvehk_place: 8 place sites, posted for P_k'),
    'event_object_changed_zone @player.entity': ('G', 'pvehk_place'),
    'event_object_changed_room @player.entity': ('G', 'pvehk_event_raw ChangedRoom (deferred on P_k)'),
    'event_object_changed_object @player.entity': ('G', 'pvehk_event_raw ChangedObject'),
    'event_object_signalled @player.entity': ('S', 'MD/Lua signals in scope reach P_k; X4\'s startactivity/stopactivity/activitycharged signals are not sent for slots 2+'),
    'event_object_destroyed @player.entity': ('P', 'P_k is in no child list: a slot\'s death never kills P_k'),
    'event_inventory_added @player.entity': ('S', 'P_k has its own inventory, changed in scope'),
    'event_inventory_removed @player.entity': ('S', 'as inventory_added'),
    'event_long_range_scan_sent @player.entity': ('S', 'scl: the send runs in scope'),
    'event_scan_started @player.entity': ('S', 'scm'),
    'event_speak_finished @player.computer': ('G', 'speak timer by game time; the computer of the frame\'s player'),
}
KIND_DEFAULT = {'object': ('O', 'a real object bound in the frame that started the step'),
                'stored': ('B', 'stored when the step started'), 'group': ('O', "md.Setup's groups hold every player's objects"),
                'handler': ('B', 'library default player.entity taken when the step starts'),
                'poll': ('B', 'read in the frame of the cue\'s owner'), 'filter': ('B', 'read in the listener\'s frame'),
                'player': ('?', ''), 'implicit': ('S', 'raised by the acting player\'s UI or conversation in its scope')}


def mechanism(kind, family):
    if kind in MECHANISM:
        return MECHANISM[kind]
    if family == 'object' and kind.endswith(('@player.ship', '@player.occupiedship', '@player.controlled', '@player.primaryship')):
        return ('O', 'the ship object, bound in the frame that started the step')
    if family == 'implicit' and kind.startswith('event_conversation'):
        return ('G', 'conversation slots: the 4 conversation events in the owner\'s scope, one conversation at a time')
    return KIND_DEFAULT.get(family, ('?', ''))


def live_key(kind, family):
    """The live audit's 'bind event' for an inventory kind (None: no listener for it)."""
    event, _, source = kind.partition(' @')
    if family == 'player':
        return 'player ' + kind
    if family == 'object':
        bind = {'player.entity': 'entity', 'player.ship': 'ship', 'player.occupiedship': 'ship', 'player.controlled': 'ship'}.get(source)
        return bind and '%s %s' % (bind, event)
    if family == 'stored':
        return ('conversation ' if event.startswith('event_conversation') else 'stored ') + event
    if family == 'group':
        return 'group:%s %s' % (source, event)
    if family == 'implicit':
        if event.startswith('event_conversation'):
            return 'conversation ' + event
        if event.startswith(('event_briefing', 'event_mission_aborted', 'event_guidance')):
            return 'mission ' + event
    return None


def verdict(by, players, tree):
    got = {int(s) for s in by if str(s).isdigit()}
    others = [k for k in players if k > 1]
    if not got:
        return 'not reached'
    if 1 in got and all(k in got for k in others):
        return 'works' if tree == 'owned' else 'any player'
    if 1 in got:
        return ('BROKEN p%s' if tree == 'owned' else 'p1 only (not p%s)') % ','.join(str(k) for k in others if k not in got)
    return 'p%s only' % ','.join(str(k) for k in sorted(got))


def poll_changes(rows, owner_of):
    """From TRIG_POLL rows: per tree, per slot, the properties seen to change (old != new) in rows whose frame player is
    the slot's own (owned tree: the owner)."""
    out = {}
    for tree, by in rows.items():
        for s, lines in by.items():
            for line in lines:
                fields = dict(re.findall(r'(\w+)=(\S+)', line))
                for name, value in fields.items():
                    if '>' in value:
                        old, _, new = value.partition('>')
                        if old != new:
                            out.setdefault(tree, {}).setdefault(name, set()).add(s)
    return {t: {n: sorted(v) for n, v in by.items()} for t, by in out.items()}


def table(inv, lives):
    """The audit table (markdown): every kind, its uses, which scripts use it, what the live run(s) saw for player 1 and
    players 2..N in a mission they own and in a script nobody owns, the mechanism and the status."""
    heard = {'owned': collections.defaultdict(dict), 'global': collections.defaultdict(dict)}
    players, handlers, polls, caveats = set(), [], {}, {}   # caveats: live key -> [owned status, unowned status or None, note]
    for live in lives:
        players |= set(live.get('players') or [])
        for tree in heard:
            for key, by in live.get('heard', {}).get(tree, {}).items():
                for s, n in by.items():
                    heard[tree][key][s] = max(heard[tree][key].get(s, 0), n)
        handlers += live.get('handlers', [])
        caveats.update(live.get('caveats', {}))
        for tree, by in live.get('polls', {}).items():
            for s, rows in by.items():
                polls.setdefault(tree, {}).setdefault(s, []).extend(rows)
    players = sorted(players) or [1, 2]
    changes = poll_changes(polls, None)
    lines, records = [], []
    totals = collections.Counter()
    for r in inv['kinds']:
        kind, family = r['kind'], r['family']
        inscope = sum(v for k, v in r['ownership'].items() if k != 'out')
        group, note = mechanism(kind, family)
        key = live_key(kind, family)
        cells = []   # per tree, per player: how often that player's own action reached the listener ('-' never, n/a none)
        status = []
        for tree in ('owned', 'global'):
            by = heard[tree].get(key, {}) if key else {}
            cells += [str(by.get(str(k), '-')) if key else 'n/a' for k in players]
            status.append(verdict(by, players, tree) if key else 'no listener')
        if family == 'poll':
            prop = kind.split('.', 1)[-1] if kind.startswith('poll player.') else None
            name = {'sector': 'sector', 'zone': 'zone', 'room': 'room', 'occupiedship': 'ship', 'ship': 'ship', 'controlled': 'controlled',
                    'activity': 'activity', 'isinconversation': 'conv', 'target': 'target', 'entity': 'entity'}.get(prop)
            for i, tree in enumerate(('owned', 'global')):
                seen = changes.get(tree, {}).get(name) if name else None
                for j, k in enumerate(players):
                    cells[i * len(players) + j] = ('changed' if seen and str(k) in seen else '-') if name else 'n/a'
                status[i] = ('works' if tree == 'owned' else 'any player') if seen and all(str(k) in seen for k in players) else (
                    ('p%s only' % ','.join(seen)) if seen else ('not reached' if name else 'no listener'))
        key = key if key in caveats else kind
        if key in caveats:   # read from the rows by hand: the test's action did not happen for a player, or more
            o, g, why = caveats[key]
            status = [o or status[0], g or status[1]]
            note = note + ' -- RUN: ' + why
        top = ', '.join('%s %d' % (s, n) for s, n in list(r['scripts'].items())[:5]) + (' ...' if len(r['scripts']) > 5 else '')
        totals[(family, status[0].split(' ')[0])] += 1
        records.append(dict(kind=kind, family=family, uses=r['uses'], inscope=inscope, group=group, owned=status[0], shared=status[1]))
        lines.append('| %s | %s | %d (%d) | %d | %s | %s | %s %s | %s / %s |' % (
            kind.replace('|', '/'), family, r['uses'], inscope, r['files'], top, ' | '.join(cells), group, note.replace('|', '/'),
            status[0], status[1]))
    cols = ['owned p%d' % k for k in players] + ['unowned p%d' % k for k in players]
    head = ('| kind | family | uses (not tutorial/scenario) | files | scripts (uses) | %s | mechanism | status owned / unowned |\n|%s'
            % (' | '.join(cols), '---|' * (7 + len(cols))))
    return head + '\n' + '\n'.join(lines), totals, handlers, records


def blocked(inv, records):
    """Per mechanism group, the kinds a mission of players 2..N does not get (proven by the live run: BROKEN; or by
    the mechanism alone where the run did not reach them: P, F, U and ?), and the scripts outside the tutorials and
    scenarios that use them (uses per script)."""
    out = collections.OrderedDict()
    bad = {}
    for r in records:
        proven = r['owned'].startswith('BROKEN')
        expected = r['owned'] in ('not reached', 'no listener') and r['group'] in ('P', 'F', 'U', '?')
        if proven or expected:
            bad[r['kind']] = (r['group'], 'live' if proven else 'mechanism')
    for u in inv['uses']:
        hit = bad.get(u['kind'])
        if not hit or OWNERSHIP.get(u['category']) == 'out':
            continue
        g = out.setdefault(hit[0], {'kinds': {}, 'scripts': collections.Counter()})
        g['kinds'][u['kind']] = hit[1]
        g['scripts'][u['script']] += 1
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    sub = ap.add_subparsers(dest='cmd', required=True)
    inv = sub.add_parser('inventory')
    inv.add_argument('--gamedata')
    inv.add_argument('--json')
    md = sub.add_parser('md', help="write the live audit's listener cues into tools/dev/native_gate_ui_replay.xml")
    md.add_argument('--write', action='store_true')
    tab = sub.add_parser('table', help='the audit table from the inventory and the live runs (action test triggers)')
    tab.add_argument('--inventory', required=True)
    tab.add_argument('--live', action='append', default=[])
    tab.add_argument('--out')
    tab.add_argument('--json', help='the per-kind records')
    args = ap.parse_args(argv)
    if args.cmd == 'table':
        inv = json.loads(Path(args.inventory).read_text(encoding='utf-8'))
        lives = [json.loads(Path(p).read_text(encoding='utf-8')) for p in args.live]
        text, totals, handlers, records = table(inv, lives)
        groups = '\n'.join('- **%s %s**: %s' % (g, name, text_) for g, (name, text_) in GROUPS.items())
        blocks = ['- **%s %s**: kinds %s; scripts %s' % (
            g, GROUPS[g][0], ', '.join('%s (%s)' % (k, how) for k, how in sorted(b['kinds'].items())),
            ', '.join('%s %d' % x for x in b['scripts'].most_common())) for g, b in blocked(inv, records).items()]
        body = (text + '\n\nMechanism groups:\n' + groups + '\n\nWhat players 2..N do not get, by mechanism, and the scripts '
                'that use it:\n' + '\n'.join(blocks) + '\n\nHandler rows:\n' + '\n'.join('- `%s`' % h for h in handlers) + '\n')
        if args.json:
            Path(args.json).write_text(json.dumps(records, indent=1), encoding='utf-8')
        if args.out:
            Path(args.out).write_text(body, encoding='utf-8')
        print('\n'.join('%s %s: %d' % (f, s, n) for (f, s), n in sorted(totals.items())))
        return 0
    if args.cmd == 'md':
        target = Path(__file__).resolve().parent / 'native_gate_ui_replay.xml'
        if args.write:
            md_write(target)
            print('written: %s' % target)
        else:
            print(md_block('owned', '      ') + md_block('global', '  '))
        return 0
    if args.cmd == 'inventory':
        root = mc.gamedata(args.gamedata)
        uses, libs, scripts = inventory(root)
        rows = summarize(uses)
        out = dict(gamedata=str(root), scripts=len(scripts), files=sum(len(s.trees) for s in scripts.values()),
                   player_libraries=libs, kinds=rows, uses=uses)
        if args.json:
            Path(args.json).write_text(json.dumps(out, indent=1), encoding='utf-8')
        fam = collections.Counter()
        famk = collections.Counter()
        for r in rows:
            fam[r['family']] += r['uses']
            famk[r['family']] += 1
        print(f"{out['files']} files, {out['scripts']} scripts, {len(rows)} trigger kinds, {len(uses)} uses")
        for f, n in fam.items():
            print(f'  {f:9s} {famk[f]:4d} kinds {n:6d} uses')
    return 0


if __name__ == '__main__':
    sys.exit(main())
