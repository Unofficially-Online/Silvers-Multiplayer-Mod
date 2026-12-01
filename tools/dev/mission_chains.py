"""The missions that are not generic missions: plots, guild chains, emergent missions, in-game tutorials. How each begins,
how a player takes it, how it ends, and the rows of a session that say where each one is.

    python tools/dev/mission_chains.py describe [--gamedata DIR] [--family plot,tutorial] [--id plot:story_boron]
    python tools/dev/mission_chains.py md --out FILE [--family ...]     (the watch MD a chains session carries)

Read from the game data the launcher unpacks (.local/x4ls/gamedata, never in git); only the scripts' and cues' names are
used, and the watch MD is made from them at the time of a run, on the PC that runs it (nothing of the game's goes into
the repository).

What the scripts show (23 Nov 2026, X4 9.00 with the DLCs):
  - Every plot's root cue runs from the start of a game (md.Setup.Start, the universe generated, a DLC's prelude setup or
    the mentor's research): in a session's save the plots are already there, waiting. A plot begins for a player at its
    first chapter, which its activation cues signal when the world is ready for it (the player's sector, another plot's
    state, the headquarters). Eight plots begin with a mission offer of type plot from a named actor; the player takes it
    as every offer is taken (the actor's 'accept' signal from the offer menus). Others begin with a talk (a menu section
    of a person, e.g. the Paranid plot at the headquarters) or need nothing from the player (preludes, epilogues, research
    unlocks, encounters).
  - A guild chain begins with the guild's introduction: a contact is placed at a station, the player docks there and the
    contact offers the subscription in a talk; the guild's thread offers are then made by that contact (md.MC_Management
    Thread_Manager), each thread a sequence of generic missions (its submissions).
  - A tutorial begins with an offer of type tutorial from the player's computer.
  - Emergent missions come from events (a signal leak found, a boarding started, a promotion, the diplomacy menu).
  - The HQ plot (X4Ep1_Mentor_Subscriptions) is read from its root Start; its Phase_ cues are its chapters (Boso's
    signal leak, the Boron encounter, the Terran handover ... the research phase). Each of its research missions
    (plot:x4ep1_mentor_subscription:<cue>) brings its own root, watch list, begins and take from the catalogue, read
    from the mission's own cue; annotate_own adds its ends (mission_chain_ends.py).

How each ends (the 'how it ends' field, how_it_ends; tools/dev/mission_chain_ends.py has the plots' and emergent
sources' ends as read in the scripts):
  - a tutorial: after its last step the script removes its mission as 'tutorialcompleted' and signals Cleanup, which
    resets the offer (X4 records nothing else: the help menu's tick is for the tutorial starts only). Every end, an abort
    too, signals Cleanup; the watch hears Cleanup and reads the tutorial's step counter, which is past the last step only
    after a completion.
  - a guild thread: md.MC_Management's Thread_Manager_Cleanup reports to its guild script's Cleanup_Thread ($failed,
    $interrupted, $completedmissions, $failedmissions); completed when it was the player's thread and no submission
    failed (the thread's reward). Each submission is a generic mission whose MT_REAL row (md.GenericMissions' logbook
    cues, tools/dev/native_gate_ui_replay.xml) names the mission, not its thread: a thread's progress is read from its
    own Thread_Manager instance instead (its submissions ended so far).
  - a plot or an emergent source: the cue its script marks the end with, often a chapter cancelled by its own last cue
    (that cue is cancelled with it in the same frame: a poll never sees it complete), else a value (a research unlocked,
    a variable set) or an event a listener hears.

The method (tools/dev/mission_sweep.py chains): one session carries a watch MD (md/x4lan_chains.xml). Every three
seconds it logs each change of state of the entries' cues (rows MT_CHAIN cue= state=) and of their values (MT_CHAIN_VALUE
key= value=), each once however many entries watch it; the first pass is the baseline of the save. Its listeners log
events as they happen: a tutorial's end (MT_CHAIN_EVENT), the guild threads offered, accepted and ended
(MT_CHAIN_THREAD; the poll adds each running thread's submissions ended, event=progress), and the signals and
completions an entry names. A listener on player.entity (the boarding signals)
is registered on the universe's player, slot 1's; whether native_gate_shared_listeners brings it players 2..N's signals
too is not checked. Each row names the universe's player and its age. The player under test takes every new offer of
the families' types (script op chain_take plot tutorial: the offer menus' accept, as a person's click), the bot plays the
newest mission, and nothing jumps a plot forward: no debug force cue, no signal into a later chapter. Levels per entry,
from the rows after the baseline: generated (its root runs in this world), started (its begin marks), accepted (its take
marks), progress (a progress mark or a later chapter), completed (its end marks; an end that cannot be told from a
plain removal stays at progress and is called 'ended'); an end of its fail marks is a failed end, and the verdict of an
entry that ended other than completed is 'open: ended <how>' (LEVELS; the ledger ranks a chain's runs by these). Every client logs the same rows (the watch reads the world, which every client shares): a universal entry's rows
must be equal on every client; a difference is a failure of that entry.

test per entry: 'chain' = begun by the method (an offer to take); 'watch' = watched only (it begins by itself, by a talk
or by an event the bot does not make yet; its rows still say how far it got); '-' = nothing to watch (nothing starts it).
"""
import argparse
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path
from xml.sax.saxutils import escape

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/dev'))
import mission_chain_ends  # noqa: E402

FAMILIES = ('plot', 'guild', 'emergent', 'tutorial')
# Chapter cues: Ch3_..., Pt11_..., Story_Covert_Operations' Ch_4_... (its chapters 4 to 6 and their parts) and the HQ
# plot's phases Phase_SignalLeak ... Phase_Research with their parts (a phase cue completes when its phase begins and is
# reset when it signals the next one; boarding.xml's Phase_ cues are instantiated and never watched).
CHAPTER = re.compile(r'^((Ch|Pt)_?\d+|Phase)_[A-Za-z]')
# The scripts' own test shortcuts: never a way in, never watched (Story_HQ_Discovery's Ch1_Terran_Cadet_Handler_Force_Conv
# is the talk of its debug force).
DEBUG = re.compile(r'debug|(^|_)force(_|$)', re.I)
STATES = ('complete', 'active', 'waiting', 'cancelled', 'disabled')
ON = ('active', 'complete')
WATCH_MD = 'x4lan_chains.xml'
SCRIPT = 'X4LAN_Chains'
STATE_WORD = 'Chains_StateWord'        # the watch MD's library: $state (a cue state) into $word
WHO_AND_WHEN = ['player.entity', 'player.age']   # the last two fields of every row: the universe's player, its age
CHAIN_ROW = re.compile(r'\[X4LAN\] MT_CHAIN cue=(\S+) state=(\w+) player=(\S+) time=(\S+)')
VALUE_ROW = re.compile(r'\[X4LAN\] MT_CHAIN_VALUE key=(\S+) value=(.*?) player=(\S+) time=(\S+)')
EVENT_ROW = re.compile(r'\[X4LAN\] MT_CHAIN_EVENT key=(\S+) event=(\S+) detail=(.*?) player=(\S+) time=(\S+)')
THREAD_ROW = re.compile(r'\[X4LAN\] MT_CHAIN_THREAD thread=(\S+) event=(\w+) active=(\S+) failed=(\S+) interrupted=(\S+) '
                        r'completed=(\S+) failedmissions=(\S+) player=(\S+) time=(\S+)')
