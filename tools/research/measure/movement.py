"""What a recording says about how the player moves. Knows only the frames of a recording, so it runs without the game.

Frames are collected into stretches in which the input and the state stay the same. Each stretch is looked at once it is
over, together with the one before. To measure something new, add a line to WANTED and a method to Movement.
"""
import collections
import csv
import math
import statistics

METRE = 316.056  # units
PER_SECOND = 30 / METRE  # from units per frame of 1/30 s to m/s
WINDOW = 0.1  # seconds over which a speed is taken, as position and time are not read at the same moment
LONGEST = 20000  # frames that are kept at once

Wanted = collections.namedtuple('Wanted', 'name unit how loaded')
Wanted.__new__.__defaults__ = ('',)
WANTED = (  # in the order of the report. `loaded` is the value that the game holds itself, see LOADED in game.py
    Wanted('Walking forward', 'm/s', 'walk straight for a second', 'walk'),
    Wanted('Walking back', 'm/s', 'the same backwards', 'walk'),
    Wanted('Walking left', 'm/s', 'the same to the left', 'walk'),
    Wanted('Walking right', 'm/s', 'the same to the right', 'walk'),
    Wanted('Walking diagonally', 'm/s', 'the same with two keys'),
    Wanted('Walking slowly', 'm/s', 'the same with left Ctrl held, or after Caps Lock'),
    Wanted('Speeding up', 'm/s²', 'start to walk from standing still', 'speed up'),
    Wanted('Slowing down', 'm/s²', 'walk, and let go of the keys until you stand', 'slow down'),
    Wanted('Walking crouched', 'm/s', 'crouch and walk for a second', 'air crouched'),
    Wanted('Speeding up crouched', 'm/s²', 'start to walk while crouched'),
    Wanted('Slowing down crouched', 'm/s²', 'stop while crouched'),
    Wanted('Sprinting', 'm/s', 'sprint straight for a second', 'sprint'),
    Wanted('Sprinting diagonally, forward part', 'm/s', 'sprint with forward and a side held'),
    Wanted('Sprinting diagonally, sideways part', 'm/s', 'the same'),
    Wanted('Whole sprint', 's', 'sprint until it ends by itself'),
    Wanted('Recovering from a whole sprint', 's', 'then walk until it has recovered'),
    Wanted('Sprint key while walking back', '', 'walk backwards and press the sprint key'),
    Wanted('Sprint key while walking sideways', '', 'walk sideways and press the sprint key'),
    Wanted('Crouching during a sprint', '', 'sprint and crouch before it ends'),
    Wanted('Jump, key held', 'm', 'stand, jump, and hold the key until you land', 'jump'),
    Wanted('Jump, key only touched', 'm', 'stand, and only touch the jump key'),
    Wanted('Gravity on the way up', 'm/s²', 'jump with the key held', 'rise'),
    Wanted('Gravity when falling', 'm/s²', 'jump, or walk over an edge', 'fall'),
    Wanted('Left of the difference in the air after 1 s', '', 'jump out of a sprint without turning', 'air rest'),
)
NAMES = {wanted.name: wanted for wanted in WANTED}


class Damaged(ValueError):
    pass


def read(lines):
    """(values from the head, names of the columns, rows) of a recording."""
    head, lines = {}, iter(lines)
    for line in lines:
        if not line.startswith('#'):
            break
        name, _, value = line[1:].partition('=')
        head[name.strip()] = value.strip()
    else:
        raise Damaged('no columns')
    names = next(csv.reader([line]))
    missing = [name for name in ('time', *Frame.NEEDS) if name not in names]
    if missing:
        raise Damaged('not a recording, or one of another version. Missing columns: ' + ', '.join(missing))
    rows = []
    for row in csv.reader(lines):
        try:
            row = [float(value) for value in row]
        except ValueError:
            row = []
        if len(row) == len(names) and all(map(math.isfinite, row)):  # the last line can be cut off
            rows.append(row)
    return head, names, rows


