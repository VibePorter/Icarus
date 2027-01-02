"""Measures how the player of the running retail game moves, while somebody plays. See docs/MEASURE.md.

    python measure.py record                records until the game ends or Ctrl+C, and shows what was measured
    python measure.py report [FILE...]      the same for finished recordings, without FILE for the newest

It only reads the memory of the game. Recordings go to the workspace, outside of the repository.
"""
import argparse
import csv
import datetime
import pathlib
import sys
import threading
import time

import game
import movement

sys.path.insert(1, str(pathlib.Path(__file__).resolve().parent.parent))
CLOSE = 'The recording ends with the game, or with Ctrl+C here.'


def folder():
    from paths import WORK  # asks for the workspace, which reports of a given file do not need
    path = WORK / 'recordings'
    path.mkdir(exist_ok=True)
    return path


def beep():
    """So that somebody who plays in full screen knows that something new was measured."""
    def sound():
        import winsound
        winsound.Beep(1200, 120)
    threading.Thread(target=sound, daemon=True).start()


def say(*words):
    print(time.strftime('%H:%M:%S'), *words, flush=True)


class Recording:
    """Writes the file and evaluates it at the same time."""

    def __init__(self, path, names, head, quiet=False, show=say):
        self.names, self.quiet, self.show = ['time', *names], quiet, show
        self.file = open(path, 'w', encoding='utf-8', newline='\n')
        for name, value in head.items():
            print(f'# {name}={" ".join(str(value).split())}', file=self.file)
        self.writer = csv.writer(self.file, lineterminator='\n')
        self.writer.writerow(self.names)
        self.movement, self.found, self.last, self.frames = movement.Movement(movement.loaded(head)), {}, None, 0

    def sample(self, now, row):
        """The last reading of each frame counts, as the position changes after the clock."""
        if self.last and row[0] != self.last[1]:
            self.frame(self.last)
        self.last = [now, *row]

    def frame(self, row):
        self.writer.writerow([f'{row[0]:.5f}', *(f'{value:.9g}' if isinstance(value, float) else value for value in row[1:])])
        self.frames += 1
        self.note(self.movement.feed(self.names, row))

    def note(self, found):
        for name, value in found:
            new = name not in self.found
            self.found.setdefault(name, []).append(value)
            if new:
                left = len(movement.missing(self.found))
                self.show(f'{name}: {movement.number(value, movement.NAMES[name].unit)} {movement.NAMES[name].unit}'.rstrip(), f'({left} left)')
                if not self.quiet:
                    beep()

    def cut(self):
        """The player is gone or another one."""
        if self.last:
            self.frame(self.last)
            self.last = None
        self.note(self.movement.finish())

    def close(self):
        self.cut()
        self.file.close()


def connect():
    place = game.find()
    if not place:
        say('Waiting for DXHRDC.exe. Start the game')
        while not (place := game.find()):
            time.sleep(1)
    process = game.Process(*place)
    for _ in range(60):  # it is unpacked while it starts
        if process.expected():
            return process
        time.sleep(0.5)
    sys.exit('This is not the DXHRDC.exe that the addresses are for: the Director\'s Cut of 2013, 11,915,312 bytes, without changes')


def record(options):
    import ctypes
    also = [pair(text) for text in options.also]
    target = pathlib.Path(options.out) if options.out else folder() / f'{datetime.datetime.now():%Y-%m-%d-%H%M%S}.csv'
    process = connect()
    timer = ctypes.WinDLL('winmm')
    timer.timeBeginPeriod(1)  # so that sleep() can be short
    recording = player = None
    try:
        say('The game runs. Load a level and play')
        while True:
            try:
                player = player or game.Player(process, also)
                row = player.sample()
                if row[0] != player.clock():
                    continue  # a new frame began in between
                if not recording:
                    head = {'recorded': f'{datetime.datetime.now():%Y-%m-%d %H:%M}', 'note': options.note}
                    head.update({f'loaded {name}': f'{value:.6g}' for name, value in player.loaded().items()})
                    recording = Recording(target, player.names, head, options.quiet)
                    say('Recording. Try these, in any order, each twice or more. A beep means that one is done:\n')
                    print(todo(recording.found) + f'\n\n{CLOSE}\n', flush=True)
                recording.sample(time.perf_counter(), row)
                time.sleep(0.0005)
            except game.Gone:
                running = game.find()
                if not running or running[0] != process.pid:
                    say('The game has ended')
                    break
                if recording:
                    recording.cut()
                player = None
                time.sleep(0.5)
    except KeyboardInterrupt:
        pass
    finally:
        timer.timeEndPeriod(1)
        process.close()
        if recording:
            recording.close()
    if not recording:
        sys.exit('Nothing was recorded, as no level was loaded')
    say(f'{recording.frames} frames in {target}\n')
    report([target], options)