REAL_ROW = re.compile(r'\[X4LAN\] MT_REAL end=(\w+) name=(.*?) reward=\S+ player=(\S+) money=\S+ time=(\S+)')
TAKE_KINDS = ('plot', 'tutorial')     # the offer types chain_take takes for these families
MAX_WATCH = 40                         # cues the script analysis watches per entry at most (chapters first)
BASELINE_SLACK = 1.0                   # seconds: the watch's first pass logs every cue at one time, the next is 3 s later
FALSE_WORDS = ('', 'null', 'none', '0', '0.0', 'false')
FAIL_WORDS = ('aborted', 'failed', 'expired', 'replaced', 'lost', 'target_gone')
# The judge's levels in order. A chain begins (its offer or first chapter) before it is taken, unlike a generic mission,
# whose ledger levels (mission_sweep.LEVELS) put accepted before started: the ledger ranks a chain's runs by these.
LEVELS = ('none', 'generated', 'started', 'accepted', 'progress', 'completed')
UNVERIFIED = 'no verified end: the last chapter cue completing (a guess from the cue names)'

# Without an end of their own (tools/dev/mission_sweep.py report prints these too).
FAMILY_ENDS = {
    'generic': ("X4's generator makes the mission and its own script removes it: completed is md.GenericMissions' logbook "
                "end (MT_REAL end=completed) or a positive feedback value in the generator's report (MT_GM_END)"),
    'start': ("a start has no end: it passes when its player sits in the start's ship and sector and its own chain has "
              "begun (mission_sweep.py starts)"),
}


def parse(path):
    try:
        return ET.parse(path).getroot()
    except (ET.ParseError, OSError):
        return None


def conditions_text(cue):
    """The events and checks of a cue's conditions, short (for 'begins')."""
    cond = cue.find('conditions')
    if cond is None:
        return ''
    out = []
    for element in cond.iter():
        if element is cond or not element.tag.startswith(('event_', 'check_value')):
            continue
        detail = element.get('cue') or element.get('param') or element.get('section') or (element.get('value') or '')[:80]
        out.append(element.tag + ('(' + detail + ')' if detail else ''))
    return '; '.join(out)


def root_begins(cue):
    """How a root cue begins, in words."""
    text = conditions_text(cue)
    if not text:
        return 'when the script loads'
    if 'md.Setup.Start' in text or 'event_universe_generated' in text:
        what = 'at the start of every game'
    elif 'Prelude_Setup' in text:
        what = "after its DLC's prelude setup (at the start of a game)"
    elif 'UnlockResearch' in text or 'Check_Research_Unlocked' in text:
        what = "when the mentor's research is unlocked"
    elif 'event_cue_signalled' in text and '(' not in text.split('event_cue_signalled', 1)[1][:1]:
        what = 'when another script signals it'
    else:
        what = text[:120]
    conditions = cue.find('conditions')
    conditions_xml = ET.tostring(conditions, encoding='unicode') if conditions is not None else ''
    modules = re.findall(r"player\.module\s*(==|!=)\s*'([a-z0-9_]+)'", conditions_xml)
    only = [module for operator, module in modules if operator == '==']
    never = [module for operator, module in modules if operator == '!=']
    if only:
        what += ' (only with start %s)' % ' or '.join(only)
    if never:
        what += ' (not with start %s)' % ', '.join(never)
    return what


# ---------------------------------------------------------------- the scripts' cue trees

class Node:
    """One cue or library of a script. The watch can read a cue's state from outside only when it is a static cue:
    not an instantiated one, not inside one (instances' sub-cues), not inside a library (its copies live under the cues
    that reference it)."""

    def __init__(self, element, parent, depth, in_library, under_instance):
        self.element = element
        self.parent = parent
        self.depth = depth
        self.name = element.get('name')
        self.in_library = in_library
        self.under_instance = under_instance
        self.instantiated = element.get('instantiate') == 'true'

    @property
    def observable(self):
        return self.element.tag == 'cue' and not (self.in_library or self.under_instance or self.instantiated)


def _tree(root):
    """[Node] of every cue and library of a script, in script order."""
    nodes = []

    def walk(container, parent, depth, in_library, under_instance):
        for element in container:
            if element.tag not in ('cue', 'library'):
                continue
            node = Node(element, parent, depth, in_library or element.tag == 'library', under_instance)
            nodes.append(node)
            sub = element.find('cues')
            if sub is not None:
                walk(sub, node, depth + 1, node.in_library, under_instance or node.instantiated)
    top = root.find('cues')
    if top is not None:
        walk(top, None, 0, False, False)
    return nodes


DIFF_TARGET = re.compile(r"^//(?:cue|library)\[@name='([^']+)'\]/cues$")


def _diff_tree(diff, base):
    """[Node] of the cues a DLC's diff adds to a script: <add sel="//cue[@name='X']/cues"> puts them under the cue X of
    the base script `base` ([Node]); additions to actions or conditions add no cue."""
    by_name = {node.name: node for node in base}
    nodes = []
    for add in diff.iter('add'):
        target = DIFF_TARGET.match(add.get('sel') or '')
        parent = by_name.get(target.group(1)) if target else None
        if parent is None:
            continue
        container = ET.Element('cues')
        container.extend(child for child in add if child.tag in ('cue', 'library'))
        holder = ET.Element('mdscript')
        holder.append(container)
        for node in _tree(holder):
            node.depth += parent.depth + 1
            node.in_library = node.in_library or parent.in_library
            node.under_instance = node.under_instance or parent.under_instance or parent.instantiated
            if node.parent is None:
                node.parent = parent
            nodes.append(node)
    return nodes


def _scripts(entry, gamedata):
    """(the entry's mdscript roots, [Node] of its own script and of the DLC diffs that patch it)."""
    roots = []
    diffs = []
    for name in entry.get('files', []):
        parsed = parse(Path(gamedata) / name)
        if parsed is None:
            continue
        if parsed.tag == 'mdscript':
            roots.append(parsed)
        elif parsed.tag == 'diff':
            diffs.append(parsed)
    nodes = _tree(roots[0]) if roots else []
    for diff in diffs:
        nodes += _diff_tree(diff, nodes)
    return roots, nodes


def _accept_cue(enclosing, nodes):
    """The cue that says an offer was taken: the first static cue at or under the offer's cue that waits for the
    actor's accept signal, else the first one that makes the mission from the offer (the tutorials hear the accept only
    inside an instantiated conversation cue)."""
    inside = [node for node in nodes if node.observable and _is_within(node, enclosing)]
    for node in inside:
        cond = node.element.find('conditions')
        events = cond.iter() if cond is not None else []
        if any(event.tag == 'event_object_signalled' and event.get('param') == "'accept'" for event in events):
            return node
    for node in inside:
        if any(made.get('offercue') for made in node.element.findall('actions//create_mission')):
            return node
    return None


def _is_within(node, ancestor):
    while node is not None:
        if node is ancestor:
            return True
        node = node.parent
    return False


