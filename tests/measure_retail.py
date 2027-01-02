"""tools/research/measure with a player and a memory made up for this. Nothing here comes from the game."""
import argparse
import contextlib
import ctypes
import io
import math
import os
import pathlib
import random
import struct
import sys
import tempfile
import unittest
import unittest.mock

sys.path.insert(0, str(pathlib.Path(__file__).parent.parent / 'tools/research/measure'))
import game
import measure
import movement

NAMES = ['time', *(name for name, _ in game.COLUMNS)]
# Not the values of retail, as a report that only knows those would pass as well
WALK, CROUCH, SPRINT, ASIDE, UP, DOWN, LENGTH, REST = 4.0, 1.5, 7.0, 2.0, 20.0, 80.0, 3.0, 5.0
HEIGHT, RISE, FALL, EARLY, AIR, LEFT = 1.4, 12.0, 36.0, 3, 5.5, 0.3
LOADED = {'air': WALK, 'air sprint': AIR, 'rise': RISE}


class Player:
    """Moves by the values above, in frames of the given length."""

    def __init__(self, seconds=1 / 120, yaw=0.7, jitter=0.0):
        self.seconds, self.yaw, self.jitter, self.random = seconds, yaw, jitter, random.Random(1)
        self.time, self.clock, self.at, self.z, self.speed = 100.0, 3.0, 0j, 10.0, 0j
        self.up, self.used, self.request, self.sprinting, self.air, self.velocity = 0.0, 0.0, -1.0, False, False, 0j
        self.rows, self.ground = [], 10.0
        self.wall = lambda way: way  # what is in the way changes the step

    def world(self, way):
        """From to the right and forward to the world. Looking along yaw 0 is looking along -y."""
        right, ahead = -complex(math.cos(self.yaw), math.sin(self.yaw)), complex(math.sin(self.yaw), -math.cos(self.yaw))
        return way.real * right + way.imag * ahead

    def go(self, seconds, input=0j, crouched=False, sprint=False, jump=False, hold=True, turn=0.0, backwards=False, duck_ends=True):
        """sprint and jump are pressed in the first frame. hold is for the jump key."""
        for i in range(round(seconds / self.seconds)):
            dt = self.seconds
            self.time += dt
            self.clock += dt
            self.yaw += turn * dt
            if sprint and i == 0:
                self.request = 0.5
            may = input.imag > 0.1 or backwards
            if self.request > 0:
                self.request -= dt
                if may and self.used < 1:
                    self.sprinting, self.request = True, -1.0
            if self.sprinting and (not may or crouched and duck_ends):
                self.sprinting = False
            self.used = min(self.used + dt / LENGTH, 1.0) if self.sprinting else max(self.used - dt / REST, 0.0)
            if self.used == 1:
                self.sprinting = False
            way = input / max(abs(input), 1)
            gravity = RISE
            if jump and i == 0:
                self.air, self.up, self.clock = True, math.sqrt(2 * RISE * HEIGHT), 0.0
                self.velocity = self.speed
            if self.air:
                gravity = (RISE if hold else RISE * EARLY) if self.up > 0 else FALL
                target = way * (AIR if self.sprinting else WALK)
                self.velocity = target + (self.velocity - target) * LEFT ** dt
                self.z += self.up * dt - gravity * dt * dt / 2
                self.up -= gravity * dt
                if self.z <= self.ground and self.up < 0:
                    self.z, self.air, self.up = self.ground, False, 0.0
                step = self.velocity * dt
            else:
                wanted = way * (CROUCH if crouched else WALK)
                if self.sprinting:
                    wanted = complex(way.real * ASIDE, way.imag * SPRINT)
                force = UP if abs(wanted) > abs(self.speed) else DOWN
                change = wanted - self.speed
                old = self.speed
                self.speed = wanted if crouched or abs(change) <= force * dt else self.speed + change / abs(change) * force * dt
                step = (old + self.speed) / 2 * dt if not crouched else self.speed * dt
            self.at += self.wall(self.world(step))
            air = self.world(self.velocity) / game.PER_SECOND if self.air else 0j
            row = dict(time=self.time + self.random.uniform(0, self.jitter), clock=self.clock, x=self.at.real * game.METRE,
                       y=self.at.imag * game.METRE, z=self.z * game.METRE, yaw=self.yaw, vx=air.real, vy=air.imag, side=input.real,
                       back=-input.imag, crouched=2 if crouched else 1, air=int(self.air), gravity=-gravity / 30 / game.PER_SECOND,
                       used=self.used, request=self.request)
            self.rows.append([row[name] for name in NAMES])
        return self

    def measure(self):
        return movement.measure({f'loaded {name}': str(value) for name, value in LOADED.items()}, NAMES, self.rows)