def pair(text):
    name, equals, place = text.partition('=')
    if not equals or not name.isidentifier() or name in dict(game.COLUMNS) or name == 'time':
        raise SystemExit(f'--also {text}: needs a new name, such as --also moves=controller+0x90:i')
    try:
        game.Value(place)
    except ValueError as error:
        raise SystemExit(f'--also {text}: {error}') from None
    return name, place


def todo(found):
    left = movement.missing(found)
    width = max(len(wanted.name) for wanted in left)
    return '\n'.join(f'  {wanted.name:{width}}  {wanted.how}' for wanted in left)


def report(files, options):
    """One table for all files, as several people can record the same."""
    found, held, extra = {}, {}, {}
    for path in files:
        try:
            with open(path, encoding='utf-8') as file:
                head, names, rows = movement.read(file)
            for name, values in movement.measure(head, names, rows).items():
                found.setdefault(name, []).extend(values)
            held.update(movement.loaded(head))
        except (OSError, UnicodeDecodeError, movement.Damaged) as error:
            sys.exit(f'{path}: {getattr(error, "strerror", None) or error}')
        for i, name in enumerate(names):
            if name not in ('time', *dict(game.COLUMNS)):
                extra.setdefault(name, []).extend(row[i] for row in rows)
        if head.get('note'):
            print(f'{pathlib.Path(path).name}: {head["note"]}')
    title = ('What', 'Measured in retail', 'Times', 'Range', 'Value it has loaded')
    rows = [title, *movement.table(found, held)]
    if options.markdown:
        print('\n'.join('| ' + ' | '.join(row) + ' |' for row in (title, ['---'] * len(title), *rows[1:])))
    else:
        widths = [max(len(row[i]) for row in rows) for i in range(len(title))]
        print('\n'.join('  '.join(cell.ljust(width) for cell, width in zip(row, widths)).rstrip() for row in rows))
    for name, values in extra.items():
        kinds = sorted(set(values))
        print(f'\n{name}: {len(kinds)} values, ' + (', '.join(f'{v:g}' for v in kinds) if len(kinds) <= 12 else f'{kinds[0]:g} to {kinds[-1]:g}'))
    if movement.missing(found) and not options.markdown:
        print('\nNot measured yet, and how to do it:\n' + todo(found))


def newest():
    files = sorted(folder().glob('*.csv'), key=lambda path: path.stat().st_mtime)
    return files[-1:] or sys.exit('There is no recording yet. Make one with: python measure.py record')


def main():
    for stream in (sys.stdout, sys.stderr):
        stream.reconfigure(encoding='utf-8')
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest='command', required=True)
    shared = argparse.ArgumentParser(add_help=False)
    shared.add_argument('--markdown', action='store_true', help='the table for a pull request or the docs')
    one = commands.add_parser('record', parents=[shared], help='record somebody who plays')
    one.add_argument('--also', action='append', default=[], metavar='NAME=PLACE', help='record more, such as --also moves=controller+0x90:i')
    one.add_argument('--note', default='', help='what is special, such as "both sprint augmentations"')
    one.add_argument('--out', help='another file than one in the workspace')
    one.add_argument('--quiet', action='store_true', help='no beeps')
    two = commands.add_parser('report', parents=[shared], help='evaluate recordings')
    two.add_argument('files', nargs='*', metavar='FILE')
    options = parser.parse_args()
    if options.command == 'record':
        try:
            record(options)
        except KeyboardInterrupt:
            sys.exit('Stopped before the game was there')
    else:
        report(options.files or newest(), options)


if __name__ == '__main__':
    main()