def _talk_cue(nodes):
    """The cue that waits for a person's talk with the plot's person: one that waits for a menu section (the option a
    person picks) first, else one that waits for the talk to start; debug cues are not ways in."""
    found = []
    for node in nodes:
        cond = node.element.find('conditions')
        if cond is None or DEBUG.search(node.name or ''):
            continue
        for event in cond.iter():
            if event.tag in ('event_conversation_next_section', 'event_conversation_started') and event.get('actor'):
                section = event.get('section') or ''
                # a menu section named for the story first (a person's menu holds the plot's option among others)
                rank = 0 if re.search('story|plot|mission', section) else (1 if section else 2)
                found.append((rank, len(found), node, event.get('actor'), event.get('section')))
    if not found:
        return None
    found.sort(key=lambda item: item[:2])
    return found[0][2:]


# ---------------------------------------------------------------- what each family's scripts say

def _story(entry, nodes):
    """A plot or an emergent source from its script: the root, the first offer and its take, the chapters, a talk."""
    family = entry['family']
    watchable = [node for node in nodes if node.observable and not DEBUG.search(node.name or '')]
    tops = [node for node in watchable if node.parent is None]
    # how it begins: its Start or first root cue, instantiated or not (an instantiating root says what makes it)
    roots = [node for node in nodes if node.parent is None and node.element.tag == 'cue']
    roots = [node for node in roots if not DEBUG.search(node.name or '')]
    start = next((node for node in roots if node.name == 'Start'), roots[0] if roots else None)
    begins = root_begins(start.element) if start is not None else 'when the script loads'
    offers = []
    for node in nodes:
        for offer in node.element.findall('actions//create_offer'):
            offers.append((offer, node))
    offers.sort(key=lambda pair: (not pair[1].observable, nodes.index(pair[1])))
    chapters = [node.name for node in watchable if CHAPTER.match(node.name) and node.depth <= 2]
    top_chapters = [node.name for node in watchable if CHAPTER.match(node.name) and node.depth == 1]
    chapters = top_chapters + [name for name in chapters if name not in top_chapters]   # the chapters first, then their parts
    research = [node.name for node in watchable if node.name == 'Research_Unlocked']
    found = {'offer': None, 'accept': None, 'kind': None, 'watch': [node.name for node in tops]}
    if offers:
        offer, enclosing = offers[0]
        kind = (offer.get('type') or '').replace('missiontype.', '')
        accept = _accept_cue(enclosing, nodes)
        found.update(offer=enclosing.name if enclosing.observable else None, accept=accept.name if accept else None,
                     kind=kind)
        found['take'] = 'accept its %s offer from %s (the offer menus: the actor\'s accept signal)' % (
            kind or 'mission', offer.get('actor') or 'its actor')
        found['watch'] += [name for name in (found['offer'], found['accept']) if name]
        found['test'] = 'chain' if kind in TAKE_KINDS or family in ('plot', 'tutorial') else 'watch'
        begins += '; its first offer: cue %s (%s)' % (enclosing.name, conditions_text(enclosing.element)[:100]
                                                      or 'when its chapter signals it')
    else:
        # the talks are often instantiated cues: they name the way in, and are watched only when the watch can read them
        talk = _talk_cue([node for node in nodes if node.element.tag == 'cue' and not node.in_library])
        if talk:
            node, actor, section = talk
            found['take'] = 'talk to %s and pick %s (a conversation menu)' % (actor or 'its person', section or 'the plot option')
            begins += '; it begins in a talk: cue %s' % node.name
            if node.observable:
                found['watch'].append(node.name)
        elif family == 'emergent':
            found['take'] = 'an event of the player (a find, a call, an order or a menu)'
        else:
            found['take'] = 'nothing: it runs by itself as the world goes on'
        found['test'] = 'watch'
    found['begins'] = begins
    found['watch'] += chapters + research
    guess = research[0] if research else (top_chapters[-1] if top_chapters else (chapters[-1] if chapters else None))
    # begun: its offer made or any chapter begun (of those the watch reads: _finish keeps these inside MAX_WATCH);
    # taken: its accept cue completed
    begun_by = ([found['offer']] if found['offer'] else []) + chapters
    found['begin'] = [[name + ' ' + '|'.join(ON)] for name in begun_by]
    found['begin_by_chapters'] = True
    found['taken'] = [[found['accept'] + ' complete']] if found['accept'] else []
    found['end'] = [[guess + ' complete']] if guess else []
    found['how'] = UNVERIFIED if guess else 'no end found in the script'
    return found


def _tutorial(entry, nodes, script):
    """An in-game tutorial: its offer (Trigger) and take (the cue that makes the mission), its step counter, its end."""
    found = _story(entry, nodes)
    completion = _tutorial_completion(nodes)
    if completion is None:
        found.update(end=[], how=('no end: it shows hints for the whole game (no offer, no mission); its one-time hint '
                                  'cues complete when shown'))
        return found
    holder, step, steps = completion
    if found.get('offer'):
        # 9.00's help menu lists only the tutorial starts; no 9.00 menu or script sends the 'start' signal
        found['take'] = ("accept its offer from the player's computer inside the offer's mission conversation (the "
                         "accept signal is heard only by a sub-cue of the instantiated cue that opens that talk), or "
                         "signal player.entity 'start' with its %s cue (its mission cue listens for that; no 9.00 menu "
                         "sends it)" % holder)
    counter = '%s.%s' % (script, step)
    found['values'] = {counter: '@md.%s.%s.$%s' % (script, holder, step)}
    found['listen'] = [{'kind': 'tutorial', 'script': script, 'holder': holder, 'step': step, 'steps': steps}]
    found['progress'] = ['value:%s >=2' % counter]
    found['end'] = [['event:%s tutorialcompleted' % script]]
    found['fail'] = [['event:%s aborted' % script], ['%s cancelled' % holder]]
    found['how'] = ("after its last step the tutorial removes its mission as 'tutorialcompleted' and signals Cleanup, "
                    "which resets the offer (nothing else is recorded); every end signals Cleanup, so the watch hears it "
                    "and reads %s.$%s against $%s.count: past the last step is completed, else aborted; the player's "
                    "death cancels %s" % (holder, step, steps, holder))
    trigger = next((node for node in nodes if node.name == 'Trigger'), None)
    if trigger is not None and any(check.get('value') == 'false' for check in trigger.element.iter('check_value')):
        found['how'] += '. In 9.00 its offer is never made (its Trigger checks false)'
        found['test'] = '-'          # nothing can begin it: the sweep plans no session for it
    return found


def _tutorial_completion(nodes):
    """(the namespace cue of its variables, step variable, steps list variable) of a tutorial whose last step removes
    its mission as 'tutorialcompleted' under `do_if $Step gt $List.count` and whose ends signal Cleanup."""
    if not any(node.name == 'Cleanup' and node.observable for node in nodes):
        return None
    for node in nodes:
        for test in node.element.findall('actions//do_if'):
            removal = test.find('remove_mission')
            if removal is None or removal.get('type') != 'tutorialcompleted':
                continue
            counter = re.fullmatch(r'\$(\w+) gt \$(\w+)\.count', (test.get('value') or '').strip())
            holder = node
            while holder is not None and holder.element.get('namespace') != 'this':
                holder = holder.parent
            if counter and holder is not None:
                return holder.name, counter.group(1), counter.group(2)
    return None