class Movement(unittest.TestCase):
    def near(self, found, name, value, part=0.02):
        self.assertIn(name, found)
        for one in found[name]:
            self.assertLessEqual(abs(one - value), part * value, f'{name}: {found[name]}, not {value}')

    def test_walking(self):
        for fps, jitter in ((60, 0), (120, 0.002), (300, 0.002)):
            player = Player(1 / fps, jitter=jitter).go(0.5)
            for input, name in ((1j, 'forward'), (-1j, 'back'), (-1, 'left'), (1, 'right'), (1 + 1j, 'diagonally')):
                player.go(1, complex(input)).go(0.5)
            found = player.measure()
            for name in ('forward', 'back', 'left', 'right', 'diagonally'):
                self.near(found, 'Walking ' + name, WALK)
            self.near(found, 'Speeding up', UP, 0.05)
            self.assertEqual(len(found['Speeding up']), 4)
            if fps > 60:
                self.near(found, 'Slowing down', DOWN, 0.08)
            self.assertNotIn('Sprinting', found)

    def test_turning_and_little_input(self):
        found = Player().go(0.5).go(2, 1j, turn=1.5).go(0.5).go(1, 0.5j).go(0.5).measure()
        self.near(found, 'Walking forward', WALK)
        self.assertEqual(len(found['Walking forward']), 1)
        self.assertEqual(len(found['Speeding up']), 1)  # only with the whole input
        self.near(found, 'Walking slowly', WALK / 2)
        slow = 63 / 127
        found = Player().go(0.5).go(1, slow).go(0.5).go(1, slow * 1j, crouched=True).go(0.5).go(1, 44 / 127 * (1 + 1j)).go(0.5).go(1, 0.7j).measure()
        self.assertEqual(set(found), {'Walking slowly'})
        self.assertEqual(len(found['Walking slowly']), 1)  # not crouched, with two keys or a stick pushed in between
        self.near(found, 'Walking slowly', WALK * slow)

    def test_walls(self):
        player = Player().go(0.5)
        player.wall = lambda way: way * 0.0
        player.go(1, 1j).go(0.5)
        along = complex(math.cos(1.0), math.sin(1.0))
        player.wall = lambda way: along * (way * along.conjugate()).real  # slides along it
        player.go(1, 1j).go(0.5)
        self.assertFalse([name for name in player.measure() if name.startswith(('Walking', 'Speeding'))])

    def test_crouching(self):
        found = Player().go(0.5, crouched=True).go(1, 1j, crouched=True).go(0.5, crouched=True).measure()
        self.near(found, 'Walking crouched', CROUCH)
        self.assertEqual(found['Speeding up crouched'], [math.inf])
        self.assertEqual(found['Slowing down crouched'], [math.inf])
        self.assertNotIn('Walking forward', found)

    def test_sprint(self):
        player = Player().go(0.5).go(0.5, 1j).go(LENGTH + 1, 1j, sprint=True).go(REST, 1j)
        player.go(1, 1j, sprint=True).go(1, 1 + 1j).go(0.5)
        found = player.measure()
        self.near(found, 'Sprinting', SPRINT)
        self.near(found, 'Whole sprint', LENGTH)
        self.near(found, 'Recovering from a whole sprint', REST)
        self.near(found, 'Sprinting diagonally, forward part', SPRINT / math.sqrt(2))
        self.near(found, 'Sprinting diagonally, sideways part', ASIDE / math.sqrt(2))

    def test_sprint_again_before_it_has_recovered(self):
        found = Player().go(0.5, 1j).go(LENGTH, 1j, sprint=True).go(REST / 2, 1j).go(1, 1j, sprint=True).measure()
        self.near(found, 'Recovering from a whole sprint', REST)
        self.near(found, 'Whole sprint', LENGTH)
        self.near(found, 'Sprinting', SPRINT)

    def test_what_should_not_sprint(self):
        back, aside, duck = 'Sprint key while walking back', 'Sprint key while walking sideways', 'Crouching during a sprint'
        found = Player().go(0.5, -1j).go(1, -1j, sprint=True).go(0.5, 1).go(1, 1, sprint=True).measure()
        self.assertEqual((found[back], found[aside]), (['does nothing'], ['does nothing']))
        found = Player().go(0.5, -1j).go(1, -1j, sprint=True, backwards=True).measure()
        self.assertNotIn('does nothing', found[back])
        for ends, word in ((True, 'ends it'), (False, 'it goes on')):
            found = Player().go(0.5, 1j).go(1, 1j, sprint=True).go(0.5, 1j, crouched=True, duck_ends=ends).measure()
            self.assertEqual(found[duck], [word])

    def test_jumps(self):
        player = Player(1 / 200, jitter=0.002).go(0.5)
        player.go(1.5, jump=True).go(0.5).go(1.5, jump=True, hold=False).go(0.5)
        found = player.measure()
        self.near(found, 'Jump, key held', HEIGHT)
        self.near(found, 'Jump, key only touched', HEIGHT / EARLY, 0.05)
        self.near(found, 'Gravity on the way up', RISE)
        self.near(found, 'Gravity when falling', FALL, 0.03)

    def test_falling_over_an_edge(self):
        player = Player().go(0.5, 1j)
        player.air, player.ground, player.velocity = True, 7.0, player.speed
        found = player.go(1, 1j).measure()
        self.near(found, 'Gravity when falling', FALL, 0.03)
        self.assertNotIn('Jump, key held', found)

    def test_steering(self):
        name = 'Left of the difference in the air after 1 s'
        found = Player().go(0.5, 1j).go(1, 1j, sprint=True).go(0.6, 1j, jump=True).go(1, 1j).measure()
        self.near(found, name, LEFT, 0.05)
        found = Player().go(0.5, 1j).go(1, 1j, sprint=True).go(0.6, 1j, jump=True, turn=2).go(1, 1j).measure()
        self.assertNotIn(name, found)  # cannot be told apart from turning

    def test_loading_another_place(self):
        player = Player().go(1, 1j)
        player.at += 500
        player.time += 20
        player.clock = 0.5
        found = player.go(1, 1j).measure()
        self.near(found, 'Walking forward', WALK)
        self.assertEqual(len(found['Walking forward']), 2)

    def test_standing_about_keeps_little(self):
        seen, movement.LONGEST = movement.LONGEST, 100
        self.addCleanup(setattr, movement, 'LONGEST', seen)
        player, watch, found = Player().go(5).go(0.5, 1j).go(1), movement.Movement(), []
        for row in player.rows:
            found += watch.feed(NAMES, row)
            self.assertLessEqual(len(watch.stretch), 101)
        found = dict(found + watch.finish())
        self.assertAlmostEqual(found['Walking forward'], WALK, delta=0.05)
        self.assertAlmostEqual(found['Speeding up'], UP, delta=1)


