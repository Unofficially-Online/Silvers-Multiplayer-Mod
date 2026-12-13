"""Scenarios of the feature matrix (tools/dev/feature_matrix.py) that tools/dev/action_tests.py does not have.

They are registered into the action_tests module of the tree under test (an older release's tree included), so they use
only replay ops that every tree of December 2026 has: ai_dock_station, input, seat_look, undock, foot_where, goto_obj.

  dockseat  the pilot chair of a player's own ship while DOCKED and after it UNDOCKED (the owner's 13 Dec reports: player 2
            could not sit; the open Hyperion case: P2 sat while docked, stood up after the undock and every later chair
            click was ignored). Each player docks (player 1 at a station of another cluster: the players far apart),
            gets up by the get-up key, sits down by the seat's look and click (op seat_look, twice when X4's own pilot took
            the chair back after the stand-up: X4's rule for player 1 too), gets up and sits again while docked, undocks
            while seated, then gets up in space and sits down again. Checked from each player's own client log: X4's own
            answers (foot_where: occupied, container, docked) after every step.
"""
import re

GET_UP = 0x115            # INPUT_ACTION_GET_UP


def register(at):
    """Adds this file's scenarios to an action_tests module `at` (any tree's)."""
    Rooms = at.Rooms

    def where(c, name):
        row = at.last_answer(c, name, 'player=')
        return dict(re.findall(r'(\w+)=(\S+)', row['text'])) if row else None

    class DockSeat:
        __doc__ = __doc__.split('dockseat', 1)[1].strip()
        name = 'dockseat'
        minutes = 12
        marks = ('sat', 'sat2', 'flying', 'sat3')
        sets = ('native_gate_battle_engage=false',)
        LIMIT = 21000
        STATION, AWAY = Rooms.STATION, Rooms.AWAY

        @staticmethod
        def options(s):
            s.add_argument('--together', dest='apart', action='store_false',
                           help='both players dock at the same station (default: player 1 at a station of another cluster)')
            s.add_argument('--undock-wait', type=int, default=900, help='ticks after the undock before the stand-up in space')
            s.add_argument('--via', choices=('auto', 'menu'), default='auto',
                           help="auto: the seat's look + click, then the interact menu as a fallback; menu: ONLY the interact "
                           "menu's 'Take Command of Ship' (op seat_menu)")
            s.add_argument('--input', action='store_true',
                           help="REAL INPUT kind: the seat look only aims (rig op fm_aim), the click is a left click into the "
                           "client's window at the crosshair (tools/dev/fm_input_driver.py); no interact-menu fallback")

        @staticmethod
        def sit_input(tag):
            # aim (twice: the first look often starts from a pose that sees nothing), the window click; once more for X4's
            # own pilot who may hold the chair after the stand-up (the first click sends it away, as for player 1)
            steps = []
            for n in ('a', 'b'):
                steps += [(tag + '_on' + n, 'op', 'fm_aim', True), (tag + '_' + n, 'until', '^seat_look result=', 'seat_look', 1500),
                          (tag + '_off' + n, 'op', 'fm_aim', False), ('fmrq_wclick_' + tag + n, 'op', 'foot_where'),
                          (tag + '_' + n + '_wait', 'wait', 240)]
            return steps

        @staticmethod
        def sit(tag):
            # The seat's look and click twice (the second when the first found no seat, or only sent X4's own pilot
            # away: X4's rule for player 1 too), then the interact menu's "Take Command of Ship" twice (op seat_menu, as
            # getupkey does). Seated already, each later step does nothing. The report says which way seated the player.
            return [(tag + '_a', 'until', '^seat_look result=', 'seat_look', 1800), (tag + '_a_wait', 'wait', 120),
                    (tag + '_b', 'until', '^seat_look result=', 'seat_look', 1200), (tag + '_b_wait', 'wait', 120),
                    # a third look: the click that only sent X4's own pilot out of the chair is followed by the click that
                    # seats (X4's rule for player 1 too; measured 13 Dec: one click, then the menu seated the player)
                    (tag + '_c', 'until', '^seat_look result=', 'seat_look', 900), (tag + '_c_wait', 'wait', 120),
                    (tag + '_byclick', 'op', 'foot_where'),
                    (tag + '_m1', 'op', 'seat_menu'), (tag + '_m1_wait', 'wait', 300),
                    (tag + '_m2', 'op', 'seat_menu'), (tag + '_m2_wait', 'wait', 300)]

        @staticmethod
        def sit_menu(tag):
            return [(tag + '_m1', 'op', 'seat_menu'), (tag + '_m1_wait', 'wait', 300),
                    (tag + '_m2', 'op', 'seat_menu'), (tag + '_m2_wait', 'wait', 300)]

        @staticmethod
        def chain(k, a):
            away = getattr(a, 'apart', True) and k == 1
            sit = DockSeat.sit_input if getattr(a, 'input', False) else DockSeat.sit_menu if getattr(a, 'via', 'auto') == 'menu' else DockSeat.sit
            first = [('away', 'op', 'goto_obj', DockSeat.AWAY, 3000), ('arrived', 'poll', '^sector=cluster_08', 5, 600, 'place')] if away else [('hold', 'wait', 300)]
            return first + [
                ('dock', 'until', '^docked', 'ai_dock_station', DockSeat.AWAY if away else DockSeat.STATION, 9000),
                ('settle', 'wait', 200),
                ('seat0', 'op', 'foot_where'),
                ('up', 'op', 'input', 'action', GET_UP, 0), ('up_wait', 'wait', 240), ('stood', 'op', 'foot_where'),
            ] + sit('sit') + [
                ('sat', 'op', 'foot_where'),
                ('up2', 'op', 'input', 'action', GET_UP, 0), ('up2_wait', 'wait', 240), ('stood2', 'op', 'foot_where'),
            ] + sit('sit2') + [
                ('sat2', 'op', 'foot_where'),
                ('undock', 'op', 'undock'), ('undock_wait', 'wait', getattr(a, 'undock_wait', 1500)), ('flying', 'op', 'foot_where'),
                ('up3', 'op', 'input', 'action', GET_UP, 0), ('up3_wait', 'wait', 240), ('stood3', 'op', 'foot_where'),
            ] + sit('sit3') + [
                ('sat3', 'op', 'foot_where'),
            ]

        @staticmethod
        def watch(a):
            return []

        @staticmethod
        def plan(a):
            kit = [(30, 'dock_kit', k) for k in at.PLAYERS]
            return [kit + [(60 + 30 * (k - 1), 'chain', DockSeat.LIMIT, DockSeat.chain(k, a))] for k in at.PLAYERS]

        @staticmethod
        def report(check, clients, a):
            for k in at.PLAYERS:
                c = clients[k]
                w = {n: where(c, n) for n in ('seat0', 'stood', 'sat', 'stood2', 'sat2', 'flying', 'stood3', 'sat3')}

                def occ(n):
                    return w[n].get('occupied') if w[n] else None

                def text(n):
                    return ' '.join('%s=%s' % (x, w[n].get(x)) for x in ('occupied', 'container', 'controlled', 'docked')) if w[n] else at.shown(c, n)

                def looks(tag):
                    rows = [at.last_answer(c, tag + s, 'seat_look result=') for s in ('_a', '_b', '_c')]
                    menus = [at.last_answer(c, tag + s, 'seat_menu result=') for s in ('_m1', '_m2')]
                    if getattr(a, 'input', False):
                        menus = [at.last_answer(c, 'fmrq_wclick_' + tag + s, 'player=') for s in ('a', 'b')]
                    return ' / '.join([r['text'][:140] if r else '-' for r in rows] + [m['text'][:100] if m else '-' for m in menus])
                docked = at.last_answer(c, 'dock', 'docked')
                check('docked', bool(docked), 'player %d docked: %s' % (k, 'tick %d' % docked['tick'] if docked else at.shown(c, 'dock')))
                check('seated0', occ('seat0') not in (None, '0'), 'player %d seated after the dock: %s' % (k, text('seat0')))
                check('stood', occ('stood') == '0', 'player %d up by the key (docked): %s' % (k, text('stood')))
                check('sat', occ('sat') not in (None, '0'), 'player %d sat by the chair (docked): %s; %s' % (k, text('sat'), looks('sit')))
                check('stood2', occ('stood2') == '0', 'player %d up again (docked): %s' % (k, text('stood2')))
                check('sat2', occ('sat2') not in (None, '0'), 'player %d sat again (docked): %s; %s' % (k, text('sat2'), looks('sit2')))
                fly = w['flying'] or {}
                check('undocked', bool(fly) and fly.get('docked', '0') in ('0', 'false', 'nil', '-') and occ('flying') not in (None, '0'),
                      'player %d undocked, still seated: %s' % (k, text('flying')))
                check('stood3', occ('stood3') == '0', 'player %d up in space after the undock: %s' % (k, text('stood3')))
                check('sat3', occ('sat3') not in (None, '0'), 'player %d sat in space after the undock: %s; %s' % (k, text('sat3'), looks('sit3')))
                if not getattr(a, 'input', False) and getattr(a, 'via', 'auto') == 'auto':
                    # the chair's own look + click, before the interact menu's 'Take Command of Ship' could seat the player
                    for tag, sat in (('sit', 'sat'), ('sit2', 'sat2'), ('sit3', 'sat3')):
                        byclick = where(c, tag + '_byclick')
                        check(sat + '_click', bool(byclick) and byclick.get('occupied') not in (None, '0'),
                              'player %d seated by the chair\'s look + click (no menu) at %s: %s' % (
                                  k, sat, ' '.join('%s=%s' % (x, byclick.get(x)) for x in ('occupied', 'container', 'docked')) if byclick else at.shown(c, tag + '_byclick')))

    at.SCENARIOS[DockSeat.name] = DockSeat

    OnFootTalk = at.OnFootTalk

    class TalkInput(OnFootTalk):
        """REAL INPUT talk: each player (one after the other) walks to the dock's transporter, rides to the room (default
        Trader's Corner), walks up to a person and aims at it by the rig (person_talk 'aim'); then a LEFT CLICK INTO ITS
        WINDOW at the crosshair starts the conversation (tools/dev/fm_input_driver.py), and the NUMBER KEY 1 on the real
        keyboard picks the first choice (a trader: 'Show me your wares', the wares menu opens). Checked from the player's
        own client log: X4's talk asked (UI_TALK result=asked), the conversation that player's, the wares menu shown."""
        name = 'talkinput'
        minutes = 12

        @staticmethod
        def options(s):
            OnFootTalk.options(s)
            s.set_defaults(room='Trader', metres=15.0, aim_only=True)

        @staticmethod
        def chain(k, a):
            a.aim_only = True
            steps = list(OnFootTalk.chain(k, a))
            cut = next(i for i, st in enumerate(steps) if st[0] == 'talk') + 1
            return steps[:cut] + [
                ('talk_wait', 'wait', 30),
                ('fmrq_wclick_talk', 'op', 'conversation_look'), ('click_wait', 'wait', 180),
                ('talked', 'op', 'conversation_look'),
                ('fmrq_key1_choice', 'op', 'conversation_look'), ('key_wait', 'wait', 240),
                ('after_key', 'op', 'conversation_look'),
                ('wares', 'op', 'menu_look', 'InventoryTraderMenu'),
                ('bye', 'op', 'conv_cancel'), ('bye_wait', 'wait', 60), ('bye_look', 'op', 'conversation_look'),
                ('wares_close', 'op', 'menu_close', 'InventoryTraderMenu'), ('close_wait', 'wait', 60),
            ]

        @staticmethod
        def plan(a):
            a.aim_only = True
            return OnFootTalk.plan(a)

        @staticmethod
        def report(check, clients, a):
            a.aim_only = True
            OnFootTalk.report(check, clients, a)
            for k in TalkInput.who(a):
                c = clients[k]
                talks = [t for t in c.get('talks', []) if ' result=' in t]
                check('talk', any(' result=asked' in t for t in talks), "player %d: the window click at the crosshair was X4's talk: %s" % (
                    k, '; '.join(talks[-3:]) or 'no UI_TALK row'))
                owned = next((r for r in reversed(c['steps'].get('talked', [])) if r['ok'] and (' owner=%d ' % k) in ' ' + r['text']), None)
                check('talked', bool(owned), "player %d: the conversation is this player's: %s" % (k, owned['text'][:200] if owned else at.shown(c, 'talked')))
                wares = at.last_answer(c, 'wares')
                check('key_choice', bool(wares) and 'shown=true' in wares['text'],
                      "player %d: number key 1 picked the first choice, the wares menu shown: %s; after the key: %s" % (
                          k, wares['text'][:160] if wares else at.shown(c, 'wares'), at.shown(c, 'after_key', 120)))

    at.SCENARIOS[TalkInput.name] = TalkInput
    return [DockSeat.name, TalkInput.name]