def _guild(entry, root, nodes):
    """A guild thread: its guild's introduction and subscription, its register cue and thread id, its manager's
    listeners, the submissions' ends."""
    parts = entry['id'].split(':', 2)
    by_name = {node.name: node for node in nodes}
    # the cue the catalogue names as the thread's register (mission_catalog: threads by their $ThreadID definition), else
    # the one found here; the mentor chain registers no threads
    register = by_name.get(entry.get('register')) if entry.get('register') else None
    if register is None:
        register = _register_cue(by_name, parts[2]) if len(parts) == 3 else None
    if register is None:
        tops = [node for node in nodes if node.parent is None and node.observable]
        return {'begins': root_begins(tops[0].element) if tops else 'when the script loads',
                'take': 'subscribe (a talk), then its offers', 'test': 'watch' if tops else '-',
                'watch': [node.name for node in tops][:MAX_WATCH], 'how': 'no registered threads'}
    target = register.name
    thread_cue = register.parent
    guild_cue = thread_cue.parent if thread_cue is not None else None
    prefix = guild_cue.name if guild_cue is not None else parts[2].split('_')[0]
    names = (prefix, prefix + '_Introduction', prefix + '_Introduction_Offer', prefix + '_Create_Contact', target,
             thread_cue.name if thread_cue is not None else None)
    watch = [name for name in names if name in by_name and by_name[name].observable]
    found = {'begins': "with its guild's introduction (%s: a contact placed at a station of the guild's faction)" % (prefix + '_Introduction'),
             'take': "dock at the contact's station, take the subscription in the contact's talk, then this thread's offer from the contact",
             'test': 'watch', 'watch': watch}
    thread_id = _thread_id(register.element)
    manager = _thread_manager(root)
    script = root.get('name')
    found['values'] = {prefix + '.Subscription': '@md.%s.%s.$SubscriptionStatus' % (script, prefix),
                       prefix + '.ThreadsCompleted': '@md.%s.%s.$ThreadsCompleted' % (script, prefix)}
    if not thread_id or not manager:
        found['how'] = 'no thread id or thread manager found in the script'
        return found
    thread = 'thread:' + thread_id
    found.update(thread=thread_id, manager=manager)
    found['listen'] = [{'kind': 'threads', 'manager': manager}]
    found['begin'] = [[thread + ' offered']]
    found['taken'] = [[thread + ' accepted']]
    # progress is this thread's own: its submissions ended so far, read from its Thread_Manager instance. The guild's
    # subscription and any generic mission's MT_REAL end are not this thread's: they would move every thread of the guild.
    found['progress'] = [thread + ' rose']
    found['end'] = [[thread + ' completed']]
    found['fail'] = [[thread + ' failed'], [thread + ' aborted']]
    found['how'] = ("the thread %s ends when md.MC_Management's Thread_Manager_Cleanup reports to %s.Cleanup_Thread: "
                    "completed when it was the player's thread and no submission failed (its reward paid), failed with a "
                    "failed submission, aborted by the player or a reputation drop. Its progress is its own submissions "
                    "ended ($CompletedMissions and $FailedMissions of its Thread_Manager instance in "
                    "%s.Start.$ActiveThreads); the submissions' MT_REAL rows name a generic mission, not its thread"
                    % (thread_id, manager, manager))
    return found


def _register_cue(by_name, thread):
    """The cue that registers a thread's definition: <thread>_Register, else the thread cue itself or its first sub-cue
    that sets $ThreadID (the war guilds' Gather_Intel and Support_Invasion threads register in <X>_Preemptive_...)."""
    if thread + '_Register' in by_name:
        return by_name[thread + '_Register']
    node = by_name.get(thread)
    if node is None:
        return None
    if _thread_id(node.element, own=True):
        return node
    return next((child for child in by_name.values() if child.parent is node and _thread_id(child.element, own=True)), None)


def _thread_id(register, own=False):
    """The thread definition's id: the literal of `set_value name="$ThreadID"` in its register cue (`own`: in the cue's
    own actions only, not its sub-cues')."""
    setters = register.findall('actions//set_value') if own else register.iter('set_value')
    for setter in setters:
        if setter.get('name') == '$ThreadID':
            literal = re.fullmatch(r"'([^']+)'", (setter.get('exact') or '').strip())
            if literal:
                return literal.group(1)
    return None


def _thread_manager(root):
    """The script whose Start keeps the guild threads (Register_Thread, Thread_Accepted, Cleanup_Thread): this one, or
    the one its guild cues name as $ManagerCue (the DLCs' war guilds use X4Ep1_War_Subscriptions')."""
    for start in root.findall('cues/cue'):
        if start.get('name') == 'Start' and any(cue.get('name') == 'Cleanup_Thread' for cue in start.findall('cues/cue')):
            return root.get('name')
    for setter in root.iter('set_value'):
        if setter.get('name') == '$ManagerCue':
            named = re.fullmatch(r'md\.(\w+)\.Start', (setter.get('exact') or '').strip())
            if named:
                return named.group(1)
    return None


MARK_FIELDS = ('begin', 'taken', 'progress', 'end', 'fail')


def _verified(found, entry):
    """The ends read in the scripts by hand (tools/dev/mission_chain_ends.py) replace the analysis's where given."""
    known = mission_chain_ends.VERIFIED.get(entry['id'])
    if not known:
        return found
    for field in ('begins', 'take', 'test', 'values', 'listen', 'how') + MARK_FIELDS:
        if field in known:
            found[field] = known[field]
    if 'begin' in known:
        found['begin_by_chapters'] = False
    found['root'] = known.get('root')
    found['end_word'] = known.get('end_word')
    found['ordered'] = known.get('ordered', False)
    found['watch_more'] = list(known.get('watch', []))
    if known.get('own_watch'):
        found['watch'] = []
    if known.get('test') == '-':
        for field in ('watch', 'watch_more', 'listen') + MARK_FIELDS:
            found[field] = []
        found['values'] = {}
    return found


def analyse(entry, gamedata):
    """{begins, take, ends, how_it_ends, test, md_script, watch, values, listen, the marks, offer, accept, end_cue} of one
    catalogue entry."""
    roots, nodes = _scripts(entry, gamedata)
    if not roots:
        return {'begins': 'no script of its own (only patches)', 'take': '-', 'ends': '-', 'test': '-', 'watch': [],
                'md_script': None, 'how_it_ends': 'no script of its own'}
    root = roots[0]
    script = root.get('name')
    if entry['family'] == 'guild':
        found = _guild(entry, root, nodes)
    elif entry['family'] == 'tutorial':
        found = _tutorial(entry, nodes, script)
    else:
        found = _story(entry, nodes)
    found = _verified(found, entry)
    if not found.get('root'):
        found['root'] = _catalogue_root(entry, nodes)
    return _finish(found, script)


def _catalogue_root(entry, nodes):
    """The catalogue's root of the entry (a plot's root cue, mission_catalog.top_cue: its Start) when the watch can read
    it, else None. The analysis lists the top cues in document order, so without it a side cue before Start (the HQ
    plot's Skipped_Warp_Research_1, the first cues of the welfare research plots) would lead the watch list, and the
    judge reads the first watched cue as the entry's root."""
    name = entry.get('root')
    if name and any(node.name == name and node.observable for node in nodes):
        return name
    return None


