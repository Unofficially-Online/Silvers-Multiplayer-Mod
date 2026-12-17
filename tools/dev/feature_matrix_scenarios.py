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
            # aim, the window click; again for X4's own pilot who may hold the chair after the stand-up (the first click
            # sends it away, as for player 1: TWO clicks on the seat), a third time when a look did not aim. The aim is the
            # closing search of fm_rig_aim.lua (rig_patch); seated already, a look ends at once ('result=seated').
            steps = []
            for n, ticks in (('a', 2000), ('b', 1500), ('c', 1200)):
                steps += [(tag + '_on' + n, 'op', 'fm_aim', True), (tag + '_' + n, 'until', '^seat_look result=', 'seat_look', ticks),
                          (tag + '_off' + n, 'op', 'fm_aim', False), ('fmrq_wclick_' + tag + n, 'op', 'foot_where'),
                          (tag + '_' + n + '_wait', 'wait', 240)]
            return steps

        @staticmethod
        def sit(tag):
            # The seat's look and click twice (the second when the first found no seat, or only sent X4's own pilot
            # away: X4's rule for player 1 too), then the interact menu's "Take Command of Ship" twice (op seat_menu, as
            # getupkey does). Seated already, each later step does nothing. The report says which way seated the player.
            return [(tag + '_a', 'until', '^seat_look result=', 'seat_look', 2100), (tag + '_a_wait', 'wait', 120),
                    (tag + '_b', 'until', '^seat_look result=', 'seat_look', 1500), (tag + '_b_wait', 'wait', 120),
                    # a third look: the click that only sent X4's own pilot out of the chair is followed by the click that
                    # seats (X4's rule for player 1 too; measured 13 Dec: one click, then the menu seated the player)
                    (tag + '_c', 'until', '^seat_look result=', 'seat_look', 1200), (tag + '_c_wait', 'wait', 120),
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
                        menus = [at.last_answer(c, 'fmrq_wclick_' + tag + s, 'player=') for s in ('a', 'b', 'c')]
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

    class ApDock:
        """X4's autopilot after an undocking (the owner's 13 Dec report on 0.26.5.9: player 2's autopilot "doesn't work":
        Shift+A engaged it, the ship neither turned nor moved, the player pressed Shift+A again). Each player docks
        (player 1 at a station of another cluster: the players far apart), undocks seated and flies a course by its
        autopilot (leg 'a': a place 20 km off its ship, the map's / a mission's course to a point, then Shift+A = X4's ToggleAutoPilot); then gets up in space, sits down again (the seat after the undock)
        and flies a second course the same way (leg 'b'). Checked per leg from each player's own client log: the
        autopilot engaged, still on after the flight, and the ship nearer the place by a kilometre or more (X4's own
        answers: IsAutoPilotActive, the ship's position in its sector, its pilot's AI command)."""
        name = 'apdock'
        minutes = 13
        marks = ('a_on', 'a_after', 'sat3', 'b_on', 'b_after')
        sets = ('native_gate_battle_engage=false',)
        LIMIT = 17000
        LEGS = {'a': (15000, 0, 15000), 'b': (-15000, 0, 15000)}
        FLY = 600                     # ticks between the looks of a flight (two looks)

        @staticmethod
        def options(s):
            s.add_argument('--together', dest='apart', action='store_false',
                           help='both players dock at the same station (default: player 1 at a station of another cluster)')
            s.add_argument('--undock-wait', type=int, default=600, help='ticks after the undock before the first course')

        @staticmethod
        def leg(n, fly=None):
            x, y, z = ApDock.LEGS[n]
            fly = fly or ApDock.FLY
            return [(n + '_where', 'op', 'place'),
                    (n + '_plot', 'op', 'guidance_pos', 'own', x, y, z),
                    (n + '_plotted', 'try', '^guidance=[0-9]', 5, 300, 'course_look'),
                    (n + '_before', 'op', 'course_look'), (n + '_wait0', 'wait', 30),
                    (n + '_ap', 'op', 'ap_toggle'),                                  # Shift+A (X4's ToggleAutoPilot)
                    (n + '_on', 'try', 'autopilot=true', 5, 300, 'course_look'),
                    (n + '_fly1', 'wait', fly), (n + '_mid', 'op', 'course_look'), (n + '_midplace', 'op', 'place'),
                    (n + '_fly2', 'wait', fly), (n + '_after', 'op', 'course_look'), (n + '_afterplace', 'op', 'place'),
                    (n + '_stop', 'op', 'ap_stop'), (n + '_end', 'op', 'guidance_end'), (n + '_endwait', 'wait', 60)]

        @staticmethod
        def chain(k, a):
            away = getattr(a, 'apart', True) and k == 1
            first = [('away', 'op', 'goto_obj', DockSeat.AWAY, 3000), ('arrived', 'poll', '^sector=cluster_08', 5, 600, 'place')] if away else [('hold', 'wait', 300)]
            return first + [
                ('dock', 'until', '^docked', 'ai_dock_station', DockSeat.AWAY if away else DockSeat.STATION, 9000),
                ('settle', 'wait', 200),
                ('seat0', 'op', 'foot_where'),
                ('undock', 'op', 'undock'), ('undock_wait', 'wait', getattr(a, 'undock_wait', 600)), ('flying', 'op', 'foot_where'),
            ] + ApDock.leg('a') + [
                ('up3', 'op', 'input', 'action', GET_UP, 0), ('up3_wait', 'wait', 240), ('stood3', 'op', 'foot_where'),
            ] + DockSeat.sit('sit3') + [
                ('sat3', 'op', 'foot_where'),
            ] + ApDock.leg('b')

        @staticmethod
        def watch(a):
            return []

        @staticmethod
        def plan(a):
            kit = [(30, 'dock_kit', k) for k in at.PLAYERS]
            return [kit + [(60 + 30 * (k - 1), 'chain', ApDock.LIMIT, ApDock.chain(k, a))] for k in at.PLAYERS]

        @staticmethod
        def report(check, clients, a):
            for k in at.PLAYERS:
                c = clients[k]
                w = {n: where(c, n) for n in ('seat0', 'flying', 'sat3')}

                def occ(n):
                    return w[n].get('occupied') if w[n] else None
                check('seated0', occ('seat0') not in (None, '0'), 'player %d seated after the dock: %s' % (k, at.shown(c, 'seat0', 160)))
                check('undocked', occ('flying') not in (None, '0') and (w['flying'] or {}).get('docked', '0') in ('0', 'false', 'nil', '-'),
                      'player %d undocked, seated: %s' % (k, at.shown(c, 'flying', 160)))
                check('sat3', occ('sat3') not in (None, '0'), 'player %d sat in space after the undock: %s' % (k, at.shown(c, 'sat3', 160)))
                ApDock.check_legs(check, c, k, ApDock.FLY)

        @staticmethod
        def check_legs(check, c, k, fly, legs=('a', 'b')):
            def dist(row):
                m = re.search(r'distance=(\d+)', row['text']) if row else None
                return int(m.group(1)) if m else None
            for n in legs:
                # course_look's answer begins with 'guidance=' and ends with 'autopilot=true|false'
                on, mid, after = (at.last_answer(c, n + s, 'guidance=') for s in ('_on', '_mid', '_after'))
                before = at.last_answer(c, n + '_before', 'guidance=')
                check(n + '_on', bool(on) and 'autopilot=true' in on['text'],
                      'player %d leg %s: Shift+A engaged the autopilot: %s' % (k, n, on['text'][:160] if on else at.shown(c, n + '_on')))
                d0, d1, dm = dist(before), dist(after), dist(mid)
                # X4 ends the autopilot and the course by itself within about a kilometre of the place (its arrival)
                arrived = [r for r in (mid, after) if r and 'autopilot=false' in r['text'] and (dist(r) or 99999) < 2000]
                check(n + '_kept', bool(after) and ('autopilot=true' in after['text'] or bool(arrived)),
                      'player %d leg %s: on until it arrived or still on after %d ticks: %s / %s' % (
                          k, n, 2 * fly, mid['text'][:120] if mid else '-', after['text'][:120] if after else at.shown(c, n + '_after')))
                check(n + '_flies', d0 is not None and d1 is not None and d1 <= d0 - 1000,
                      'player %d leg %s: %s m from the place before, %s m midway, %s m after' % (k, n, d0, dm, d1))
                for p in ('_where', '_midplace', '_afterplace'):
                    row = at.last_answer(c, n + p, 'sector=')
                    check.note(n + p, 'player %d: %s' % (k, row['text'][:220] if row else at.shown(c, n + p)))

    at.SCENARIOS[ApDock.name] = ApDock

    class ApDocked:
        """X4's autopilot started WHILE DOCKED on a pad (the owner's hand test of 13 Dec, exp1: player 2 in its own S
        ship docked on a station pad set a course and pressed Shift+A twice; the autopilot stayed engaged until its own
        presses stopped it, no refusal, the ship never moved). Player 1 is the reference (X4's own player): plain X4's
        move.autopilot ends at once for a docked ship (the computer's line 10002/923 'This ship is docked. Unable to
        activate autopilot.', its notification, stop_player_autopilot without the disengaged line). Each player docks
        seated (player 1 at a station of another cluster), plots a course 20 km off, presses Shift+A docked (player 1
        first; player 2 from session tick --press2 on, alone), looks at once, after 60 and after 600 ticks (autopilot
        on/off, the ship's place), presses Shift+A again if it is still on (as the owner did), then undocks and flies the
        course by Shift+A (leg 'a'). The verdict is parity: player 2's answers as player 1's."""
        name = 'apdocked'
        minutes = 10
        marks = ('d_on', 'd_off', 'd_stay', 'refused', 'a_on', 'a_after')
        sets = ('native_gate_battle_engage=false',)
        LIMIT = 11000
        PRESS2 = 2600       # c1 (13 Dec): player 2 docked and seated by ~2100, player 1 done with its docked press by ~1900

        @staticmethod
        def options(s):
            s.add_argument('--together', dest='apart', action='store_false',
                           help='both players dock at the same station (default: player 1 at a station of another cluster)')
            s.add_argument('--press2', type=int, default=ApDocked.PRESS2, help='session tick from which player 2 presses (player 1 alone before)')
            s.add_argument('--undock-wait', type=int, default=600, help='ticks after the undock before the course')

        @staticmethod
        def chain(k, a):
            away = getattr(a, 'apart', True) and k == 1
            first = [('away', 'op', 'goto_obj', DockSeat.AWAY, 3000), ('arrived', 'poll', '^sector=cluster_08', 5, 600, 'place')] if away else [('hold', 'wait', 300)]
            x, y, z = ApDock.LEGS['a']
            turn = [] if k == 1 else [('turn', 'poll', 'reached', 1, ApDocked.LIMIT, 'tick_at', getattr(a, 'press2', ApDocked.PRESS2))]
            return first + [
                ('dock', 'until', '^docked', 'ai_dock_station', DockSeat.AWAY if away else DockSeat.STATION, 9000),
                ('settle', 'wait', 200), ('seat0', 'op', 'foot_where'),
            ] + turn + [
                ('d_where', 'op', 'place'),
                ('d_plot', 'op', 'guidance_pos', 'own', x, y, z),
                ('d_plotted', 'try', '^guidance=[0-9]', 5, 300, 'course_look'),
                ('d_before', 'op', 'course_look'), ('d_wait0', 'wait', 30),
                ('d_ap', 'op', 'ap_toggle'),                                   # Shift+A docked (X4's ToggleAutoPilot)
                ('d_now', 'op', 'course_look'), ('d_wait1', 'wait', 60),
                ('d_on', 'op', 'course_look'), ('d_wait2', 'wait', 540),
                ('d_late', 'op', 'course_look'), ('d_lateplace', 'op', 'place'), ('d_seat', 'op', 'foot_where'),
                ('d_stop', 'op', 'ap_stop'),                                   # still on: off before the undock ('d_end', 'op', 'guidance_end'), ('d_endwait', 'wait', 60),
                ('undock', 'op', 'undock'), ('undocked', 'poll', 'docked=false', 30, 1500, 'foot_where'),
                ('undock_wait', 'wait', getattr(a, 'undock_wait', 600)), ('flying', 'op', 'foot_where'),
            ] + ApDock.leg('a')

        @staticmethod
        def watch(a):
            return []

        @staticmethod
        def plan(a):
            return [[(60 + 30 * (k - 1), 'chain', ApDocked.LIMIT, ApDocked.chain(k, a))] for k in at.PLAYERS]

        @staticmethod
        def report(check, clients, a):
            def dist(row):
                m = re.search(r'distance=(\d+)', row['text']) if row else None
                return int(m.group(1)) if m else None
            answers = {}
            for k in at.PLAYERS:
                c = clients[k]
                check.note('docked', 'player %d seated and docked before the press: %s' % (k, at.shown(c, 'seat0', 160)))
                before, now, on, late = (at.last_answer(c, n, 'guidance=') for n in ('d_before', 'd_now', 'd_on', 'd_late'))
                state = tuple(('autopilot=true' in r['text']) if r else None for r in (now, on, late))
                answers[k] = state
                check.note('d_on', 'player %d docked Shift+A: at once %s / after 60 ticks %s / after 600 ticks %s' % (
                    k, now['text'][-60:] if now else at.shown(c, 'd_now'), on['text'][-60:] if on else '-', late['text'][-60:] if late else '-'))
                check('d_off', state[1] is False, 'player %d: the autopilot off again within 60 ticks of a docked start (X4\'s move.autopilot: a docked ship ends it): %s' % (
                    k, on['text'][:160] if on else at.shown(c, 'd_on')))
                d0, d1 = dist(before), dist(late)
                check('d_stay', d0 is not None and d1 is not None and abs(d0 - d1) < 200, 'player %d: the docked ship stayed (%s m from the place before, %s m after 600 ticks)' % (k, d0, d1))
                lines = [ln for t, ln in c.get('ap_speech', [])]
                check('refused', '10002:923' in lines, 'player %d\'s client: the docked refusal line 923 (autopilot lines heard: %s)' % (k, ','.join(lines[:12]) or 'none'))
                for n in ('d_where', 'd_lateplace'):
                    row = at.last_answer(c, n, 'sector=')
                    check.note(n, 'player %d: %s' % (k, row['text'][:200] if row else at.shown(c, n)))
                undocked = at.last_answer(c, 'undocked')
                check('undocked', bool(undocked) and 'docked=false' in undocked['text'], 'player %d undocked: %s' % (k, at.shown(c, 'undocked', 120)))
            if 1 in answers and len(answers) > 1:
                same = answers[1][1] is not None and all(answers[k] == answers[1] for k in answers)
                check('parity', same, 'docked Shift+A, autopilot on (at once, +60, +600 ticks) per player: %s' % (
                    ', '.join('p%d=%s' % (k, answers[k]) for k in sorted(answers))))
            for k in at.PLAYERS:
                ApDock.check_legs(check, clients[k], k, ApDock.FLY, ('a',))

    at.SCENARIOS[ApDocked.name] = ApDocked

    class ApDSave:
        """Leg 1 of 'a save made docked resumes docked' (the owner's rule; ap-13, 13 Dec: the owner's continued game had
        player 2's ship, saved seated and docked on a station pad, NOT docked for X4 after the continue). Each player docks
        its ship on a pad seated (player 1 at a station of another cluster) and stays; the session saves every --dsave-every
        minutes (RUN/saves/c<K>-t<TICK>.xml.gz with its sidecar): the newest save is the continue's input (leg 2, apdresume).
        --foot2: player 2 stands up after the docking and stays on foot in its docked ship (the variant)."""
        name = 'apdsave'
        minutes = 5
        marks = ('docked',)
        sets = ('native_gate_battle_engage=false',)
        LIMIT = 9000

        @staticmethod
        def options(s):
            s.add_argument('--together', dest='apart', action='store_false', help='both players dock at the same station')
            s.add_argument('--dsave-every', dest='dsave_every', type=float, default=1.0, help='minutes between the periodic saves')
            s.add_argument('--foot2', action='store_true', help='player 2 stands up after its docking and stays on foot')
            s.add_argument('--stations', nargs=2, metavar='SAVED', help="the station each player docks at (saved IDs; a session's "
                           'own save: no flight to another cluster first)')

        @staticmethod
        def overlay_args(a):
            return ['--save-every', str(getattr(a, 'dsave_every', 1.0))]

        @staticmethod
        def finish_overlay(a, overlay):
            """The plan stays in this overlay's config only: the recipe the saves carry (the continue's) is the session's own."""
            import json
            import journal_replay
            recipe_path = overlay / 'play-recipe.json'
            recipe = json.loads(recipe_path.read_text(encoding='utf-8'))
            recipe['set'] = [x for x in recipe.get('set') or [] if not str(x).startswith('native_gate_ui_replay_script=')]
            recipe_path.write_text(json.dumps(recipe, indent=1, sort_keys=True) + '\n', encoding='utf-8')
            journal_replay.write_manifest(overlay)

        @staticmethod
        def chain(k, a):
            given = getattr(a, 'stations', None)
            away = getattr(a, 'apart', True) and k == 1 and not given
            first = [('away', 'op', 'goto_obj', DockSeat.AWAY, 3000), ('arrived', 'poll', '^sector=cluster_08', 5, 600, 'place')] if away else [('hold', 'wait', 300)]
            station = given[k - 1] if given else DockSeat.AWAY if away else DockSeat.STATION
            foot = [('up', 'op', 'input', 'action', 0x115, 0), ('up_wait', 'wait', 150), ('stood', 'op', 'foot_where')] if k == 2 and getattr(a, 'foot2', False) else []
            return first + [
                ('dock', 'until', '^docked', 'ai_dock_station', station, 9000),
                ('settle', 'wait', 200), ('seat0', 'op', 'foot_where'), ('d_look', 'op', 'dock_look'), ('d_where', 'op', 'place'),
                ('d_menu', 'op', 'menu_look', 'DockedMenu'),
            ] + foot + [('stay', 'wait', ApDSave.LIMIT - 1500)]

        @staticmethod
        def watch(a):
            return []

        @staticmethod
        def plan(a):
            return [[(60 + 30 * (k - 1), 'chain', ApDSave.LIMIT, ApDSave.chain(k, a))] for k in at.PLAYERS]

        @staticmethod
        def report(check, clients, a):
            for k in at.PLAYERS:
                c = clients[k]
                seat, look = at.last_answer(c, 'seat0'), at.last_answer(c, 'd_look', 'dock_look')
                check('docked', bool(seat) and 'docked=true' in seat['text'] and bool(look) and 'isdocked=true' in look['text'],
                      'player %d docked before the saves: %s | %s' % (k, seat['text'][:200] if seat else at.shown(c, 'seat0'), look['text'] if look else at.shown(c, 'd_look')))
                for n in ('d_where', 'd_menu', 'stood'):
                    if c['steps'].get(n):
                        check.note(n, 'player %d: %s' % (k, at.shown(c, n, 200)))

    at.SCENARIOS[ApDSave.name] = ApDSave

    class ApDResume:
        """Leg 2 of 'a save made docked resumes docked' (ap-13): the session continued (x4ls continue) from leg 1's save, in
        which both players sat in ships docked on pads. Per player at the start: docked for X4 (dock_look: the ship's
        parent class and docking bay, X4's isdocked; foot_where; X4's own docked menu), X4's Shift+A on the docked ship (a
        silent no-op: move.autopilot's IsDocked), the stand-up and the sit-down again, then the undocking and a flight by
        the autopilot. Verdict: every player resumes docked, and parity with player 1."""
        name = 'apdresume'
        minutes = 6
        marks = ('r_docked', 'r_menu_own', 'd_off', 'd_stay', 'undocked', 'parity')
        sets = ('native_gate_battle_engage=false',)
        LIMIT = 10000

        @staticmethod
        def options(s):
            s.add_argument('--undock-wait', type=int, default=600, help='ticks after the undock before the course')

        @staticmethod
        def chain(k, a):
            x, y, z = ApDock.LEGS['a']
            return [
                ('r_where', 'op', 'foot_where'), ('r_look', 'op', 'dock_look'), ('r_place', 'op', 'place'),
                ('r_menu', 'op', 'menu_look', 'DockedMenu'), ('r_shown', 'op', 'menus_shown'),
                ('r_wait', 'wait', 300), ('r_look2', 'op', 'dock_look'), ('r_menu2', 'op', 'menu_look', 'DockedMenu'),
                ('d_plot', 'op', 'guidance_pos', 'own', x, y, z),
                ('d_plotted', 'try', '^guidance=[0-9]', 5, 300, 'course_look'),
                ('d_before', 'op', 'course_look'), ('d_wait0', 'wait', 30),
                ('d_ap', 'op', 'ap_toggle'),
                ('d_now', 'op', 'course_look'), ('d_wait1', 'wait', 60),
                ('d_on', 'op', 'course_look'), ('d_wait2', 'wait', 300),
                ('d_late', 'op', 'course_look'), ('d_lateplace', 'op', 'place'),
                ('d_stop', 'op', 'ap_stop'), ('d_stopwait', 'wait', 60),
                ('up', 'op', 'input', 'action', 0x115, 0), ('up_wait', 'wait', 200), ('stood', 'op', 'foot_where'), ('stood_look', 'op', 'dock_look'),
                ('sit', 'op', 'seat_menu'), ('sit_wait', 'wait', 200), ('sat', 'op', 'foot_where'), ('sat_menu', 'op', 'menu_look', 'DockedMenu'),
                ('undock', 'op', 'undock'), ('undocked', 'poll', 'docked=false', 30, 1500, 'foot_where'), ('u_look', 'op', 'dock_look'),
                ('undock_wait', 'wait', getattr(a, 'undock_wait', 600)), ('flying', 'op', 'foot_where'),
            ] + ApDock.leg('a')

        @staticmethod
        def watch(a):
            return []

        @staticmethod
        def plan(a):
            return [[(60 + 30 * (k - 1), 'chain', ApDResume.LIMIT, ApDResume.chain(k, a))] for k in at.PLAYERS]

        @staticmethod
        def report(check, clients, a):
            def field(row, key):
                m = re.search(r'\b%s=(\S+)' % key, row['text']) if row else None
                return m.group(1) if m else None
            answers = {}
            for k in at.PLAYERS:
                c = clients[k]
                where, look, menu = at.last_answer(c, 'r_where'), at.last_answer(c, 'r_look', 'dock_look'), at.last_answer(c, 'r_menu')
                for n in ('r_where', 'r_look', 'r_place', 'r_menu', 'r_shown', 'r_look2', 'r_menu2', 'stood', 'stood_look', 'sat', 'sat_menu', 'u_look'):
                    check.note(n, 'player %d: %s' % (k, at.shown(c, n, 220)))
                parent = (field(look, 'parent') or '').split(':')[-1]
                docked = field(look, 'isdocked') == 'true' and field(where, 'docked') == 'true'
                check('r_docked', docked and parent == 'dockingbay',
                      'player %d: the ship saved docked is docked for X4 after the continue (isdocked, foot_where docked=, parent class '
                      'dockingbay): %s | %s' % (k, look['text'] if look else at.shown(c, 'r_look'), where['text'][:200] if where else at.shown(c, 'r_where')))
                # X4's dock menu after the continue is open for the player's OWN ship (ap-15: on a client of slot 2..N it was
                # opened for player 1's until the slot stood up and sat again; the client's UI_LOAD_RESHOW asks it again)
                check('r_menu_own', bool(menu) and 'own=true' in menu['text'],
                      "player %d: the docked menu after the continue is for the player's own ship: %s" % (k, at.shown(c, 'r_menu', 200)))
                now, on, late = (at.last_answer(c, n, 'guidance=') for n in ('d_now', 'd_on', 'd_late'))
                state = tuple(('autopilot=true' in r['text']) if r else None for r in (now, on, late))
                check('d_off', state[1] is False, 'player %d: docked Shift+A off within 60 ticks (X4: a docked ship ends it): %s' % (
                    k, state))
                d0 = re.search(r'distance=(\d+)', at.last_answer(c, 'd_before', 'guidance=')['text']) if at.last_answer(c, 'd_before', 'guidance=') else None
                d1 = re.search(r'distance=(\d+)', late['text']) if late else None
                check('d_stay', bool(d0 and d1) and abs(int(d0.group(1)) - int(d1.group(1))) < 200, 'player %d: the docked ship stayed (%s -> %s m)' % (
                    k, d0 and d0.group(1), d1 and d1.group(1)))
                undocked = at.last_answer(c, 'undocked')
                check('undocked', bool(undocked) and 'docked=false' in undocked['text'], 'player %d undocked: %s' % (k, at.shown(c, 'undocked', 120)))
                answers[k] = (docked, parent, 'shown=true' in (menu['text'] if menu else ''), state)
            if 1 in answers and len(answers) > 1:
                check('parity', all(answers[k] == answers[1] for k in answers), 'per player (docked, parent class, docked menu shown, '
                      'Shift+A on at once/+60/+300): %s' % ', '.join('p%d=%s' % (k, answers[k]) for k in sorted(answers)))
            for k in at.PLAYERS:
                ApDock.check_legs(check, clients[k], k, ApDock.FLY, ('a',))

    at.SCENARIOS[ApDResume.name] = ApDResume

    class ApCrew:
        """X4's autopilot in a CREWED ship after an undocking (the owner's 13 Dec report on 0.26.5.9, apdock's case
        with a ship that has an NPC pilot: player 2's autopilot engaged and the ship neither turned nor moved). The fixture
        elev_ship makes each player a crewed ship (an NPC pilot of its own) on the M pad of the player's own dock area
        (player 1 at a station of another cluster: the players far apart). Each player docks its own ship, gets up, goes
        aboard the crewed ship by the docked menu's Go to Ship and takes its chair by the interact menu ('Take Command of
        Ship'; the first press only sends the NPC pilot out of the chair, X4's rule for player 1 too); gets up (the NPC
        pilot goes back to the chair) and takes the chair again; undocks by the docked menu's own Undock button (the
        owner's way); flies a course to a place 20 km off by Shift+A (leg 'a'); gets up in space, takes the chair again and
        flies a second course (leg 'b'). Checked per leg from each player's own client log as apdock does (engaged, still
        on or arrived, the ship 1 km or more nearer the place); the ship's NPC pilot's AI command noted at every look."""
        name = 'apcrew'
        minutes = 14
        marks = ('sat1', 'sat2', 'flying', 'a_on', 'a_after', 'sat3', 'b_on', 'b_after')
        sets = ('native_gate_battle_engage=false',)
        LIMIT = 19000
        # a crewed M ship on the M pad of the player's own dock area (the docked menu's Go to Ship lists it). A large ship
        # at a pier was tried first (13 Dec 14:06, the second PC): MD's create_ship at a pier dock left it undocked
        # (isdocked false), so neither Go to Ship nor the station's transporter offered it
        MACRO = 'ship_arg_m_frigate_01_a_macro'
        FLY = 900                                   # a crewed frigate turns and charges its travel drive slowly

        @staticmethod
        def options(s):
            s.add_argument('--together', dest='apart', action='store_false',
                           help='both players at the same station (default: player 1 at a station of another cluster)')
            s.add_argument('--crew-macro', default=ApCrew.MACRO, help='the crewed ship (a macro that docks at a pier)')
            s.add_argument('--undock-wait', type=int, default=450, help='ticks after the undock before the first course')

        @staticmethod
        def station(k, a):
            return DockSeat.AWAY if getattr(a, 'apart', True) and k == 1 else DockSeat.STATION

        @staticmethod
        def sit(tag):
            # the interact menu's seat action three times: the first press sends the NPC pilot out of the chair (the
            # player stays on foot), a later one seats the player once the chair is free; seated already: nothing
            return [(tag + '_m1', 'op', 'seat_menu'), (tag + '_m1_wait', 'wait', 300),
                    (tag + '_m2', 'op', 'seat_menu'), (tag + '_m2_wait', 'wait', 300),
                    (tag + '_m3', 'op', 'seat_menu'), (tag + '_m3_wait', 'wait', 240),
                    (tag, 'op', 'foot_where'), (tag + '_place', 'op', 'place')]

        @staticmethod
        def chain(k, a):
            away = getattr(a, 'apart', True) and k == 1
            first = [('away', 'op', 'goto_obj', DockSeat.AWAY, 3000), ('arrived', 'poll', '^sector=cluster_08', 5, 600, 'place')] if away else [('hold', 'wait', 300)]
            ship = 'elev:%d' % k
            return first + [
                ('dock', 'until', '^docked', 'ai_dock_station', ApCrew.station(k, a), 9000),
                ('settle', 'wait', 200),
                ('up0', 'op', 'input', 'action', GET_UP, 0), ('up0_wait', 'wait', 240), ('stood0', 'op', 'foot_where'),
                # the docked menu's Go to Ship onto the crewed ship on the same dock area (opens the menu, then the row);
                # a ship elsewhere at the station: the station's transporter (crew_board) after stepping out backwards
                ('goto_open', 'op', 'goto_ship', ship), ('goto_wait', 'wait', 60),
                ('goto', 'op', 'goto_ship', ship), ('goto_settle', 'wait', 300),
                ('aboard', 'op', 'foot_where'),
            ] + ApCrew.sit('sat1') + [
                ('up1', 'op', 'input', 'action', GET_UP, 0), ('up1_wait', 'wait', 240), ('stood1', 'op', 'foot_where'),
            ] + ApCrew.sit('sat2') + [
                ('undock_ready', 'poll', '^granted', 10, 900, 'undock_check'),
                ('dock_menu', 'op', 'menu_open', 'DockedMenu'), ('dock_menu_wait', 'wait', 60), ('dock_menus', 'op', 'menus_shown'),
                ('undock', 'op', 'menu_call', 'DockedMenu', 'buttonUndock'),          # the docked menu's own Undock (the owner's way)
                ('undocked_menu', 'try', 'docked=false', 30, 900, 'foot_where'),
                ('undock_api', 'op', 'undock'),                                       # only if still docked: X4's UndockPlayerShip
                ('undocked', 'poll', 'docked=false', 30, 1500, 'foot_where'),
                ('undock_wait', 'wait', getattr(a, 'undock_wait', 450)), ('flying', 'op', 'foot_where'), ('flying_place', 'op', 'place'),
            ] + ApDock.leg('a', ApCrew.FLY) + [
                ('up3', 'op', 'input', 'action', GET_UP, 0), ('up3_wait', 'wait', 240), ('stood3', 'op', 'foot_where'),
            ] + ApCrew.sit('sat3') + ApDock.leg('b', ApCrew.FLY)

        @staticmethod
        def watch(a):
            return []

        @staticmethod
        def plan(a):
            macro = getattr(a, 'crew_macro', ApCrew.MACRO)
            # each client makes only its own player's ship (the fixture's UI event reaches every client: one ship each)
            kit = [(30, 'dock_kit', k) for k in at.PLAYERS]
            return [kit + [(40, 'elev_ship', k, ApCrew.station(k, a), macro, 1), (60 + 30 * (k - 1), 'chain', ApCrew.LIMIT, ApCrew.chain(k, a))]
                    for k in at.PLAYERS]

        @staticmethod
        def report(check, clients, a):
            for k in at.PLAYERS:
                c = clients[k]
                w = {n: where(c, n) for n in ('aboard', 'sat1', 'stood1', 'sat2', 'flying', 'sat3')}

                def occ(n):
                    return w[n].get('occupied') if w[n] else None
                board = at.last_answer(c, 'goto')
                check('aboard', bool(board) and 'result=sent' in board['text'], 'player %d aboard the crewed ship: %s / %s' % (
                    k, board['text'][:120] if board else at.shown(c, 'board'), at.shown(c, 'aboard', 120)))
                way = at.last_answer(c, 'undocked_menu')
                check.note('undock_way', 'player %d: %s' % (k, 'the docked menu\'s Undock' if way and 'docked=false' in way['text'] else 'X4\'s UndockPlayerShip (the menu did not undock)'))
                check('sat1', occ('sat1') not in (None, '0'), 'player %d took the crewed ship\'s chair, docked: %s' % (k, at.shown(c, 'sat1', 160)))
                check('sat2', occ('sat2') not in (None, '0'), 'player %d took the chair again after a stand-up, docked: %s' % (k, at.shown(c, 'sat2', 160)))
                check('undocked', occ('flying') not in (None, '0') and (w['flying'] or {}).get('docked', '0') in ('0', 'false', 'nil', '-'),
                      'player %d undocked by the docked menu, seated: %s' % (k, at.shown(c, 'flying', 160)))
                check('sat3', occ('sat3') not in (None, '0'), 'player %d took the chair in space: %s' % (k, at.shown(c, 'sat3', 160)))
                for n in ('sat1_place', 'sat2_place', 'flying_place', 'sat3_place'):
                    row = at.last_answer(c, n, 'sector=')
                    check.note(n, 'player %d: %s' % (k, row['text'][:220] if row else at.shown(c, n)))
                ApDock.check_legs(check, c, k, ApCrew.FLY)

    at.SCENARIOS[ApCrew.name] = ApCrew

    class ApCrewL(ApCrew):
        """apcrew with the owner's class of ship (13 Dec, 0.26.5.9: player 2 in a crewed LARGE ship, the Hyperion, undocked
        from a station's PIER; Shift+A engaged, the ship neither turned nor moved). The fixture makes each player a crewed
        large ship (default the Hyperion's macro) 4 km off the player's station and its own NPC pilot docks it there
        (DockAndWait: X4 docks it at a pier; a ship made at a pier dock is not docked for X4). Each player docks its own
        ship, waits until the large ship is docked, gets up and goes aboard it by the docked menu's Go to Ship (else the
        station's transporter, crew_board), then apcrew's way: the chair by the interact menu, a stand-up (the NPC back),
        the chair again, the docked menu's Undock (X4's pier undock; for player 2 the take after it, the status giveback=),
        a course 20 km off by Shift+A (leg 'a'), a stand-up and the chair in space, a second course (leg 'b')."""
        name = 'apcrewl'
        minutes = 16
        marks = ('crew_docked', 'bridge', 'sat1', 'sat2', 'flying', 'a_on', 'a_after', 'meet3', 'sat3', 'meet4', 'sat4', 'b_on', 'b_after')
        LIMIT = 21000
        MACRO = 'ship_par_l_expeditionary_01_a_macro'
        FLY = 900
        MEET = 10600        # session tick of leg b's first meeting (c1, 13 Dec: player 2 seated the second time at ~5400; leg a ends ~9600 by estimate)

        @staticmethod
        def options(s):
            s.add_argument('--together', dest='apart', action='store_false',
                           help='both players at the same station (default: player 1 at a station of another cluster)')
            s.add_argument('--crew-macro', default=ApCrewL.MACRO, help='the crewed large ship (a macro that docks at a pier)')
            s.add_argument('--undock-wait', type=int, default=600, help='ticks after the undock before the first course')
            s.add_argument('--meet', type=int, default=ApCrewL.MEET, help='session tick of the stand-ups in space at once (leg b)')

        @staticmethod
        def chain(k, a):
            base = ApCrew.chain(k, a)
            names = [s[0] for s in base]
            ship = 'elev:%d' % k
            at_settle = names.index('settle') + 1
            wait = [('crew_docked', 'poll', 'docked=true', 30, 6000, 'part_look', ship)]
            # Go to Ship did not list it: the station's transporter onto its bridge (crew_board). Aboard already (Go to
            # Ship leaves a person in a room of a large ship that is not its bridge: c1, 13 Dec): the ship's own
            # transporter to its bridge (K.hyp_bridge), until the pilot's chair is where the player stands (at=seat)
            at_aboard = names.index('aboard')
            board = [('board1', 'op', 'crew_board', ship), ('board1_wait', 'wait', 300),
                     ('board2', 'op', 'crew_board', ship), ('board2_wait', 'wait', 300),
                     ('board3', 'op', 'crew_board', ship), ('board3_wait', 'wait', 120), ('aboard2', 'op', 'foot_where')]
            chain = base[:at_settle] + wait + base[at_settle:at_aboard + 1] + board + base[at_aboard + 1:]
            # leg b: the session stop 155 of 13 Dec (player 1 sat down in space by the interact menu while player 2 was in
            # its own stand-up). Both chains meet at session ticks (op tick_at): at --meet player 1 stands up and sits (its
            # presses at +244/+546/+848) and player 2 stands up at +546, on player 1's second press (the overlap), then
            # sits; at --meet + 1800 the same with the players swapped. Before and after them each player's presses fall
            # while the other one is seated (apart). Then the second course as before.
            at_up3 = [s[0] for s in chain].index('up3')
            meet = getattr(a, 'meet', ApCrewL.MEET)

            def stand(n):
                return [('up%d' % n, 'op', 'input', 'action', GET_UP, 0), ('up%d_wait' % n, 'wait', 240), ('stood%d' % n, 'op', 'foot_where')]

            def phase(n, tick, first):
                lag = [] if first else [('lag%d' % n, 'wait', 544)]
                return [('meet%d' % n, 'poll', 'reached', 1, ApCrewL.LIMIT, 'tick_at', tick)] + lag + stand(n) + ApCrew.sit('sat%d' % n)
            return chain[:at_up3] + phase(3, meet, k == 1) + phase(4, meet + 1800, k != 1) + ApDock.leg('b', ApCrewL.FLY)

        @staticmethod
        def plan(a):
            macro = getattr(a, 'crew_macro', ApCrewL.MACRO)
            kit = [(30, 'dock_kit', k) for k in at.PLAYERS]
            return [kit + [(40, 'elev_ship', k, ApCrew.station(k, a), macro, 2), (60 + 30 * (k - 1), 'chain', ApCrewL.LIMIT, ApCrewL.chain(k, a))]
                    for k in at.PLAYERS]

        @staticmethod
        def report(check, clients, a):
            for k in at.PLAYERS:
                c = clients[k]
                made = [r for r in c.get('rows', []) if 'UI_REPLAY_ELEV_SHIP' in r and 'slot=%d ' % k in r]
                check.note('crew_made', 'player %d: %s' % (k, made[-1][:200] if made else 'no UI_REPLAY_ELEV_SHIP row'))
                docked = at.last_answer(c, 'crew_docked')
                check('crew_docked', bool(docked) and 'docked=true' in docked['text'],
                      'player %d: the crewed large ship docked by its pilot: %s' % (k, docked['text'][:160] if docked else at.shown(c, 'crew_docked')))
                for n in ('board1', 'board2', 'board3', 'aboard2'):
                    row = at.last_answer(c, n)
                    check.note(n, 'player %d: %s' % (k, row['text'][:240] if row else at.shown(c, n)))
                seat = [at.last_answer(c, n) for n in ('board2', 'board3')]
                check('bridge', any(r and 'at=seat' in r['text'] for r in seat),
                      'player %d stands where the large ship\'s pilot chair is (its bridge): %s' % (
                          k, ' / '.join(r['text'][:160] for r in seat if r) or at.shown(c, 'board3')))
                st = c.get('status', {})
                check.note('status', 'player %d\'s client: giveback=%s (first non-zero %s) helm2=%s helm3=%s docked=%s' % (
                    k, st.get('giveback'), st.get('giveback_first'), st.get('helm2'), st.get('helm3'), st.get('docked')))
                for n in ('meet3', 'meet4'):
                    row = at.last_answer(c, n, 'reached')
                    check.note(n, 'player %d: %s' % (k, row['text'][:80] if row else at.shown(c, n)))
                w4 = where(c, 'sat4')
                check('sat4', bool(w4) and w4.get('occupied') not in (None, '0'),
                      'player %d took the chair in space again (the players swapped): %s' % (k, at.shown(c, 'sat4', 160)))
            ApCrew.report(check, clients, a)

    at.SCENARIOS[ApCrewL.name] = ApCrewL

    OnFootTalk = at.OnFootTalk

    base_chain = OnFootTalk.chain                  # the plain function (a staticmethod read from the class)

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
            steps = list(base_chain(k, a))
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
            # OnFootTalk.plan calls OnFootTalk.chain by name: this scenario's chain goes in its place for the plan
            # (without it the plain talk chain ran and no request row came: rc1 run fm-rc1-talkin-044737, 13 Dec)
            a.aim_only = True
            OnFootTalk.chain = staticmethod(TalkInput.chain)
            try:
                return OnFootTalk.plan(a)
            finally:
                OnFootTalk.chain = staticmethod(base_chain)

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
    return [DockSeat.name, ApDock.name, TalkInput.name]
