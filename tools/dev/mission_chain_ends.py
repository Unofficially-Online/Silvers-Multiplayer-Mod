"""How each plot, emergent source and the HQ plot ends, read in the X4 9.00 scripts (23 Nov 2026) for
tools/dev/mission_chains.py. Only cue, variable and script names of the stock game are named here.

The guild threads and the in-game tutorials are not listed: their ends follow one pattern per family, which
mission_chains.py reads from each script (the thread's $ThreadID, the tutorial's step counter). The HQ plot's research
missions (plot:x4ep1_mentor_subscription:<cue>) bring their own root and watch list from the catalogue
(mission_catalog.hq_mission); their entries here add the marks (mission_chains.annotate_own). An id the catalogue
leaves out (its EXCLUDED table: the agents, the thread manager, the showcases, the distress call, the hint manager) is
not listed: nothing watches it.

A mark is 'KEY STATES': KEY is a cue ('Cue' of the entry's own script, 'Script.Cue' of another), 'value:NAME' (a value
of 'values', logged when it changes), 'event:KEY' (a listener's row), 'thread:ID' (a guild thread's rows) or 'real' (any
generic mission's end: it names no entry, so no entry here uses it); STATES is one or more of a cue state, an event word,
'set' (a value that is not null, 0 or false), '>=N', 'rose', 'fell' (a number against the row before; 'fell' also a set
value become unset) or a literal value, joined by '|'. 'begin', 'taken', 'end' and 'fail' are lists of ways: a way holds
when all of its marks hold, one of them after the session's baseline ('ordered': each after the one before it).
'progress' is a list of marks (any one). 'end_word' is what the end is called when it cannot be told from a plain
removal ('ended': the judge then never says 'completed'). 'watch' adds cues to the poll, 'root' is the cue whose state
says the entry runs in this world, 'listen' adds event listeners (mission_chains.watch_md), 'begins' and 'take' replace
the texts the script analysis gives, 'how' says how the entry ends, 'own_watch' leaves out the cues the analysis would
watch, 'test' '-' means nothing starts it (nothing is watched).

A value is read in a poll every 3 s on every client: its expression starts with '@' wherever what it reads may be missing
(a DLC's ware, a script's variable before it is set), else a session without that DLC logs an MD error each pass.

Why cancelled: a stock chapter often ends when its last cue cancels the chapter (its own parent); that last cue is
then cancelled with it in the same frame, so the poll never sees it complete. The chapter's 'cancelled' is the mark,
named only where nothing else cancels that chapter.
"""

CRISIS = 'FactionLogic.XenonFactionLogic_KhaakCrisis'     # the running copy of the library Crisis_Xenon_Khaak_Combo.Start
CRISIS_VALUES = '@md.' + CRISIS + '.'
MENTOR = 'X4Ep1_Mentor_Subscriptions'
# The HQ as the HQ plot keeps it: RML_BuildStation's end heard with the HQ still the player's and operational is the
# storage built, else the HQ was lost (its feedback value is gone with the reset of RM_DeliverResources in that frame)
HQ = '@md.%s.Start.$HQ' % MENTOR
STORAGE_WORD = "(if (%s.isoperational) and (%s.owner == faction.player) then 'built' else 'lost')" % (HQ, HQ)
MAD = 'GMC_MadScientist'
# The three copies of md.GMC_MadScientist's library Start that StartInstances runs: the value key of each -> its cue
MAD_CHARACTERS = {'MadScientist': 'GMC_MadScientist_Ref', 'MadArtist': 'GMC_MadArtist_Ref',
                  'MadProducer': 'GMC_MadProducer_Ref'}

TERRAFORMED_WORLDS = ('ScalePlateGreen', 'BlackHoleSun', 'GetsuFune', 'FrontierEdge', 'Atiya', '18Billion',
                      'MemoryOfProfit', 'Xenon_TharkasCascade', 'OceanOfFantasy')
ABANDONED_SHIPS = ('Cutlass', 'Odachi', 'Sapporo', 'Elite_Sport', 'Kestrel_Sport', 'Theseus_Sport', 'XenonF', 'XenonB',
                   'XenonH')
GUIDANCE_ENDS = (('AtSpace', 'arrived'), ('ChangedSpace', 'arrived'), ('NearComponent', 'arrived'), ('Aborted', 'aborted'),
                 ('GuidanceLost', 'lost'), ('ComponentDestroyed', 'target_gone'))
UPKEEP_KINDS = ('Acquire_Control_Entity', 'Transfer_Resource_Money', 'Extend_Object', 'Deliver_Unit', 'Assign_Subordinate',
                'Assign_Builder', 'Deploy_Probe', 'Restock_Drones', 'Pickup_Person', 'Extend_Storage', 'Assign_Salvage')


def cue_completed(cue, key, event):
    """A listener on a stock cue's completion: for cues that complete and are reset in the same frame."""
    return {'kind': 'event', 'key': key, 'event': event, 'condition': '<event_cue_completed cue="md.%s"/>' % cue}


def cue_signalled(cue, key, event, word=None):
    """A listener on a signal to a stock cue (an instantiating cue: each signal makes one instance)."""
    listener = {'kind': 'event', 'key': key, 'event': event, 'condition': '<event_cue_signalled cue="md.%s"/>' % cue}
    if word:
        listener['word'] = word
    return listener


def upkeep_start(kind):
    """The cue that makes an upkeep mission of one kind (the probe's has a second version)."""
    return 'Upkeep.%s_Start%s' % (kind, '_V2' if kind == 'Deploy_Probe' else '')


def mentor_value(cue, variable):
    """An MD expression: a property or variable of a static cue of the HQ plot's script ('@': not there before it ran)."""
    return '@md.%s.%s.%s' % (MENTOR, cue, variable)


def unlocked(research):
    """An MD expression: a research ware unlocked ('@': a DLC's ware may be missing)."""
    return '@ware.%s.research.unlocked' % research


def precursor_how(end_cue, mission, precursor, done):
    """How an RM_* research mission of the HQ plot ends (the five of 9.00 end the same way)."""
    return ("%s (%s) gives the precursor research %s, removes the mission as completed and cancels %s_Mission, its own "
            "parent, in the same frame: a poll never sees the end cue complete, so the watch reads %s unlocked, which "
            "no other script gives (a start's research basket gives it before the save). A production cancelled "
            "removes the mission as aborted and resets its start: the research started again makes it again."
            % (end_cue, done, precursor, mission, precursor))