def annotate_own(entries):
    """Adds the ends read in the scripts (mission_chain_ends.VERIFIED) to entries that bring their own chain fields, in
    place: the HQ plot's research missions, whose begins, take, test, root and watch list the catalogue reads from their
    own cue (mission_catalog.hq_mission), not from the script's root. The entry's watch list stays whole (its root
    first) and every cue a mark names is added; its end_cue stays the catalogue's when the end is a value or an event."""
    for entry in entries:
        entry.update(_own(entry))
    return entries


def _own(entry):
    """The chain fields of an entry that brings its own, with its verified ends (annotate_own)."""
    found = {'begins': entry.get('begins', '-'), 'take': entry.get('take', '-'), 'test': entry.get('test', 'watch'),
             'watch': list(entry.get('watch', [])), 'offer': entry.get('offer'), 'accept': entry.get('accept'),
             'kind': entry.get('kind')}
    found = _verified(found, entry)
    if not found.get('root'):
        found['root'] = entry.get('root')
    out = _finish(found, entry.get('md_script') or '')
    if not out['end_cue']:
        # the cue that ends the mission, though the watch reads a value or an event of it
        out['end_cue'] = entry.get('end_cue')
    return out


def _finish(found, script):
    """Marks with their scripts' names, the watch list (the root first, the analysis's part cut at MAX_WATCH, then the
    verified cues and every cue a mark names), the short end text and end_cue."""
    root = [found['root']] if found.get('root') else []
    analysis = _unique(found.get('watch', []))[:MAX_WATCH]
    if found.get('begin_by_chapters'):
        # the analysis's own begin marks: only the chapters the cut watch list reads
        kept = set(root + analysis)
        found['begin'] = [way for way in found.get('begin', []) if split_mark(way[0])[0] in kept]
    marks = {}
    for field in ('begin', 'taken', 'end', 'fail'):
        marks[field] = [[qualify(mark, script) for mark in way] for way in found.get(field, [])]
    progress = [qualify(mark, script) for mark in found.get('progress', [])]
    named = [split_mark(mark)[0] for ways in marks.values() for way in ways for mark in way]
    named += [split_mark(mark)[0] for mark in progress]
    named = [_relative(key, script) for key in named if _is_cue_key(key)]
    watch = _unique(root + analysis + found.get('watch_more', []) + named)
    end_cues = [split_mark(mark)[0] for way in marks['end'] for mark in way if _is_cue_key(split_mark(mark)[0])]
    test = found.get('test', 'watch')
    has_rows = watch or found.get('values') or found.get('listen')
    out = {'begins': found.get('begins', '-'), 'take': found.get('take', '-'), 'test': test if has_rows else '-',
           'md_script': script, 'watch': watch, 'values': found.get('values', {}), 'listen': found.get('listen', []),
           'begin_marks': marks['begin'], 'take_marks': marks['taken'], 'progress_marks': progress,
           'end_marks': marks['end'], 'fail_marks': marks['fail'], 'offer': found.get('offer'),
           'accept': found.get('accept'), 'kind': found.get('kind'), 'thread': found.get('thread'),
           'end_cue': _relative(end_cues[0], script) if end_cues else None,
           'end_word': found.get('end_word'), 'ordered': found.get('ordered', False),
           'ends': ways_text(marks['end']) if marks['end'] else 'no end',
           'how_it_ends': found.get('how') or '-'}
    return out


def _unique(names):
    out = []
    for name in names:
        if name and name not in out:
            out.append(name)
    return out


def qualify(mark, script):
    """A mark with its cue's script: 'Cue STATES' of the entry's own script becomes 'Script.Cue STATES'."""
    key, states = split_mark(mark)
    if _is_cue_key(key) and '.' not in key:
        key = script + '.' + key
    return key + ' ' + states


def split_mark(mark):
    """'KEY STATES' -> (KEY, STATES)."""
    key, _, states = mark.partition(' ')
    return key, states


def _is_cue_key(key):
    return ':' not in key and key != 'real'


def _relative(key, script):
    """'Script.Cue' of the entry's own script -> 'Cue' (the watch list names the entry's own cues without the script)."""
    return key[len(script) + 1:] if key.startswith(script + '.') else key


def ways_text(ways):
    return ' or '.join(' and '.join(way) for way in ways)


def annotate(entries, gamedata):
    """Adds begins/take/ends/how_it_ends/test, the watch list, values, listeners and marks to the catalogue's entries of
    these families (and how_it_ends to the others), in place."""
    for entry in entries:
        if entry['family'] in FAMILIES:
            entry.update(analyse(entry, gamedata))
        elif entry['family'] in FAMILY_ENDS:
            entry['how_it_ends'] = FAMILY_ENDS[entry['family']]
    return entries


# ---------------------------------------------------------------- the watch MD

def state_word(variable):
    """An MD expression: a cue state held in `variable` as a word ('none' when the script or the cue is not there)."""
    parts = ''.join("if %s == cuestate.%s then '%s' else " % (variable, state, state) for state in STATES)
    return '(' + parts + "'none')"


def entry_cues(entry):
    """The entry's watched cues as 'Script.Cue' (its own script's names are given without it)."""
    script = entry.get('md_script') or ''
    return [cue if '.' in cue else '%s.%s' % (script, cue) for cue in entry.get('watch', [])]


def watched_cues(entries):
    """Every cue the entries watch, once each, in order: 'Script.Cue'."""
    out = []
    for entry in entries:
        if not entry.get('md_script'):
            continue
        for key in entry_cues(entry):
            if key not in out:
                out.append(key)
    return out


def watched_values(entries):
    """[(key, MD expression)] of every value the entries watch, once each."""
    out = {}
    for entry in entries:
        for key, expression in sorted(entry.get('values', {}).items()):
            out.setdefault(key, expression)
    return list(out.items())


def watched_listeners(entries):
    """Every listener the entries name, once each (by its kind and what it hears)."""
    out = []
    seen = set()
    for entry in entries:
        for listener in entry.get('listen', []):
            identity = tuple(sorted((k, str(v)) for k, v in listener.items()))
            if identity not in seen:
                seen.add(identity)
                out.append(listener)
    return out


def _attribute(text):
    return escape(text, {'"': '&quot;'})


def _row(text, values):
    """A debug_text action writing one row: `text` is the row's format, `values` the MD expressions for its %s."""
    expression = "'[X4LAN] %s'.[%s]" % (text, ', '.join(values))
    return '<debug_text text="%s"/>' % _attribute(expression)


def _poll(cues, values, managers, indent):
    """The poll's actions: each cue's state and each value, logged when it changed since the last pass (a cue's state
    is compared as it is and put into words only when it changed: two actions per cue and pass), and each guild
    manager's running threads."""
    lines = []
    for number, key in enumerate(cues, 1):
        last = 'Chains.$C%d' % number
        row = _row('MT_CHAIN cue=%s state=%%s player=%%s time=%%s' % key, ['$word'] + WHO_AND_WHEN)
        lines += ['<set_value name="$state" exact="@md.%s.state"/>' % key,
                  '<do_if value="$state != @%s">' % last,
                  ' <set_value name="%s" exact="$state"/>' % last,
                  ' <include_actions ref="%s"/>' % STATE_WORD,
                  ' ' + row,
                  '</do_if>']
    for number, (key, expression) in enumerate(values, 1):
        last = 'Chains.$V%d' % number
        row = _row('MT_CHAIN_VALUE key=%s value=%%s player=%%s time=%%s' % key, ['$text'] + WHO_AND_WHEN)
        lines += ['<set_value name="$text" exact="%s"/>' % _attribute("'%%s'.[%s]" % expression),
                  '<do_if value="$text != @%s">' % last,
                  ' <set_value name="%s" exact="$text"/>' % last,
                  ' ' + row,
                  '</do_if>']
    for number, manager in enumerate(managers, 1):
        lines += _thread_poll(manager, 'Chains.$T%d' % number)
    return [indent + line for line in lines]