class Frame:
    NEEDS = 'clock x y z yaw vx vy side back crouched air gravity used request'.split()

    def __init__(self, names, row, before=None):
        get = dict(zip(names, row)).get
        self.wall, self.clock = get('time'), get('clock')
        self.x, self.y, self.z = (get(axis) / METRE for axis in 'xyz')
        self.yaw, self.gravity = get('yaw'), -get('gravity') * 30 * PER_SECOND
        self.velocity = complex(get('vx'), get('vy')) * PER_SECOND
        self.input = complex(get('side'), -get('back'))  # to the right, and forward
        self.crouched, self.air = get('crouched') == 2, get('air') != 0
        self.used, self.request = get('used'), get('request')
        # The used part of the sprint grows while sprinting, and shrinks otherwise
        self.sprinting = before is not None and (self.used > before.used or 0 < self.used < 1 and self.used == before.used and before.sprinting)
        # The time of the game. Its clock starts again with each jump
        passed = self.clock - before.clock if before else 0
        if before and not 0 < passed < 0.25:
            passed = self.wall - before.wall
        self.seconds = passed
        self.time = before.time + passed if before else 0.0
        self.at = complex(self.x, self.y)
        self.step = abs(self.at - before.at) if before else 0.0
        self.path = before.path + self.step if before else 0.0
        # Loading, a pause, or moved elsewhere. record() waits for 0.5 s when there is no player
        self.cut = before is not None and (passed > 0.25 or self.wall - before.wall > 0.4 or self.step > 1 + 30 * passed)

    def state(self):
        side, forward = (round(value * 4) for value in (self.input.real, self.input.imag))
        return self.air, self.crouched, self.sprinting, side, forward


def full(frame):
    return abs(frame.input) >= 0.9


def half(frame):
    """63 of 127 with left Ctrl held or after Caps Lock, and 44 for each of two keys."""
    return 0.4 < abs(frame.input) < 0.6


def turn(way, yaw):
    """From the world to what is to the right of somebody and in front. Looking along yaw 0 is looking along -y."""
    c, s = math.cos(yaw), math.sin(yaw)
    along_x, along_y = way.real * c + way.imag * s, way.imag * c - way.real * s
    return complex(-along_x, -along_y)


def average(windows):
    return sum(speed * (b.time - a.time) for a, b, speed in windows) / sum(b.time - a.time for a, b, _ in windows)


def diagonal(frame):
    return abs(frame.input.real) > 0.3 and abs(frame.input.imag) > 0.3


def line(points):
    """Slope and start of the best straight line through (x, y)."""
    x0, y0 = (statistics.fmean(values) for values in zip(*points))
    spread = sum((x - x0) ** 2 for x, _ in points)
    slope = sum((x - x0) * (y - y0) for x, y in points) / spread if spread else 0.0
    return slope, y0 - slope * x0


def curve(points):
    """The second derivative of the best parabola through (x, y)."""
    x0 = statistics.fmean(x for x, _ in points)
    sums = [sum((x - x0) ** n for x, _ in points) for n in range(5)]
    rows = [[sums[4 - r - c] for c in range(3)] + [sum(y * (x - x0) ** (2 - r) for x, y in points)] for r in range(3)]
    for i in range(3):
        pivot = max(range(i, 3), key=lambda r: abs(rows[r][i]))
        rows[i], rows[pivot] = rows[pivot], rows[i]
        if not rows[i][i]:
            return 0.0
        for r in range(3):
            if r != i:
                factor = rows[r][i] / rows[i][i]
                rows[r] = [a - factor * b for a, b in zip(rows[r], rows[i])]
    return 2 * rows[0][3] / rows[0][0]