def mad_values():
    """The three mad characters' delivery offer, delivery and completed count: properties and a variable of the cue of
    each copy (the library's namespace, which GM_BringItems makes its offer and mission on)."""
    values = {}
    for key, cue in MAD_CHARACTERS.items():
        values[key + '.Offered'] = '@md.%s.%s.hasmissionoffer' % (MAD, cue)
        values[key + '.Mission'] = '@md.%s.%s.hasmission' % (MAD, cue)
        values[key + '.Completed'] = '@md.%s.%s.$MissionCompletedCount' % (MAD, cue)
    return values


VERIFIED = {
    'plot:crisis_xenon_khaak_combo': {
        'root': CRISIS,
        'own_watch': True,         # its only static cue, StaticData, holds tables and completes at load
        'begins': ("from the start of every main-galaxy game as the cue md.FactionLogic.XenonFactionLogic_KhaakCrisis "
                   "(a copy of this script's library Start); for the player it begins when its CheckConditions (every "
                   "60-80 s) finds the HQ research open with Boso Ta at the HQ and the player faction worth 450M Cr, 300M "
                   "Cr of it military: Boso offers the research research_xenon_crisis_01"),
        'take': ("nothing to accept: research research_xenon_crisis_01 at the HQ; the threat call follows (talk to Boso "
                 "or let its 30 min pass), then the invasions and the CPU ship"),
        'values': {'Crisis.Research': '@ware.research_xenon_crisis_01.research.unlocked',
                   'Crisis.Threat': CRISIS_VALUES + '$ThreatSuccess',
                   'Crisis.Triggered': CRISIS_VALUES + '$TriggerSuccess',
                   'Crisis.Invasions': CRISIS_VALUES + '$InvasionHistory.count',
                   'Crisis.RestartOfferTime': CRISIS_VALUES + '$RestartOfferTime'},
        'begin': [['value:Crisis.Research set']],
        'progress': ['value:Crisis.Threat set', 'value:Crisis.Triggered set', 'value:Crisis.Invasions >=1'],
        'end': [['value:Crisis.RestartOfferTime set']],
        'fail': [[CRISIS + ' cancelled']],
        'how': ("End_Game_Remove_Mission removes the crisis mission as completed (achievement RESOLVE_XENON_CRISIS) and "
                "End_Game_Restart_Crisis sets $RestartOfferTime on the running copy md.FactionLogic."
                "XenonFactionLogic_KhaakCrisis (the library's namespace): the watch reads that value. The library's "
                "cues cannot be named from outside it, so the chapters are read from the copy's values ($ThreatSuccess, "
                "$TriggerSuccess, $InvasionHistory.count). CleanUp cancels the copy: no crisis in this world."),
    },
    'plot:story_boron': {
        'watch': ['Ch8_Cleanup'],
        'progress': ['Ch1_Exploration cancelled', 'Ch5_TheOpening cancelled', 'Ch8_Cleanup complete'],
        'end': [['Ch7_FinalDebrief cancelled']],
        'how': ("Ch7_MissionCompleted removes 'Royal Commendations' as completed and Ch7_Completed cancels "
                "Ch7_FinalDebrief: the game's own 'story completed' test (MissionDND_Patch_Story_Completed_Init, "
                "cue_is_cancelled). The optional Ch8 fight ends later in Ch8_Cleanup (watched, completed or failed)."),
    },
    'plot:story_boron_epilogue': {
        'begins': ("after the Boron plot opens the Kingdom End gate (md.Setup_DLC_Boron.Boron_Gates_Open_KingdomEnd "
                   "completes): KingdomEndGateOpened_Trigger signals OpenRemainingKEGates, which waits 110-130 min"),
        'take': 'nothing: it runs by itself as the world goes on',
        'begin': [['OpenRemainingKEGates active|complete'], ['Setup_StoryStateWait complete']],
        'progress': ['OpenRemainingKEGates_NewsAnchorSpeak complete'],
        'end': [['Setup_DLC_Boron.Boron_Gates_Open_RemainingSystems complete']],
        'how': ("OpenRemainingKEGates (or, with the custom state story_queendom_returned, Setup_StoryStateWait) signals "
                "md.Setup_DLC_Boron.Boron_Gates_Open_RemainingSystems: the remaining Boron gates open; the news anchor's "
                "broadcast follows (OpenRemainingKEGates_NewsAnchorSpeak). No mission, logbook entry or reward."),
    },
    'plot:story_boron_prelude': {
        'begins': ("by itself, after its DLC's prelude setup (not with start x4ep1_gamestart_boron2): when player 1 flies "
                   "within 25 km of the dormant gate in Heretic's End and the mentor condition holds (Boso Ta met or his "
                   "HQ there), Prelude_Boron_DND starts the gate cutscene; the trade scene waits at Watchful Gaze's gate "
                   "to Barren Shores"),
        'take': "nothing to accept or talk: fly to the gate in Heretic's End, then to Watchful Gaze's gate to Barren Shores",
        'watch': ['Prelude_Approach_Cutscene_Started', 'Prelude_Completed'],
        'begin': [['Prelude_Boron_DND complete'], ['Prelude_Boron_Cutscene active|complete']],
        'progress': ['Setup_DLC_Boron.Boron_Gates_Open_HereticsEnd complete', 'Prelude_Approach_Cutscene_Ended complete',
                     'Prelude_TradeBoron_Cutscene active|complete'],
        'end': [['Setup_DLC_Boron.Boron_Gates_Open_HereticsEnd complete', 'Prelude_Boron_Miniscene cancelled',
                 'Prelude_Boron_Traders_Miniscene cancelled']],
        'how': ("No mission: the gate scene opens the Heretic's End gate (md.Setup_DLC_Boron."
                "Boron_Gates_Open_HereticsEnd) and Prelude_Completed cancels Prelude_Boron_Miniscene 35 s later; the "
                "trade scene's end (Prelude_Approach_TradeCutscene_Ended) cancels Prelude_Boron_Traders_Miniscene. Both "
                "scenes done is the end."),
    },
    'plot:story_buccaneers': {
        'take': 'nothing: meet a Buccaneers ship and a Buccaneers station, then destroy a storage module of a pirate base',
        'begin': [['Ship_Encounter complete'], ['Station_Encounter complete'], ['Station_Warning complete']],
        'progress': ['Ship_Encounter complete', 'Station_Encounter complete', 'Station_Warning_Dialog_Finished complete'],
        'end': [['Ship_Encounter complete', 'Station_Encounter complete', 'Station_Warning_Dialog_Finished complete',
                 'Module_Destruction_Achievement complete']],
        'how': ("No end cue, mission or reward: three one-time encounters (Ship_Encounter, Station_Encounter, the "
                "station's warning ending in Station_Warning_Dialog_Finished) and the achievement DESTROY_STORAGE "
                "(Module_Destruction_Achievement). All four done is the end."),
    },
    'plot:story_covert_operations': {
        # its chapters 4 to 6 name their parts Ch_4_..Ch_6_, which the analysis's CHAPTER pattern once missed (not
        # MAX_WATCH: the script has 32 watchable cues); named here so that they stay watched whatever the pattern does
        'watch': ['Ch_4_StationDone', 'Ch_4_Salesprice_Low', 'Ch_4_Deliver_Fleet_Mission_Completed', 'Ch_5_Get_in_Position',
                  'Ch_5_Dock_At_Station', 'Ch_5_Escape_Station', 'Ch_5_Chapter_Finished', 'Ch_6_Debrief_Decision',
                  'Ch_6_Cancel_Chapter'],
        'progress': ['Ch1_Covert_Intro cancelled', 'Ch3_LocateHiddenStation cancelled', 'Ch4_CovertOperations cancelled',
                     'Ch5_DataHeist cancelled', 'Terran_Side_Impact complete', 'Argon_Side_Impact complete'],
        'end': [['Ch6_Covert_Debrief cancelled']],
        'how': ("Each chapter cue completes when its chapter begins and is cancelled when it ends; Ch_6_Cancel_Chapter "
                "cancels Ch6_Covert_Debrief after the debrief decision: the end. The ending is Terran_Side_Impact, "
                "Argon_Side_Impact (relations change 5 min later) or the neutral answer."),
    },
    'plot:story_criminal': {
        'watch': ['Ch1_Complete', 'Ch2_Completed', 'Ch4_Complete', 'Ch5_Complete', 'Ch6_Complete'],
        'end': [['Ch6_Final cancelled'], ['Ch7_Ambush active|complete']],
        'how': ("Ch6_Complete (3 min after the choice) removes the last mission as completed, writes the logbook entry, "
                "signals Ch7_Ambush and cancels Ch6_Final; Ch7_Ambush (an ambush without a mission) completes 12 min "
                "later."),
    },
    'plot:story_diplomacy_intro': {
        'end': [['Pt11_End complete']],
        'how': ("Pt11_End removes the story's mission as completed, places Dal Busta in the HQ and sets the story "
                "state story_hq_dal (it needs the HQ with Boso Ta met); Pt10_Interloper is cancelled after it."),
    },
    'plot:story_hq_discovery': {
        'begins': ("only with start x4ep1_gamestart_terran1 or x4ep1_gamestart_terran2: Cadet, after GS_Terran1 and "
                   "Story_Yaki to Ch9, the Secret Service contact's talk (section_hq_intro) signals Activate_Story; "
                   "Pioneer, md.GS_Terran2.Ch3_Complete signals Ch1_Intro 40-60 s after the start's third satellite"),
        'take': ("Cadet: end the contact's talk on section_hq_handover (md.Story_Yaki."
                 "Ch9_1_Conversation_HQ_Mission_Handover_Finished); Pioneer: nothing, the scientist's call makes the "
                 "mission (Ch1_Intro_Fly_To_Scientist)"),
        'watch': ['Ch2_Sat_Repair_End', 'Ch3_HQ_EVA_Objective'],
        'begin': [['Ch1_Intro active|complete'], ['GS_Terran2.Ch3_Complete active|complete']],
        'taken': [['Ch1_Intro_Fly_To_Scientist complete'],
                  ['Story_Yaki.Ch9_1_Conversation_HQ_Mission_Handover_Finished complete']],
        'progress': ['Ch1_Deliver_Item_End complete', 'Ch2_Satellites cancelled', 'Ch3_HQ_EVA complete'],
        'end': [['Ch3_HQ_Warping complete']],
        'how': ("Ch3_HQ_Warping (21.5 s after the scientist's last line) removes the plot mission, unlocks PLOT_2 and "
                "hands the HQ to md.X4Ep1_Mentor_Subscriptions.Phase_Terranborn. Ch3_HQ_EVA completes 20 s into chapter "
                "3: progress, not the end."),
    },
    'plot:story_hyperion': {
        'progress': ['Ch1_Sightings cancelled'],
        'end': [['Ch2_Contact cancelled']],
        'how': ("Ch1_Complete removes 'Hyperion Sighting' as completed and cancels Ch1_Sightings; Ch2_Complete removes "
                "the second mission as completed, sets the story states and cancels Ch2_Contact: the end."),
    },
    'plot:story_paranid': {
        'progress': ['Ch0_Prerequisites cancelled', 'Sinks_Unification_Stage_1 complete', 'Sinks_Escalation_Stage_1 complete',
                     'Uni_3_Wrap_Up_Headquarters_Dal_Conversation_Finished complete',
                     'Esc_3_Wrap_Up_Headquarters_Dal_Conversation_Finished complete'],
        'end': [['Ch7_1_Handover complete'], ['Ch7_2_Handover complete']],
        'how': ("The main story ends in Ch7_1_Handover (unification) or Ch7_2_Handover (escalation): the last chapter's "
                "mission removed as completed, PLOT_PARANID; the chosen branch's sinks follow over game days and end in "
                "a talk with Dal (Uni_3_/Esc_3_Wrap_Up_Headquarters_Dal_Conversation_Finished, watched). Ch7_Music_2 is a "
                "music cue in the middle of the battles."),
    },
    'plot:story_pirate_prelude': {
        'take': 'nothing to accept: fly to the Scavenger gate scene, then to the casino (the scenes start by themselves)',
        'begin': [['Prelude_Scavenger_Cutscene active|complete'], ['Prelude_Vegas_Cutscene complete']],
        'progress': ['Prelude_Approach_Cutscene_Started complete', 'Prelude_Approach_Cutscene_Ended complete'],
        'end': [['Prelude_Approach_Cutscene_Ended complete', 'Prelude_Vegas_Cutscene_Ended complete'],
                ['Prelude_Approach_Cutscene_Ended complete', 'Prelude_Vegas_Cutscene_p1_Ended complete']],
        'how': ("No mission, logbook entry or reward: both scenes' cutscenes ended (the Scavenger scene's "
                "Prelude_Approach_Cutscene_Ended and the casino's Prelude_Vegas_Cutscene_Ended, or its pirate1 "
                "version Prelude_Vegas_Cutscene_p1_Ended) is the end."),
    },
    'plot:story_research_abandoned_ships': {
        'take': "nothing to accept: find one of the ships and claim it (each ship's research opens after its claim)",
        'values': {'Abandoned_Ships.Claimed': '@md.Story_Research_Abandoned_Ships.Start.$AnyShipClaimed'},
        'end': [[ship + '_Claimed complete'] for ship in ABANDONED_SHIPS],
        'how': ("No single end: each of nine ships (placed when its Timelines scenario was rated) ends when the player "
                "claims it (<Ship>_Claimed; Start.$AnyShipClaimed counts the claims), then its research opens. The "
                "first claim in the session is the end; each further claim is a row of its own."),
    },
    'plot:story_research_cypher': {
        'take': 'nothing to accept: claim the Cypher (ship_gen_m_corvette_02), then research it at the HQ',
        'values': {'Cypher.Researched': '@ware.research_ship_gen_m_corvette_02.research.unlocked'},
        'begin': [['Cypher_Claimed complete']],
        'end': [['value:Cypher.Researched set']],
        'how': ("No mission or end cue (Research_Finished is instantiated): the claim (Cypher_Claimed), then the HQ "
                "research research_ship_gen_m_corvette_02, whose unlock gives the blueprints: the watch reads the "
                "research."),
    },
    'plot:story_research_embassy': {
        'take': 'nothing to accept: research research_diplomacy_network at the HQ',
        'values': {'Embassy.Researched': '@ware.research_diplomacy_network.research.unlocked'},
        'begin': [['Research_Unlocked_Wait complete']],
        'progress': ['ResearchEntryAdded complete'],
        'end': [['Research_Finished complete'], ['value:Embassy.Researched set']],
        'how': ("Research_Finished hears research_diplomacy_network unlocked (the embassy office in the HQ follows); "
                "without Boso met it ends cancelled, so the research itself is the second mark. Research_Unlocked only "
                "means the research was listed."),
    },
    'plot:story_research_erlking': {
        'take': 'nothing to accept: board or destroy the Erlking, then research research_erlking_core at the HQ',
        'values': {'Erlking.Researched': '@ware.research_erlking_core.research.unlocked',
                   'Erlking.Approaches': '@md.Story_Research_Erlking.Start.$ApproachCount'},
        'begin': [['Player_Approach_BattleshipXL_Far_Message complete']],
        'progress': ['Boarding_Started complete', 'Boarding_Successful complete', 'Player_Claimed_Erlking complete',
                     'Ship_Destroyed complete', 'Unhide_Research complete'],
        'end': [['value:Erlking.Researched set']],
        'how': ("No mission, logbook entry or end cue (Research_Finished is instantiated): the Erlking boarded "
                "(Boarding_Successful) or destroyed, the research revealed (Unhide_Research) and researched: "
                "research_erlking_core unlocked is the end."),
    },
    'plot:story_research_welfare_1': {
        'begins': ("when the mentor's research is unlocked and research_module_welfare_1 is not researched yet (Setup): "
                   "the mission begins when the player starts that HQ research (Research_Started); the talks with Drek "
                   "are its later steps"),
        'take': 'start the HQ research research_module_welfare_1 (the research menu): its mission follows',
        'begin': [['Research_Started complete']],
        'progress': ['The_Anomalies complete'],
        'end': [['The_Anomalies cancelled']],
        'how': ("The_End_Drek_Conv_Finished (the last talk with Drek) gives the precursor research, removes the mission "
                "and cancels The_Anomalies (and with it itself): The_Anomalies cancelled is the end; the gambling hall "
                "blueprint follows with the HQ research."),
    },
    'plot:story_research_welfare_2': {
        'begins': ("when the player starts the HQ research research_module_welfare_2 (Research_Started; the research is "
                   "listed once research_module_welfare_1 is done); the talk with Boso is its last step"),
        'take': 'start the HQ research research_module_welfare_2 (the research menu): its mission thread follows',
        'values': {'Welfare_2.BlueprintAwarded': '@md.Story_Research_Welfare_2.Start.$BlueprintAwarded'},
        'begin': [['Research_Started complete']],
        'progress': ['Start_Mission complete', 'Investigate_Habitations complete'],
        'end': [['value:Welfare_2.BlueprintAwarded set']],
        'how': ("The last talk with Boso (an instantiated conversation cue) sets Start.$BlueprintAwarded, gives the "
                "casino blueprint and removes the mission: the watch reads $BlueprintAwarded. AddToResearchUserdata "
                "completes at every game start."),
    },
    'plot:story_research_xen_equipment': {
        'take': 'nothing to accept: find the quantum data shard, then research research_equipment_xenon at the HQ',
        'values': {'Xen_Equipment.Researched': '@ware.research_equipment_xenon.research.unlocked'},
        'begin': [['Quantum_Data_Shard_Collected complete']],
        'progress': ['Unhide_Research complete'],
        'end': [['value:Xen_Equipment.Researched set']],
        'how': ("No mission and no end cue (Research_Finished is instantiated): the shard found, the research revealed "
                "(Unhide_Research) and researched: research_equipment_xenon unlocked (15 blueprints) is the end."),
    },
    'plot:story_split': {
        'values': {'Split.PlayerChose': '@md.Story_Split.Start.$PlayerChose'},
        'progress': ['Ch5_Choose complete', 'Ch7_Stage_2 complete', 'Ch8_Stage_3_v2 complete'],
        'end': [['Ch7_Stage_2 cancelled', 'value:Split.PlayerChose Patriarchy'], ['Ch8_Stage_3_v2 cancelled']],
        'how': ("Two endings: for the Patriarchy, Ch7_Logbook removes the mission as completed (SV_PLOT_SPLIT_SINK2) and "
                "cancels Ch7_Stage_2; for the Curbs it signals Ch8_Stage_3_v2, whose Ch8_Achievement_Curbs_v2 removes "
                "the last mission as completed (SV_PLOT_SPLIT_SINK1) and cancels Ch8_Stage_3_v2. Ch8_SabotageTrade_Cover "
                "has no conditions (complete from the start)."),
    },
    'plot:story_terraforming': {
        'taken': [['Ch1_Mission_Offer_Accepted complete'], ['Ch1_3_Delivery active|complete']],
        'progress': ['Ch7_Escape complete', 'Ch8_Terraforming cancelled'],
        'end': [['Ch7_Escape cancelled'], ['Ch8_Terraforming complete']],
        'how': ("Ch7_Complete removes the last story mission as completed, cancels Ch7_Escape and signals "
                "Ch8_Terraforming, the epilogue, which Ch8_Complete cancels 2-2.7 h later (watched). "
                "Ch8_Terraforming_Effects has no conditions: complete from the start. The accept cue "
                "Ch1_Mission_Offer_Accepted cancels its own chapter part, so Ch1_3_Delivery is the second take mark."),
    },
    'plot:story_terran_core': {
        'take': 'nothing: fly into a restricted core sector (Earth, Mars, the Moon) without its access licence',
        'end': [['RestrictedCore_Earth complete']],
        'how': ("No end for a player: it guards the Terran core sectors for the whole game (RestrictedCore instances, "
                "which cannot be named from outside). Its only one-time step, the Earth warning 2 s after a first "
                "entry into Earth without the access licence (RestrictedCore_Earth), is the end."),
    },
    'plot:story_terran_prelude': {
        'take': "nothing to accept: fly to the prelude gate, then into the Teladi's trespassing scene",
        'begin': [['Setup_DLC_Terran.Terran_Prelude_Approached_Gate complete'], ['Prelude_Approach_Cutscene complete']],
        'progress': ['Prelude_NonTerran_EndCutscene complete', 'Prelude_Terran_Victory complete',
                     'Prelude_Approach_Cutscene_Ended complete'],
        'end': [['Prelude_NonTerran_EndCutscene complete', 'Prelude_Approach_Cutscene_Ended complete'],
                ['Prelude_Terran_Victory complete', 'Prelude_Approach_Cutscene_Ended complete']],
        'how': ("No mission or reward: one gate path (Prelude_NonTerran_EndCutscene, or Prelude_Terran_Victory when the "
                "Xenon K is destroyed) and the Teladi scene (Prelude_Approach_Cutscene_Ended) done is the end."),
    },
    'plot:story_thefan': {
        'progress': ['Ch10_DisengageVig_v2 active|complete'],
        'end': [['Ch10_Epilogue cancelled']],
        'how': ("Each chapter's root goes active, then cancelled when the chapter is done. Ch10_Finished removes the last "
                "mission as completed and cancels Ch10_Epilogue: the end."),
    },
    'plot:story_timelines_epilogue': {
        'watch': ['Activate_Story_InitialDelay', 'Ch1_MR_Exploration', 'Ch1_Completed_v2', 'Ch3_Barter_Complete',
                  'Ch4_RacerSaved', 'Ch5_EscortKaori', 'Ch5_KaoriDockedAtHQ'],
        'progress': ['Ch5_Grandmother complete'],
        'end': [['Ch5_BosoKaoriMeeting_Finished complete'], ['Ch5_Grandmother cancelled']],
        'how': ("Ch5_BosoKaoriMeeting_Finished removes mission 5 as completed (TL_EPILOGUE); Ch5_BosoConversation_Cleanup "
                "cancels Ch5_Grandmother when the player leaves the HQ sector after the meeting. Ch5_Grandmother "
                "completes when chapter 5 begins."),
    },
    'plot:story_unbihexium': {
        'progress': ['Ch2_Relief_Ship complete', 'Ch3_Final_Escort complete'],
        'end': [['Unlock_Sobert_Agent complete'], ['Ch3_Final_Escort cancelled']],
        'how': ("Ch3_Complete removes the last mission as completed (M2_ENVOY), signals Unlock_Sobert_Agent and "
                "md.Setup_DLC_Mini_02.Activate_Envoy and cancels Ch3_Final_Escort, which completes when chapter 3 "
                "begins."),
    },
    'plot:story_ventures': {
        'take': 'build a venture platform and a venture dock at a player station',
        'values': {'Ventures.Platforms': '@md.Story_Ventures.Start.$VenturePlatforms.count',
                   'Ventures.Docks': '@md.Story_Ventures.Start.$VentureDocks.count'},
        'end': [['value:Ventures.Platforms >=1', 'value:Ventures.Docks >=1']],
        'how': ("No mission, reward or end cue: Boso's comments on the player's first venture platform and venture dock "
                "(Start.$VenturePlatforms and $VentureDocks, filled by the instantiated Venture_ConstructionComplete). "
                "Both groups filled is the end."),
    },
    'plot:story_yaki': {
        'watch': ['Activate_Story', 'Offer_Management', 'Ch22_A_Inform_Terran_Fleet', 'Ch22_B_Deploy_Yaki_Beacons',
                  'Ch22_C_Yaki_Freedom', 'Ch22_D_Secret_Service_Reward', 'Ch22_E_Terran_Invasion', 'Ch22_F_Yaki_Reward',
                  'Ch22_G_Intervention_Reward', 'Ch23_Clean_Up_Mission'],
        'end': [['Ch23_Yaki_Trade cancelled']],
        'fail': [['Setup_Yaki_Leader cancelled']],
        'how': ("Ch23_Clean_Up_Mission removes the last mission and cancels Ch23_Yaki_Trade: completed (COH_PLOT_YAKI_6), "
                "or failed when the Yaki lost all their stations (Setup_Yaki_Leader cancelled). Each top chapter cue "
                "completes when its chapter begins and is cancelled when it ends."),
    },
    'plot:terraforming': {
        'begin': [['Boso_Call complete']],
        'taken': [['Terraforming_%s_CreateMission complete' % world] for world in TERRAFORMED_WORLDS],
        'progress': ['Offer_Manager complete'],
        'end': [['Terraforming_%s_MissionComplete complete' % world] for world in TERRAFORMED_WORLDS],
        'how': ("Per world: Terraforming_<World>_MissionComplete removes that world's mission as completed when the "
                "planet reaches its goal (population, projects); the first world in the session is the end, each further "
                "one a row of its own. It hears the planet's terraforming events whether or not the mission was taken. "
                "The Xenon world Emperor's Pride (Split DLC) has no completion cue in 9.00."),
    },
    'emergent:signal_leaks': {
        'root': 'Manager',
        'begins': ("whenever the player enters a sector or a station enters the player's sector (Manager's "
                   "PlayerChangesSpace, ObjectEntered; not while md.GenericMissions.Manager.$Disabled): leaks are placed "
                   "on stations, a mission leak (a voice leak) with its generic mission's offer made behind it "
                   "(MissionLeak)"),
        'take': "unlock (scan) a mission leak on a station, then accept the offer it plays",
        # only a voice leak has a mission behind it (data, ship and claim leaks give data, a blueprint or a ship)
        'listen': [{'kind': 'event', 'key': 'Signal_Leaks', 'event': 'voice_unlocked', 'detail': '@event.param',
                    'condition': ('<event_player_signal_unlock_finished/>'
                                  '<check_value value="event.param.type == signalleaktype.voice"/>')}],
        'begin': [['event:Signal_Leaks voice_unlocked']],
        'how': ("No end of its own: a mission leak's mission is a generic mission (MissionLeak's Mission_Selector asks a "
                "GM, the leak its offer object) and ends as every generic mission does, in an MT_REAL row that names the "
                "mission, not its leak. Its end is heard only inside the leak's instance (Mission_Report_Listener, under "
                "the instantiated MissionLeak), so the watch cannot tie an MT_REAL row to a leak: the entry goes as far "
                "as a voice leak unlocked (started); the gm: entries judge the missions themselves."),
    },
    'emergent:boarding': {
        'begins': 'when the player starts a boarding operation (event_boarding_operation_created: OperationCreated)',
        'take': 'start a boarding operation with player marines (the boarding menu)',
        'listen': [{'kind': 'event', 'key': 'Boarding', 'event': 'created', 'condition': '<event_boarding_operation_created/>'},
                   {'kind': 'event', 'key': 'Boarding', 'event': 'boarded', 'detail': '@event.param2',
                    'condition': '<event_object_signalled object="player.entity" param="\'boarded_object\'"/>'},
                   {'kind': 'event', 'key': 'Boarding', 'event': 'failed', 'detail': '@event.param2',
                    'condition': '<event_object_signalled object="player.entity" param="\'boarding_failed\'"/>'}],
        'begin': [['event:Boarding created']],
        'end': [['event:Boarding boarded']],
        'fail': [['event:Boarding failed']],
        'how': ("Boarding_Successful removes the operation's mission as completed and signals player.entity "
                "'boarded_object' with the target; Boarding_Failed signals 'boarding_failed' (a stalemate fails without "
                "a signal). The operation is an instance (OperationCreated), so the watch hears the signals."),
        'test': 'watch',
    },
    'emergent:diplomacy': {
        'root': 'Start',
        'begins': ("after the HQ's embassy research (research_diplomacy_network: md.Diplomacy.EmbassyCues): the embassy "
                   "mission when a friendly faction's representative's HQ is within 2 jumps (EmbassyIntroduction, every "
                   "30 s); the agent mission when Dal Busta is at the HQ (Story_Diplomacy_Intro Pt11_End) and agents are "
                   "unlocked (Dal's call) or the player hires an agent"),
        'take': ("nothing to accept: the missions are given; invite a diplomat at that faction's representative, then "
                 "hire an agent, give it a ship and start an influence action (the diplomacy menu)"),
        'begin': [['EmbassyIntro_CreateMission complete'], ['AgentIntroduction_AgentHired complete']],
        'progress': ['EmbassyIntro_DiplomatRequested complete', 'EmbassyIntro_MissionEnded complete',
                     'AgentIntroduction_AgentHired complete', 'AgentIntroduction_FinalDebrief complete'],
        'end': [['EmbassyIntro_MissionEnded complete', 'AgentIntroduction_FinalDebrief complete']],
        'how': ("Two missions: EmbassyIntro_MissionEnded removes the embassy mission as completed, "
                "AgentIntroduction_FinalDebrief the agent mission (both signal CustomGamestart_IntroductionUnlocked). Both "
                "done is the end. Start completes at the start of every game."),
    },
    'emergent:playerreputation': {
        'begins': ("when the player's reputation with a faction reaches its next rank (TrackPlayerReputation's Base, on "
                   "event_player_relation_changed): a promotion mission (PromotionMission) in which the faction's "
                   "representative holds a ceremony, or an instant promotion (PromotionInstant)"),
        'take': ("reach a faction's next rank; then talk to its representative (or its diplomat), who holds the "
                 "promotion ceremony"),
        'listen': [cue_signalled('PlayerReputation.PromotionMission', 'PlayerReputation.Promotion', 'offered'),
                   cue_signalled('PlayerReputation.CeremonyEvent', 'PlayerReputation.Ceremony', 'ceremony',
                                 word='@event.param.{2}')],
        'begin': [['event:PlayerReputation.Promotion offered']],
        'taken': [['event:PlayerReputation.Ceremony ceremonystarted']],
        'end': [['event:PlayerReputation.Ceremony ceremonycomplete']],
        'how': ("A promotion is an instance (PromotionMission); the representative's (npc_factionrepresentative) or "
                "diplomat's (diplomacy) ceremony signals md.PlayerReputation.CeremonyEvent 'ceremonystarted', "
                "'ceremonyline', 'ceremonycomplete', and MissionComplete removes the mission as completed: the ceremony's "
                "end is the end. TrackPlayerReputation completes at the start of every game."),
    },
    'emergent:upkeep': {
        'begins': ("when md.Upkeep_Management finds a player asset lacking something (a pilot or manager, money, a "
                   "builder, drones, a subordinate, storage, a resource probe): it signals md.Upkeep.<Kind>_Start, which "
                   "makes the mission"),
        'take': 'nothing to accept: an asset that lacks something gets a mission; give it what it lacks',
        'values': {'Upkeep.Open': '@md.$ObjectUpkeepMissions.count'},
        'listen': [cue_signalled(upkeep_start(kind), 'Upkeep', 'made') for kind in UPKEEP_KINDS],
        'begin': [['event:Upkeep made']],
        'end': [['event:Upkeep made', 'value:Upkeep.Open fell']],
        'ordered': True,           # the count falls after a mission was made, not before
        'end_word': 'ended',       # a completion and a plain removal look alike from outside: never 'completed'
        'how': ("Each kind ends in <Kind>_End inside its instance: removed as completed when the RML's $EndFeedbackValue "
                "is 1 or more, else removed plainly, then UnregisterUpkeep takes it off md.$ObjectUpkeepMissions (an NPC's "
                "own list for NPC missions). The instance cannot be read from outside, so the end is a made mission "
                "leaving md.$ObjectUpkeepMissions after one was made: completed and plain removals look alike (and the one leaving "
                "may be another mission of the save), so the judge says 'ended', never 'completed'; NPC missions are not "
                "counted."),
        'test': 'watch',
    },
    'emergent:guidance': {
        'begins': 'when the player sets a guidance target (the map, a mission, or player.entity signalled "set guidance")',
        'take': 'set a guidance target and fly to it',
        'listen': ([cue_signalled('Guidance.GuidanceMission', 'Guidance', 'set')]
                   + [cue_completed('Guidance.' + cue, 'Guidance', event) for cue, event in GUIDANCE_ENDS]),
        'begin': [['event:Guidance set']],
        'end': [['event:Guidance arrived']],
        'fail': [['event:Guidance aborted']],
        'how': ("Arrival: AtSpace, ChangedSpace or NearComponent complete and signal EndGuidance, which removes the "
                "guidance mission and resets GuidanceMission in the same frame, so the watch hears the completions. An "
                "abort is Aborted; GuidanceLost (another mission made active) and ComponentDestroyed end it too."),
        'test': 'watch',
    },
    'emergent:gmc_madscientist': {
        'begins': ("at the start of every main-galaxy game: StartInstances runs three copies of the library Start "
                   "(GMC_MadScientist_Ref, GMC_MadArtist_Ref, GMC_MadProducer_Ref), each placing its character in a room "
                   "of a station of its factions (a Teladi or Ministry wharf or shipyard, a Paranid or Trinity trading "
                   "station, an Argon trading station); every 1500 s a character without an open delivery offers one "
                   "there (TriggerMission: md.GM_BringItems.Start on the copy's cue)"),
        'take': ("dock at the character's station, talk to it, open its offer (the briefing of its help choice) and "
                 "accept it, then bring the items it names"),
        'values': mad_values(),
        'begin': [['value:%s.Offered set' % key] for key in MAD_CHARACTERS],
        'taken': [['value:%s.Mission set' % key] for key in MAD_CHARACTERS],
        'end': [['value:%s.Completed rose' % key] for key in MAD_CHARACTERS],
        'how': ("Each delivery is a GM_BringItems mission on its character's copy (the cue GMC_MadScientist_Ref, "
                "GMC_MadArtist_Ref or GMC_MadProducer_Ref); its end report (MadScientist_Report_Callback) adds 1 to that "
                "copy's $MissionCompletedCount only when the mission ended $MISSION_SUCCEEDED (from the third on, a "
                "trophy for the HQ office) and lets the next delivery be offered. The watch reads the three counts: one "
                "rising in the session is the end. The delivery's MT_REAL row names the mission, not its character, so "
                "it is not used (the gm: entries judge GM_BringItems itself)."),
    },
    'plot:x4ep1_mentor_subscription': {
        # rooted at the catalogue's root, Start (not the side cue Skipped_Warp_Research_1 before it); its Phase_ cues
        # are its chapters (mission_chains.CHAPTER): a phase begun is the plot begun, a later phase is progress
        'begins': ("the HQ plot (missiongroup.story_boso): Start runs at md.Setup.Start in the main galaxy for every "
                   "start and Initialise picks the path: the scientist start (and the custom states story_hq_boso or "
                   "story_hq_dal) gets the HQ with research at once (no mission); the Terran starts get it from "
                   "Story_HQ_Discovery (Phase_Terranborn); with the Boron DLC Boso's HQ warps into Heretic's End when the "
                   "player first flies there (Phase_Boron_HQ_Encounter); else Boso's signal leak (Phase_SignalLeak, then "
                   "Phase_TheAnomaly ... Phase_Escape). Each phase cue completes when its phase begins and is reset when "
                   "it signals the next one"),
        'take': ("Boron path: nothing to accept (fly to Heretic's End, talk to Boso Ta in the HQ, open the research menu, "
                 "start a research); signal-leak path: accept Boso's offer in his talk "
                 "(Phase_SignalLeak_Conversation_Accept_Mission)"),
        # 'Scientific Freedom' open: Phase_Research (the last phase) done and its mission on Start ($MissionCue is Start;
        # the RM_* research missions keep a $MissionCue of their own namespace). Story_Boron_Prelude reads the same flag.
        'values': {'Mentor.ResearchMission': ('(md.%s.Phase_Research.state == cuestate.complete) and '
                                              '@md.%s.Start.$MissionCue.hasmission' % (MENTOR, MENTOR))},
        'taken': [['Phase_Boron_TalkToBoso_Mission complete'], ['Phase_SignalLeak_Conversation_Accept_Mission complete']],
        'progress': ['First_Meeting complete', 'UnlockResearch complete', 'value:Mentor.ResearchMission set'],
        'end': [['value:Mentor.ResearchMission fell']],
        'how': ("Phase_Research makes the mission 'Scientific Freedom' on Start; the first research started (or finished) "
                "at the HQ removes it as completed (the instantiated Research_Started and Research_Completed, only while "
                "Start.$MissionCue.hasmission). The watch reads that flag while Phase_Research is complete: its fall in "
                "the session is the end; a save where the mission was done long ago never moves it. The scientist "
                "start's HQ comes with research and no mission. The research missions are entries of their own."),
    },
    # The HQ plot's research missions: the catalogue gives each its root (its own cue), its begins, take and watch list.
    # Each RM_* mission is made on its own namespace cue ($MissionCue = namespace): hasmission is its begin.
    'plot:x4ep1_mentor_subscription:Datavaults': {
        'values': {'Datavaults.Unlocked': '@md.PlacedObjects.Place_DataVaults.$UnlockedVaultsGroup.count'},
        'begin': [['Datavaults_Start complete']],
        'progress': ['Datavaults_Create_Mission complete', 'value:Datavaults.Unlocked rose'],
        'end': [['Datavaults_End complete']],
        'how': ("Datavaults_End, signalled when the vault the player unlocks is the last of md.PlacedObjects."
                "Place_DataVaults (its $UnlockedVaultsGroup as many as its $VaultsGroup), removes the find mission (no "
                "type: X4 records no completion, and no other cue ends it) and sets Start.$All_Datavaults_Unlocked; it "
                "stays complete: the end. Datavaults_Start is the first vault unlocked after the signal-leak phase, "
                "Datavaults_Create_Mission the mission made after Boso's lines, each vault unlocked raises the count."),
    },
    'plot:x4ep1_mentor_subscription:RM_DeliverResources': {
        'values': {'RM_DeliverResources.Mission': mentor_value('RM_DeliverResources', 'hasmission')},
        'listen': [cue_signalled(MENTOR + '.RM_DeliverResources_Expand_End', 'RM_DeliverResources', 'ended',
                                 word=STORAGE_WORD)],
        'begin': [['value:RM_DeliverResources.Mission set']],
        'end': [['event:RM_DeliverResources built']],
        'fail': [['event:RM_DeliverResources lost']],
        'how': ("md.RML_BuildStation signals RM_DeliverResources_Expand_End when the HQ's storage is built (feedback 1) "
                "or the build failed (the HQ destroyed, taken or its plot changed); that cue removes the mission (no "
                "type) and resets RM_DeliverResources, its feedback value with it, in the same frame. So the watch hears "
                "the signal and looks at the HQ: still the player's and operational is 'built', else 'lost'. The "
                "research ending first (cancelled or finished: RM_DeliverResources_Production_Ended) removes the "
                "mission too: no end, the next such research makes it again."),
    },
    'plot:x4ep1_mentor_subscription:RM_EngineMod': {
        'values': {'RM_EngineMod.Mission': mentor_value('RM_EngineMod', 'hasmission'),
                   'RM_EngineMod.TimeTrial': mentor_value('RM_EngineMod', '$TimeTrialDone'),
                   'RM_EngineMod.Precursor': unlocked('research_mod_engine_pre')},
        'begin': [['value:RM_EngineMod.Mission set']],
        'progress': ['value:RM_EngineMod.TimeTrial set', 'RM_EngineMod_CollectPrize complete'],
        'end': [['value:RM_EngineMod.Precursor set']],
        'how': (precursor_how('RM_EngineMod_Delivered', 'RM_EngineMod', 'research_mod_engine_pre',
                              'inv_antimatter_injection_sensor delivered to Boso')
                + " The time trial in Grand Exchange in time ($TimeTrialDone) and the prize collected "
                  "(RM_EngineMod_CollectPrize) are its steps."),
    },
    'plot:x4ep1_mentor_subscription:RM_ShieldMod': {
        'values': {'RM_ShieldMod.Mission': mentor_value('RM_ShieldMod', 'hasmission'),
                   'RM_ShieldMod.Launchers': mentor_value('RM_ShieldMod', '$DoneLaunchers.count'),
                   'RM_ShieldMod.Precursor': unlocked('research_mod_shield_pre')},
        'begin': [['value:RM_ShieldMod.Mission set']],
        'progress': ['value:RM_ShieldMod.Launchers rose'],
        'end': [['value:RM_ShieldMod.Precursor set']],
        'how': (precursor_how('RM_ShieldMod_Done', 'RM_ShieldMod', 'research_mod_shield_pre',
                              "the player's shield hit 50 times by each of 3 kinds of launcher, RM_ShieldMod_Check_Hits")
                + " Each kind of launcher done ($DoneLaunchers) is a step."),
    },
    'plot:x4ep1_mentor_subscription:RM_ShipMod': {
        'values': {'RM_ShipMod.Mission': mentor_value('RM_ShipMod', 'hasmission'),
                   'RM_ShipMod.ItemReceived': mentor_value('RM_ShipMod', '$ReceivedItem'),
                   'RM_ShipMod.Precursor': unlocked('research_mod_ship_pre')},
        'begin': [['value:RM_ShipMod.Mission set']],
        'progress': ['value:RM_ShipMod.ItemReceived set'],
        'end': [['value:RM_ShipMod.Precursor set']],
        'how': (precursor_how('RM_ShipMod_Delivered', 'RM_ShipMod', 'research_mod_ship_pre',
                              'inv_nanite_fabricator delivered to Boso')
                + " The mission is made by the instantiated RM_ShipMod_StartMission (hasmission of RM_ShipMod is read); "
                  "the fabricator from the contact ($ReceivedItem) is its step."),
    },
    'plot:x4ep1_mentor_subscription:RM_WeaponMod': {
        'values': {'RM_WeaponMod.Mission': mentor_value('RM_WeaponMod', 'hasmission'),
                   'RM_WeaponMod.ItemDropped': mentor_value('RM_WeaponMod', '$InventoryDropped'),
                   'RM_WeaponMod.Precursor': unlocked('research_mod_weapon_pre')},
        'begin': [['value:RM_WeaponMod.Mission set']],
        'progress': ['value:RM_WeaponMod.ItemDropped set'],
        'end': [['value:RM_WeaponMod.Precursor set']],
        'how': (precursor_how('RM_WeaponMod_Delivered', 'RM_WeaponMod', 'research_mod_weapon_pre',
                              'inv_charged_particle_regulator delivered to Boso')
                + " The mission is made by the instantiated RM_WeaponMod_StartMission (hasmission of RM_WeaponMod is "
                  "read); the regulator dropped by a lockbox of the cache ($InventoryDropped) is its step. Every lockbox "
                  "destroyed before that fails the mission (RM_WeaponMod_Lockboxes_Destroyed) and suspends it for 2 min: "
                  "it comes back while the research runs, so it is no end."),
    },
    'plot:x4ep1_mentor_subscription:RM_SETA': {
        'values': {'RM_SETA.Mission': mentor_value('RM_SETA', 'hasmission'),
                   'RM_SETA.Precursor': unlocked('research_seta_pre')},
        'begin': [['value:RM_SETA.Mission set']],
        'end': [['value:RM_SETA.Precursor set']],
        'how': (precursor_how('RM_SETA_Delivered', 'RM_SETA', 'research_seta_pre',
                              'inv_damagedsingularityengine, inv_programmablefieldarray and inv_fluxcapacitor delivered '
                              'to Boso')
                + " The mission is made by the instantiated RM_SETA_StartMission (hasmission of RM_SETA is read). An "
                  "inv_timewarp in the player's inventory when RM_SETA runs researches research_seta at once: no "
                  "mission and no end."),
    },
    'plot:x4ep1_mentor_subscription:RM_Warp_HQ': {
        'values': {'RM_Warp_HQ.Researched': unlocked('research_warp_hq_01')},
        'begin': [['RM_Warp_HQ_Intro_Talkto complete']],
        'taken': [['RM_Warp_HQ_Intro_Conv_Next_Section complete']],
        'progress': ['value:RM_Warp_HQ.Researched set', 'RM_Warp_HQ_Beacon_Launched complete'],
        'end': [['RM_Warp_HQ_Select_Beacon_Selected complete']],
        'how': ("RM_Warp_HQ_Select_Beacon_Selected (the beacon confirmed in Boso's talk: "
                "Warp_HQ_Conv_Handler_Beacon_Selected warps the HQ to it) removes the mission (no type: X4 records no "
                "completion, and no other cue ends it) and stays complete: the end. Boso's lines make the mission "
                "(RM_Warp_HQ_Intro_Talkto), the HQ warp choice in his talk takes it (RM_Warp_HQ_Intro_Conv_Next_Section); "
                "the research research_warp_hq_01 and a beacon launched in the HQ's sector are its steps."),
    },
}