def _thread_poll(manager, last):
    """A guild manager's running threads (its Start.$ActiveThreads: Thread_Manager instances of md.MC_Management) with
    their submissions ended so far: when any of them changed, one row 'event=progress' per running thread (the judge
    compares each thread's count with its own row before)."""
    threads = '@md.%s.Start.$ActiveThreads' % manager
    each = "'%s:%s:%s '.[@$thread.$Definition.$ID, @$thread.$CompletedMissions, @$thread.$FailedMissions]"
    row = _row(THREAD_FIELDS % 'progress', ['@$thread.$Definition.$ID', '1', '0', '0', '@$thread.$CompletedMissions',
                                            '@$thread.$FailedMissions'] + WHO_AND_WHEN)
    return ['<set_value name="$threads" exact="\'\'"/>',
            '<do_if value="%s.count">' % threads,
            ' <do_for_each name="$thread" in="%s">' % threads,
            '  <set_value name="$threads" exact="%s"/>' % _attribute('$threads + ' + each),
            ' </do_for_each>',
            '</do_if>',
            '<do_if value="$threads != @%s">' % last,
            ' <set_value name="%s" exact="$threads"/>' % last,
            ' <do_if value="%s.count">' % threads,
            '  <do_for_each name="$thread" in="%s">' % threads,
            '   ' + row,
            '  </do_for_each>',
            ' </do_if>',
            '</do_if>']


def _listener_cue(name, condition, actions, indent):
    lines = ['<cue name="%s" instantiate="true">' % name,
             ' <conditions>' + condition + '</conditions>',
             ' <actions>'] + ['  ' + action for action in actions] + [' </actions>', '</cue>']
    return [indent + line for line in lines]


def _tutorial_listener(listener, indent):
    """Every end of a tutorial signals its Cleanup: completed when its step counter is past its last step."""
    script = listener['script']
    holder = 'md.%s.%s' % (script, listener['holder'])
    actions = ['<set_value name="$step" exact="@%s.$%s"/>' % (holder, listener['step']),
               '<set_value name="$steps" exact="@%s.$%s.count"/>' % (holder, listener['steps']),
               '<set_value name="$event" exact="\'aborted\'"/>',
               '<do_if value="$step and $steps">',
               ' <do_if value="$step gt $steps">',
               '  <set_value name="$event" exact="\'tutorialcompleted\'"/>',
               ' </do_if>',
               '</do_if>',
               _row('MT_CHAIN_EVENT key=%s event=%%s detail=step_%%s_of_%%s player=%%s time=%%s' % script,
                    ['$event', '$step', '$steps'] + WHO_AND_WHEN)]
    condition = '<event_cue_signalled cue="md.%s.Cleanup"/>' % script
    return _listener_cue('Tutorial_End_' + script, condition, actions, indent)


THREAD_FIELDS = ('MT_CHAIN_THREAD thread=%%s event=%s active=%%s failed=%%s interrupted=%%s completed=%%s '
                 'failedmissions=%%s player=%%s time=%%s')


def _thread_listeners(listener, indent):
    """A guild script's thread manager: each thread offered (Register_Thread), accepted (Thread_Accepted) and ended
    (Cleanup_Thread, with what Thread_Manager_Cleanup reports). Active: it was the player's thread (Cleanup_Thread takes
    it off $ActiveThreads and flags $WasActiveThread, before or after this listener runs)."""
    manager = 'md.' + listener['manager']
    not_ended = ['0', '0', '0', '0']            # failed, interrupted, completed, failedmissions: only an end has them
    offered = _row(THREAD_FIELDS % 'offered', ['@event.param.$ThreadCue.$Definition.$ID', '0'] + not_ended + WHO_AND_WHEN)
    accepted = _row(THREAD_FIELDS % 'accepted', ['@event.param.$Definition.$ID', '1'] + not_ended + WHO_AND_WHEN)
    was_active = '@%s.Start.$ActiveThreads.indexof.{event.param.$cue} or @event.param.$cue.$WasActiveThread' % manager
    reported = ['@event.param.$failed', '@event.param.$interrupted', '@event.param.$completedmissions',
                '@event.param.$failedmissions']
    ended = ['<set_value name="$active" exact="0"/>',
             '<do_if value="%s">' % was_active,
             ' <set_value name="$active" exact="1"/>',
             '</do_if>',
             _row(THREAD_FIELDS % 'ended', ['@event.param.$cue.$Definition.$ID', '$active'] + reported + WHO_AND_WHEN)]
    name = listener['manager']
    heard = '<event_cue_signalled cue="%s.%s"/>'
    lines = _listener_cue('Thread_Offered_' + name, heard % (manager, 'Register_Thread'), [offered], indent)
    lines += _listener_cue('Thread_Accepted_' + name, heard % (manager, 'Thread_Accepted'), [accepted], indent)
    lines += _listener_cue('Thread_Ended_' + name, heard % (manager, 'Cleanup_Thread'), ended, indent)
    return lines


def _event_listener(listener, number, indent):
    """A row for an event an entry names: its condition as written, its word fixed or read from the event."""
    word = listener.get('word') or "'%s'" % listener['event']
    detail = listener.get('detail') or "'none'"
    action = _row('MT_CHAIN_EVENT key=%s event=%%s detail=%%s player=%%s time=%%s' % listener['key'],
                  [word, detail] + WHO_AND_WHEN)
    name = 'Event_%d_%s' % (number, re.sub(r'\W', '_', listener['key']))
    return _listener_cue(name, listener['condition'], [action], indent)


def watch_md(entries, every='3s'):
    """The MD file a chains session carries: every change of state of each watched cue is a row MT_CHAIN and of each
    watched value a row MT_CHAIN_VALUE (on every client alike: it reads the world they share), every heard event a row
    of its own. The first pass logs every cue and value: the save's baseline. The last states are kept in variables of
    the cue Chains (MD tables take no string keys)."""
    lines = ['<?xml version="1.0" encoding="utf-8"?>',
             '<!-- Made by tools/dev/mission_chains.py from this PC\'s game data for one test session: it reads cue states'
             ' and values and hears events, and writes rows, nothing else. -->',
             '<mdscript name="%s" xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" xsi:noNamespaceSchemaLocation="md.xsd">' % SCRIPT,
             ' <cues>',
             '  <library name="%s" purpose="include_actions">' % STATE_WORD,
             '   <actions><set_value name="$word" exact="%s"/></actions>' % _attribute(state_word('$state')),
             '  </library>',
             '  <cue name="Chains" namespace="this">',
             '   <cues>',
             '    <cue name="Watch" instantiate="true" checkinterval="%s">' % every,
             '     <conditions><check_value value="true"/></conditions>',
             '     <actions>']
    listeners = watched_listeners(entries)
    managers = [listener['manager'] for listener in listeners if listener['kind'] == 'threads']
    lines += _poll(watched_cues(entries), watched_values(entries), managers, '      ')
    lines += ['     </actions>', '    </cue>']
    number = 0
    for listener in listeners:
        if listener['kind'] == 'tutorial':
            lines += _tutorial_listener(listener, '    ')
        elif listener['kind'] == 'threads':
            lines += _thread_listeners(listener, '    ')
        else:
            number += 1
            lines += _event_listener(listener, number, '    ')
    lines += ['   </cues>', '  </cue>', ' </cues>', '</mdscript>', '']
    return '\n'.join(lines)