class Report(unittest.TestCase):
    def test_table(self):
        found = {'Walking forward': [4.0, 4.01, 3.99, 2.0], 'Whole sprint': [3.0], 'Speeding up crouched': [math.inf],
                 'Crouching during a sprint': ['ends it', 'ends it', 'it goes on'], 'Jump, key held': [1.0, 2.0]}
        rows = {row[0]: row[1:] for row in movement.table(found, {'walk': 5.0})}
        self.assertEqual(rows['Walking forward'], ('4.00 m/s', '3', '3.99 to 4.01; also 2.00', '5.00'))
        self.assertEqual(rows['Whole sprint'], ('3.00 s', '1', '', ''))
        self.assertEqual(rows['Speeding up crouched'], ('at once', '1', '', ''))
        self.assertEqual(rows['Crouching during a sprint'], ('ends it', '2', 'also it goes on', ''))
        self.assertEqual(rows['Jump, key held'], ('1.00 m', '1', 'also 2.00', ''))
        self.assertEqual(len(movement.missing(found)), len(movement.WANTED) - 5)
        self.assertTrue(measure.todo({}))

    def test_recording_and_report_agree(self):
        player, shown = Player().go(0.5).go(1, 1j).go(0.5), []
        with tempfile.TemporaryDirectory() as folder:
            path = pathlib.Path(folder) / 'one.csv'
            recording = measure.Recording(path, [*NAMES[1:], 'ammo'], {'note': 'two\nlines', 'loaded walk': 5}, True, lambda *words: shown.append(words))
            for now, *row in player.rows:
                recording.sample(now, [*row[:1], 0.0, *row[2:], 7])  # read before the position was there
                recording.sample(now, [*row, 7])
            recording.close()
            self.assertEqual(recording.frames, len(player.rows))
            with open(path, encoding='utf-8') as file:
                head, names, rows = movement.read(file)
            self.assertEqual((head['note'], names[-1], len(rows)), ('two lines', 'ammo', len(player.rows)))
            again = movement.measure(head, names, rows)
            self.assertEqual(list(again), list(recording.found))
            for name, values in recording.found.items():
                for one, other in zip(values, again[name], strict=True):
                    self.assertAlmostEqual(one, other, places=3)
            self.assertEqual(len(shown), len(recording.found))
            for markdown in (True, False):
                with contextlib.redirect_stdout(io.StringIO()) as out:
                    measure.report([path, path], argparse.Namespace(markdown=markdown))
                self.assertIn('4.00 m/s', out.getvalue())
                self.assertIn('ammo: 1 values, 7', out.getvalue())
                self.assertEqual(markdown, '| What |' in out.getvalue())
            with self.assertRaises(SystemExit):
                measure.report([pathlib.Path(folder) / 'none.csv'], argparse.Namespace(markdown=False))

    def test_damaged(self):
        head = '# loaded walk=5\n' + ','.join(NAMES) + '\n'
        row = ','.join('1' for _ in NAMES)
        self.assertEqual(len(movement.read(io.StringIO(head + row + '\n' + row[:9]))[2]), 1)  # cut off
        self.assertEqual(movement.read(io.StringIO(head + row.replace('1', 'nan', 1)))[2], [])
        for text in ('', '# only=this\n', 'a,b\n1,2\n', head.replace('yaw,', '')):
            with self.assertRaises(movement.Damaged):
                movement.read(io.StringIO(text))
        with self.assertRaises(movement.Damaged):
            movement.loaded({'loaded walk': 'fast'})
        self.assertEqual(dict(movement.measure({}, NAMES, [])), {})
        self.assertEqual(dict(movement.measure({}, NAMES, [[1.0] * len(NAMES)] * 3)), {})