class Movement:
    """feed() takes the frames in their order and gives (name, value) for whatever they have shown. finish() gives the rest."""

    def __init__(self, loaded=None):
        self.loaded = loaded or {}
        self.frame, self.stretch, self.before = None, [], []
        self.ground, self.airborne = None, []  # the last frame on the ground, and all since then
        self.sprint = self.recovering = self.asked = self.ducked = None

    def feed(self, names, row):
        last = self.frame
        self.frame = frame = Frame(names, row, last)
        found = []
        if frame.cut:
            found += self.finish()
        elif last:
            found += self.sprints(last, frame)
            if frame.state() != last.state():
                found += self.close()
        if len(self.stretch) >= LONGEST:
            if abs(frame.input) < 0.1:
                del self.stretch[1:-LONGEST // 10]  # standing about. Only the end of it matters
            else:
                found += self.close()
        self.stretch.append(frame)
        if frame.air:
            self.airborne.append(frame)
        else:
            if self.ground and self.airborne:
                found += self.flight(self.airborne)
            self.ground, self.airborne = frame, []
        return found

    def finish(self):
        found = self.close()
        self.before, self.ground, self.airborne = [], None, []
        self.sprint = self.recovering = self.asked = self.ducked = None
        return found

    def close(self):
        stretch, before = self.stretch, self.before
        self.before, self.stretch = stretch, []
        if not stretch:
            return []
        if stretch[0].air:
            return list(self.steering(stretch))
        return [*self.pace(stretch), *self.start(before, stretch), *self.stop(before, stretch)]

    # On the ground

    def windows(self, stretch):
        """(first frame, last frame, speed to the right and forward) of pieces that are long enough."""
        first = 0
        for i, frame in enumerate(stretch):
            a = stretch[first]
            if frame.time - a.time >= WINDOW:
                middle = a.yaw + math.remainder(frame.yaw - a.yaw, math.tau) / 2
                yield a, frame, turn(frame.at - a.at, middle) / (frame.time - a.time)
                first = i

    def steady(self, stretch):
        """The longest part with the same speed in the direction of the input, as walls slow down and turn aside."""
        best, run = [], []
        wanted = stretch[0].input
        if not full(stretch[0]) and not half(stretch[0]):
            return []
        for window in self.windows(stretch):
            a, b, speed = window
            straight = abs(speed) > 0.5 and abs(b.z - a.z) < 0.1 * abs(b.at - a.at)
            if straight and not stretch[0].sprinting:
                straight = abs(math.remainder(math.atan2(speed.imag, speed.real) - math.atan2(wanted.imag, wanted.real), math.tau)) < 0.12
            if not straight or run and abs(speed - average(run)) > 0.06 * abs(speed):
                run = []
            if straight:
                run.append(window)
                if len(run) > len(best):
                    best = list(run)
        return best if len(best) > 1 else []

    def pace(self, stretch):
        run = self.steady(stretch)
        if not run:
            return
        first = stretch[0]
        if run[0][0] is first or len(run) > 3:  # still speeding up
            run = run[1:]
        speed = average(run[:-1] if len(run) > 3 else run)
        ahead, aside = first.input.imag, first.input.real
        if half(first):
            if not first.sprinting and not first.crouched and not diagonal(first):
                yield 'Walking slowly', abs(speed)
        elif first.sprinting:
            if diagonal(first):
                yield 'Sprinting diagonally, forward part', speed.imag
                yield 'Sprinting diagonally, sideways part', abs(speed.real)
            elif abs(ahead) > 0.3:
                yield 'Sprinting', abs(speed)
        elif first.crouched:
            if not diagonal(first):
                yield 'Walking crouched', abs(speed)
        else:
            way = 'diagonally' if diagonal(first) else ('forward' if ahead > 0 else 'back') if abs(ahead) > 0.3 else 'right' if aside > 0 else 'left'
            yield 'Walking ' + way, abs(speed)

    def start(self, before, stretch):
        """Speeding up with a steady force: the root of the way grows steadily with time."""
        if not before or before[0].air or abs(before[0].input) > 0.1 or before[-1].crouched != stretch[0].crouched or diagonal(stretch[0]) or not full(stretch[0]):
            return
        rest = [frame for frame in before if before[-1].time - frame.time < WINDOW]
        run = self.steady(stretch)
        if not run or len(rest) < 3 or rest[-1].path - rest[0].path > 0.002:
            return
        speed = abs(average(run))
        yield from self.change('Speeding up', speed, [(f.time, f.path - rest[-1].path) for f in (rest[-1], *stretch)], stretch[0].crouched)

    def stop(self, before, stretch):
        """The same backwards: what is left of the way."""
        if not before or before[0].air or before[0].sprinting or diagonal(before[0]) or not full(before[0]):
            return
        if abs(stretch[0].input) > 0.1 or before[-1].crouched != stretch[0].crouched:
            return
        windows, run = list(self.windows(before)), self.steady(before)
        if not run or run[-1][1] is not windows[-1][1] or stretch[-1].time - stretch[0].time < 2 * WINDOW:
            return
        end = stretch[-1].path
        if end - next(f.path for f in reversed(stretch) if stretch[-1].time - f.time >= WINDOW) > 0.002:
            return  # not standing yet
        speed, moving = abs(average(run)), [f for f in before if before[-1].time - f.time < WINDOW]
        yield from self.change('Slowing down', speed, [(-f.time, end - f.path) for f in reversed((*moving, *stretch))], stretch[0].crouched)

    def change(self, name, speed, way, crouched):
        """`way` is what was gone after a time. It starts at rest."""
        name += ' crouched' if crouched else ''
        moving = [i for i, (_, gone) in enumerate(way) if gone > 0.002]
        if not moving:
            return
        way = way[max(moving[0] - 1, 0):]
        between = 0  # frames that are neither slow nor fast
        for (t0, w0), (t1, w1) in zip(way, way[1:]):
            part = (w1 - w0) / (t1 - t0) / speed if t1 > t0 else 0
            if part > 0.9:
                break
            between += part > 0.1
        if between <= 1 and len(way) > 2 and way[1][0] - way[0][0] < 0.02:
            yield name, math.inf
            return
        force = 30.0
        for _ in range(12):
            part = [(t, math.sqrt(gone)) for t, gone in way[1:] if 0 < gone < 0.8 * speed * speed / (2 * force)]
            if len(part) < 4:
                return  # too few frames
            slope, _ = line(part)
            if slope <= 0:
                return
            force, last = 2 * slope * slope, force
            if abs(force - last) < 0.01 * force:
                yield name, force
                return

    # Sprinting

    def sprints(self, last, frame):
        if frame.sprinting and not last.sprinting:
            self.sprint = frame
        if last.sprinting and not frame.sprinting and self.sprint:
            part = max(last.used, frame.used if frame.used > 0.999 else 0) - self.sprint.used
            if part > 0.2:
                yield 'Whole sprint', (last.time - self.sprint.time) / part
            self.sprint = None
        if last.used > frame.used and not frame.sprinting:
            self.recovering = self.recovering or last
        if self.recovering and (frame.sprinting or frame.used <= 0):
            end = last if last.used > 0 else frame
            if self.recovering.used - end.used > 0.2:
                yield 'Recovering from a whole sprint', (end.time - self.recovering.time) / (self.recovering.used - end.used)
            self.recovering = None
        # A press of the key that should not do anything
        if frame.request > 0 and last.request <= 0 and not frame.air and not frame.crouched and not frame.sprinting and frame.used < 1:
            back, aside = frame.input.imag < -0.3, abs(frame.input.imag) < 0.1 and abs(frame.input.real) > 0.3
            if back or aside:
                self.asked = frame, 'Sprint key while walking ' + ('back' if back else 'sideways')
        if self.asked:
            first, name = self.asked
            if frame.sprinting:
                yield name, 'starts a sprint'
                self.asked = None
            elif frame.state() != first.state():
                self.asked = None
            elif frame.time - first.time > 0.6:
                yield name, 'does nothing'
                self.asked = None
        if last.sprinting and frame.crouched and not last.crouched and frame.used < 0.9:
            self.ducked = frame
        if self.ducked and frame.time - self.ducked.time > 0.15:
            yield 'Crouching during a sprint', 'it goes on' if frame.sprinting else 'ends it'
            self.ducked = None

    # In the air

    def flight(self, frames):
        """From the first frame in the air to the last."""
        top = max(range(len(frames)), key=lambda i: frames[i].z)
        if frames[0].clock < 0.1 and top > 2:  # a jump, not a fall
            usual = self.loaded.get('rise') or min(frame.gravity for frame in frames[:3])
            # Without the key gravity is stronger on the rest of the way up
            released = next((f for f in frames[:max(top - 2, 1)] if f.gravity > 1.5 * usual), None)
            height = frames[top].z - self.ground.z
            if released is None:
                yield 'Jump, key held', height
                if top > 10:
                    yield 'Gravity on the way up', -curve([(f.time, f.z) for f in frames[2:top - 1]])
            elif released.time - frames[0].time < 0.1:
                yield 'Jump, key only touched', height
        falling = frames[top + 2:-2]
        if len(falling) > 10:
            yield 'Gravity when falling', -curve([(f.time, f.z) for f in falling])

    def steering(self, stretch):
        """The difference to the wanted velocity shrinks by the same part in the same time."""
        first, last = stretch[0], stretch[-1]
        target = self.loaded.get('air crouched' if first.crouched else 'air sprint' if first.sprinting else 'air')
        if not target or abs(first.input) < 0.9 or last.time - first.time < 0.15:
            return
        if max(abs(math.remainder(f.yaw - first.yaw, math.tau)) for f in stretch) > 0.05:
            return
        wanted = first.input / abs(first.input) * target
        points = [(f.time, abs(turn(f.velocity, f.yaw) - wanted)) for f in stretch]
        if points[0][1] < 0.3 or min(d for _, d in points) < 0.05:
            return
        slope, _ = line([(t, math.log(d)) for t, d in points])
        yield 'Left of the difference in the air after 1 s', math.exp(slope)


def measure(head, names, rows):
    """Everything in a recording: name -> values."""
    movement, found = Movement(loaded(head)), collections.defaultdict(list)
    for row in rows:
        for name, value in movement.feed(names, row):
            found[name].append(value)
    for name, value in movement.finish():
        found[name].append(value)
    return found


def loaded(head):
    values = {}
    for name, value in head.items():
        if name.startswith('loaded '):
            try:
                values[name[7:]] = float(value)
            except ValueError:
                raise Damaged(f'{name} is not a number: {value!r}') from None
    return values


def number(value, unit):
    if isinstance(value, str):
        return value
    if math.isinf(value):
        return 'at once'
    return f'{value:.1f}' if unit == 'm/s²' else f'{value:.2f}'


def close(value, usual):
    return value == usual or abs(value - usual) <= 0.15 * abs(usual) < math.inf


def typical(values):
    """(the usual value, all near it, the others). Somebody who plays also walks slowly, or jumps below a ceiling."""
    if isinstance(values[0], str):
        usual = collections.Counter(values).most_common(1)[0][0]
        near = [value for value in values if value == usual]
    else:
        usual = statistics.median(values)
        if not any(close(value, usual) for value in values):
            usual = statistics.median_low(values)
        near = [value for value in values if close(value, usual)]
    return usual, near, sorted({value for value in values if value not in near})


def table(found, held=None):
    """Rows of the report: what, measured, how often, range, what the game holds itself."""
    for name, unit, _, key in WANTED:
        if not found.get(name):
            continue
        usual, near, others = typical(found[name])
        text = number(usual, unit)
        low, high = number(min(near), unit), number(max(near), unit)
        spread = [f'{low} to {high}'] if low != high else []
        if others:
            spread.append('also ' + ', '.join(dict.fromkeys(number(value, unit) for value in others)))
        if unit and text != 'at once':
            text += ' ' + unit
        yield name, text, str(len(near)), '; '.join(spread), number(held[key], unit) if held and key in held else ''


def missing(found):
    return [wanted for wanted in WANTED if not found.get(wanted.name)]