# ---------------------------------------------------------------- a session

def plan(players, slot, drive, kinds=TAKE_KINDS, every=600):
    """The plans of a chains session: the cheats for every slot, the mark, every `every` ticks the player under test takes
    the new offers of `kinds`, the bot plays its newest mission for `drive` ticks, a look at the end."""
    out = [[] for _ in range(players)]
    for k in range(1, players + 1):
        for player_plan in out:
            player_plan.append((30 + k, 'god', k))
    for player_plan in out:
        player_plan.append((40, 'wallet', 50000000))
    own = out[slot - 1]
    own.append((60, 'offers_mark'))
    tick = 120
    while tick < 120 + drive:
        own.append((tick, 'chain_take') + tuple(kinds))
        tick += every
    own.append((150, 'bot', drive))
    end = 150 + drive + 60
    for player_plan in out:
        player_plan.append((end - 30, 'own_look'))
    return [sorted(player_plan, key=lambda step: step[0]) for player_plan in out], end


def read_rows(path):
    """[(key, state, player, time)] of one client's log, in order: cue rows as (Script.Cue, state), values as
    ('value:KEY', value), events as ('event:KEY', word), threads as ('thread:ID', what became of it), generic missions'
    ends as ('real', end)."""
    from mission_matrix import read_lines
    rows = []
    for line in read_lines(path):
        row = parse_row(line)
        if row:
            rows.append(row)
    return rows


def parse_row(line):
    found = CHAIN_ROW.search(line)
    if found:
        return found.groups()
    found = VALUE_ROW.search(line)
    if found:
        key, value, player, time = found.groups()
        return 'value:' + key, value.strip(), player, time
    found = EVENT_ROW.search(line)
    if found:
        key, event, _, player, time = found.groups()
        return 'event:' + key, event, player, time
    found = THREAD_ROW.search(line)
    if found:
        thread, event, active, failed, interrupted, completed, failed_missions, player, time = found.groups()
        return 'thread:' + thread, thread_word(event, active, failed, interrupted, completed, failed_missions), player, time
    found = REAL_ROW.search(line)
    if found:
        end, _, player, time = found.groups()
        return 'real', end, player, time
    return None


def thread_word(event, active, failed, interrupted, completed, failed_missions):
    """What became of a guild thread, from its MT_CHAIN_THREAD row: offered, accepted, or at its end completed (the
    player's thread, no failed submission), failed (a submission failed: no thread reward), aborted (by the player or a
    reputation drop), replaced (another thread of the guild was taken), expired (an offer that went away) or ended
    (the faction gone or no longer at war). A running thread's progress row gives the number of its submissions ended
    so far (completed and failed), which the judge compares with the thread's row before ('rose')."""
    if event == 'progress':
        submissions = (_number(completed) or 0) + (_number(failed_missions) or 0)
        return '%d' % submissions
    if event != 'ended':
        return event
    if not _true(active):
        return 'replaced' if _true(interrupted) else 'expired'
    if _true(failed):
        return 'replaced' if _true(interrupted) else 'aborted'
    if (_number(failed_missions) or 0) > 0:
        return 'failed'
    if (_number(completed) or 0) > 0:
        return 'completed'
    return 'ended'


def _true(text):
    return (text or '').strip().lower() not in FALSE_WORDS


def _number(text):
    try:
        return float(text)
    except (TypeError, ValueError):
        return None


def entry_keys(entry):
    """The row keys of one entry: its cues, values, listeners' events and the keys its marks name."""
    keys = set(entry_cues(entry))
    keys |= {'value:' + key for key in entry.get('values', {})}
    for listener in entry.get('listen', []):
        if listener['kind'] == 'tutorial':
            keys.add('event:' + listener['script'])
        elif listener['kind'] == 'event':
            keys.add('event:' + listener['key'])
    for field in ('begin_marks', 'take_marks', 'end_marks', 'fail_marks'):
        for way in entry.get(field, []):
            keys |= {split_mark(mark)[0] for mark in way}
    keys |= {split_mark(mark)[0] for mark in entry.get('progress_marks', [])}
    return keys


def _belongs(row_key, keys):
    if row_key in keys:
        return True
    return row_key.startswith('thread:') and 'thread:*' in keys


def _state_matches(state, wanted, previous):
    """Does a row's state match one of the mark's states (a word, 'set', '>=N', 'rose' or 'fell' against the row before)?
    'rose': a number above the one before, or a positive number after a row that held no number (a thread's first ended
    submission right after its 'accepted'); 'fell': a number below the one before, or a set value become unset (a
    flag such as a cue's hasmission, which MD may print as a word)."""
    number = _number(state)
    before = _number(previous)
    for want in wanted.split('|'):
        if want == 'set' and _true(state):
            return True
        if want.startswith('>=') and number is not None and number >= float(want[2:]):
            return True
        if want == 'rose' and number is not None:
            if (before is not None and number > before) or (before is None and previous is not None and number > 0):
                return True
        if want == 'fell':
            if number is not None and before is not None and number < before:
                return True
            if previous is not None and _true(previous) and not _true(state):
                return True
        if state == want:
            return True
    return False


def _mark_times(mark, rows):
    """The times of the rows in which the mark holds, in order."""
    key, wanted = split_mark(mark)
    previous = {}
    times = []
    for row_key, state, _, time in rows:
        if row_key != key and not (key == 'thread:*' and row_key.startswith('thread:')):
            continue
        if _state_matches(state, wanted, previous.get(row_key)):
            times.append(float(time))
        previous[row_key] = state
    return times


def _mark_holds(mark, rows, cut):
    """(the mark holds in the rows, it holds in a row after the baseline)."""
    times = _mark_times(mark, rows)
    return bool(times), any(time > cut for time in times)


def way_done(way, rows, cut, ordered=False):
    """A way holds when all its marks hold (in the baseline or after it) and one of them after the baseline. `ordered`:
    each mark must hold at or after the time the mark before it held (an upkeep mission made, then one leaving)."""
    if ordered:
        return _ordered_way_done(way, rows, cut)
    any_later = False
    for mark in way:
        holds, later = _mark_holds(mark, rows, cut)
        if not holds:
            return False
        any_later = any_later or later
    return any_later


def _ordered_way_done(way, rows, cut):
    since = float('-inf')
    for mark in way:
        times = [time for time in _mark_times(mark, rows) if time >= since]
        if not times:
            return False
        since = times[0]
    return since > cut          # the last mark is the latest: it must be this session's