class Memory:
    """A made-up game that was moved by 0x10000."""
    moved = 0x10000

    def __init__(self):
        self.bytes = {}
        self.put(0x1A07B1C + self.moved, 0x50000000)
        self.put(0x50000000, 0x51000000)
        self.put(0x51000004, 0x52000000)  # instance
        self.put(0x51000040, 0x51500000)  # input
        self.put(0x5200004C, 0x53000000)  # object
        self.put(0x52000058, 0x54000000)
        self.put(0x54000014, 0x55000000)  # actor
        self.put(0x55000044, 0x56000000)  # controller
        self.put(0x5500005C, 0x57000000)  # physics
        self.put(0x1CADF3C + self.moved, 0x58000000)  # info

    def put(self, address, value):
        for i, byte in enumerate(struct.pack('<f' if isinstance(value, float) else '<I', value)):
            self.bytes[address + i] = byte

    def read(self, address, size):
        if address < 0x10000:
            raise game.Gone(hex(address))
        return bytes(self.bytes.get(address + i, 0) for i in range(size))


class Reading(unittest.TestCase):
    def test_places(self):
        memory = Memory()
        for text, address in (('0x1CADF3C', 0x1CBDF3C), ('[0x1CADF3C]', 0x58000000), ('info+0xC', 0x5800000C), ('[info+0x10]+4', None),
                              ('[[instance+0x58]+0x14]', 0x55000000), ('actor + 0xC0', 0x550000C0), ('0x40', 0x40)):
            if address is None:
                with self.assertRaises(game.Gone):  # a null pointer
                    game.Place(text).find(memory)
            else:
                self.assertEqual(game.Place(text).find(memory), address, text)
        for text in ('', '[', '[0x10', '0x10]', 'nobody', '0x10+', '+0x10', '0x10 0x20', '[]', '0x'):
            with self.assertRaises(ValueError):
                game.Place(text)
        for text in ('info', 'info:', 'info:q', ':f'):
            with self.assertRaises(ValueError):
                game.Value(text)

    def test_player(self):
        memory = Memory()
        memory.put(0x52000020, 12.5)
        memory.put(0x55000000 + 0xC0, 2)
        memory.put(0x58000000 + 0xC, 2 * game.METRE)
        memory.put(0x59000000, 7)
        player = game.Player(memory, [('ammo', '[0x1CADF3C]+0x1000000:b')])
        row = dict(zip(player.names, player.sample()))
        self.assertEqual((row['x'], row['crouched'], row['ammo'], player.clock()), (12.5, 2, 7, 0.0))
        self.assertAlmostEqual(player.loaded()['walk'], 2, places=5)

        memory.put(0x51000004, 0x62000000)  # another player, as in another level
        with self.assertRaises(game.Gone):
            player.sample()
        memory.put(0x62000058, 0x54000000)
        memory.put(0x62000020, 3.5)
        self.assertEqual(player.sample()[1], 3.5)
        memory.put(0x62000020, math.nan)
        with self.assertRaises(game.Gone):
            player.sample()

    @unittest.skipUnless(sys.platform == 'win32', 'only Windows has the game')
    def test_process(self):
        text = ctypes.create_string_buffer(b'made up')
        process = game.Process(os.getpid(), game.BASE)  # its own memory
        self.assertEqual(process.read(ctypes.addressof(text), 7), b'made up')
        self.assertFalse(process.expected())
        with self.assertRaises(game.Gone):
            process.read(16, 4)
        process.close()
        self.assertIn(os.getpid(), [entry.pid for entry in game.entries(2, 0, game.ProcessEntry, 'Process32FirstW', 'Process32NextW')])

    @unittest.skipUnless(sys.platform == 'win32', 'only Windows has the game')
    def test_whole_recording(self):
        """Each pause of the script is the next frame. The level goes away in the middle of walking, and the game at the end."""
        class Running(Memory):
            pid, closed, gone = 1, False, False

            def __init__(self, rows):
                super().__init__()
                self.places, self.rows = [game.Value(text).place.find(self) for _, text in game.COLUMNS], iter(rows)
                self.now = 0.0
                self.sleep(0)

            def sleep(self, seconds):
                self.now += max(seconds, 1 / 120)
                row = next(self.rows, None)
                self.gone = row is None
                for address, value in zip(self.places, row[1:] if row else ()):
                    self.put(address, value)

            def read(self, address, size):
                if self.gone:
                    raise game.Gone(hex(address))
                return super().read(address, size)

            def close(self):
                self.closed = True

        rows = Player().go(0.5).go(2, 1j).go(0.5).rows
        memory, finds, out = Running([*rows[:180], None, *rows[180:]]), iter([(1, game.BASE)]), io.StringIO()
        patch = unittest.mock.patch.object
        with tempfile.TemporaryDirectory() as folder, contextlib.redirect_stdout(out), patch(measure, 'connect', lambda: memory), \
                patch(game, 'find', lambda: next(finds, None)), patch(measure.time, 'sleep', memory.sleep), \
                patch(measure.time, 'perf_counter', lambda: memory.now):
            path = pathlib.Path(folder) / 'live.csv'
            measure.record(argparse.Namespace(also=[], out=path, note='made up', quiet=True, markdown=False))
        self.assertTrue(memory.closed)
        self.assertEqual(list(finds), [])
        self.assertIn('The game has ended', out.getvalue())
        self.assertRegex(out.getvalue(), r'Walking forward +4\.00 m/s +2 ')  # not one way across the gap

    def test_more_columns(self):
        self.assertEqual(measure.pair('ammo=[info]+0x10:i'), ('ammo', '[info]+0x10:i'))
        for text in ('ammo', '=info:i', 'x=info:i', 'time=info:i', 'two words=info:i', 'ammo=info', 'ammo=:i'):
            with self.assertRaises(SystemExit):
                measure.pair(text)


if __name__ == '__main__':
    unittest.main()