def _done(ways, rows, cut, ordered=False):
    """The first way of `ways` that holds, or None."""
    return next((way for way in ways if way_done(way, rows, cut, ordered)), None)


def _first_pass(rows):
    """The time of the watch's first pass (its first cue row): the baseline."""
    cue_rows = [row for row in rows if ':' not in row[0] and row[0] != 'real']
    first = cue_rows[0] if cue_rows else (rows[0] if rows else None)
    return float(first[3]) if first else 0.0


def judge(entries, clients_rows, takes=()):
    """{entry id: {level, end, notes, baseline}} from the rows of the player under test's client (clients_rows[0]); the
    other clients' rows for an entry must be the same (they watch the world every client shares)."""
    mine = clients_rows[0]
    cut = _first_pass(mine) + BASELINE_SLACK
    return {entry['id']: _judge_entry(entry, mine, cut, clients_rows[1:]) for entry in entries}


def _judge_entry(entry, mine, cut, others):
    keys = entry_keys(entry)
    rows = [row for row in mine if _belongs(row[0], keys)]
    baseline = {row[0]: row[1] for row in rows if float(row[3]) <= cut}
    later = [row for row in rows if float(row[3]) > cut]
    roots = entry_cues(entry)[:1]
    ordered = bool(entry.get('ordered'))
    level = 'none'
    if roots and (any(baseline.get(cue) in ON for cue in roots) or any(row[1] in ON for row in later)):
        level = 'generated'
    elif not roots and mine:
        level = 'generated'            # no static root: the mechanism is in every game where the watch ran
    if _begun(entry, later, rows, cut):
        level = 'started'
    if _done(entry.get('take_marks', []), rows, cut, ordered):
        level = 'accepted'
    if level != 'none' and _progressed(entry, later, rows, cut):
        level = 'progress' if level in ('generated', 'started', 'accepted') else level
    failed = _done(entry.get('fail_marks', []), rows, cut, ordered)
    end = None
    if failed:
        word = split_mark(failed[-1])[1].split('|')[0]
        end = word if word in FAIL_WORDS else 'failed'
    elif level != 'none' and _done(entry.get('end_marks', []), rows, cut, ordered):
        end = entry.get('end_word') or 'completed'
        # an end that cannot tell a completion from a plain removal (upkeep) is no completion
        level = 'completed' if end == 'completed' else 'progress'
    notes = _notes(entry, baseline, later, failed, end)
    mine_rows = [(row[0], row[1], row[3]) for row in rows]
    for number, other in enumerate(others, 2):
        theirs = [(row[0], row[1], row[3]) for row in other if _belongs(row[0], keys)]
        if theirs != mine_rows:
            notes.append('client %d logged other rows for it' % number)
    return {'level': level, 'end': end, 'notes': notes, 'baseline': baseline}


def _begun(entry, later, rows, cut):
    if 'begin_marks' in entry:
        return bool(_done(entry['begin_marks'], rows, cut))
    script = entry.get('md_script') or ''
    offer = '%s.%s' % (script, entry['offer']) if entry.get('offer') else None
    return any(row[1] in ON and (row[0] == offer or _is_chapter(row[0])) for row in later)


def _progressed(entry, later, rows, cut):
    """A progress mark after the baseline, or a chapter that moved other than the offer, its take and the first one
    that began."""
    if any(_mark_holds(mark, rows, cut)[1] for mark in entry.get('progress_marks', [])):
        return True
    script = entry.get('md_script') or ''
    skip = {'%s.%s' % (script, entry[field]) for field in ('offer', 'accept') if entry.get(field)}
    # the cues the take marks name are its take too (the HQ plot's accept cues are named like its Phase_ chapters)
    skip |= {split_mark(mark)[0] for way in entry.get('take_marks', []) for mark in way}
    began = [row[0] for row in later if row[1] in ON and _is_chapter(row[0])]
    if began:
        skip.add(began[0])
    return any(row[1] in ON and _is_chapter(row[0]) and row[0] not in skip for row in later)


def _is_chapter(key):
    return ':' not in key and '.' in key and bool(CHAPTER.match(key.split('.', 1)[1]))


def _notes(entry, baseline, later, failed, end):
    notes = []
    done_before = [key.split('.', 1)[1] for key, state in baseline.items() if state == 'complete' and _is_cue_key(key)]
    if done_before:
        notes.append('complete in the save: ' + ', '.join(done_before[:4]) + (' ...' if len(done_before) > 4 else ''))
    if later:
        moved = ', '.join('%s %s' % (_short(row[0]), row[1]) for row in later[:6])
        notes.append('moved: ' + moved + (' ...' if len(later) > 6 else ''))
    if failed:
        notes.append('ended: %s (%s)' % (end, ' and '.join(failed)))
    elif end:
        notes.append('ended: ' + end)
    return notes


def _short(key):
    """A row key for a note: a cue without its script."""
    if _is_cue_key(key) and '.' in key:
        return key.split('.', 1)[1]
    return key


def verdicts(entries, results):
    """'FAIL' when another client logged other rows for an entry (the world they share must look the same); 'open:
    ended failed' (or aborted, ended, ...) when it ended other than completed this session; else 'pass'."""
    out = {}
    for entry in entries:
        result = results[entry['id']]
        differs = [note for note in result['notes'] if note.startswith('client')]
        if differs:
            out[entry['id']] = 'FAIL: ' + '; '.join(differs)
        elif result.get('end') and result['end'] != 'completed':
            out[entry['id']] = 'open: ended ' + result['end']
        else:
            out[entry['id']] = 'pass'
    return out


def main(argv=None):
    import mission_catalog
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('what', choices=('describe', 'md'))
    parser.add_argument('--gamedata', type=Path)
    parser.add_argument('--family', default=','.join(FAMILIES))
    parser.add_argument('--id', help='one entry (catalogue id)')
    parser.add_argument('--out', type=Path)
    args = parser.parse_args(argv)
    root = mission_catalog.gamedata(args.gamedata)
    families = args.family.split(',')
    entries = [entry for entry in mission_catalog.missions(root)
               if entry['family'] in families and (not args.id or entry['id'] == args.id)]
    if args.what == 'md':
        text = watch_md(entries)
        if args.out:
            args.out.write_text(text, encoding='utf-8')
        else:
            print(text)
        return 0
    counts = {}
    for entry in entries:
        counts.setdefault(entry['family'], {}).setdefault(entry['test'], 0)
        counts[entry['family']][entry['test']] += 1
        describe(entry)
    for family, by_test in counts.items():
        print('%-9s ' % family + ', '.join('%s %d' % (test, n) for test, n in sorted(by_test.items())))
    return 0


def describe(entry, out=print):
    out('%s  [%s, test=%s]' % (entry['id'], entry['scope'], entry['test']))
    out('    begins: %s' % entry.get('begins', '-'))
    out('    take:   %s' % entry.get('take', '-'))
    out('    ends:   %s' % entry.get('ends', '-'))
    out('    how:    %s' % entry.get('how_it_ends', '-'))
    watch = entry.get('watch', [])
    out('    watch:  %d cues%s, %d values, %d listeners' % (len(watch), ': ' + ' '.join(watch[:6]) if watch else '',
                                                           len(entry.get('values', {})), len(entry.get('listen', []))))


if __name__ == '__main__':
    sys.exit(main())
