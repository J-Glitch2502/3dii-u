"""What went wrong, in plain words, from the logs and crash reports wiiu_logs.py fetched off the Wii U: each game's last run (or the run before it,
when the last one ended well) is read for the lines the runtime writes when it stops, freezes or can't save, and said as one or two sentences with
the place on GitHub where the same trouble is reported.

Only what a line in the log shows is said; a game whose log shows nothing isn't named. Every sentence is one gui.App.translate knows
(lang/<code>.json). Reads files, nothing else."""
import os
import re
import struct
from urllib.parse import quote_plus

REPO = 'https://github.com/J-Glitch2502/3dii-u/issues'
MOST = 4 << 20  # of a log, from its end: what stopped a game is in its last lines
SEND = 'Send us the logs with a report, and say what you were doing.'
OLDER = 'This game was built by an older Builder: build it again first, as newer ones fix more.'

# what a game says as it stops (rt_fatal's "FATAL: ..."), the first that fits: pattern, kind, what happened, what to do, and where it's reported
# (an issue's number, or words to look for)
FATAL = (
    (r'out of memory|no memory for|memory exhausted|cannot allocate', 'memory', "The game's memory was full and it couldn't go on.", SEND, 'out of memory'),
    (r'no recompiled code at', 'code', "The game needed a piece of its own code that isn't in the build.",
     'Send us the logs with a report, so that the missing piece can be added.', 'No Recompiled Code'),
    (r'jump to [0-9a-f]{8}|undefined instruction|invalid code address|unsupported unconditional ARM', 'jump',
     'The game went to a place in memory where there is no code.', SEND, 132),
    (r'system archive [0-9a-f]{16}', 'system', "The game needs a system file of your 3DS that isn't in the build.",
     'Choose your 3DS system files in Settings and build the game again.', None),
    (r'shaders\.(gsh|idx)', 'shaders', "The build isn't complete: a file with shaders is missing or damaged.", 'Build the game again and install it again.', None),
    (r'\[save\]', 'save', "The game couldn't write its save.",
     "Check that the Wii U's storage isn't full, and make a backup of your save before you play on.", 388),
)
SAVE_FAILED = re.compile(r'\[save\] .*(FAILED|COULD NOT|NOT TAKEN IN|still failing: error)')
LINE = re.compile(r'\s*(\d+) (.*)')


class Finding:
    def __init__(self, game, kind, what, advice, where=None, before=False):
        self.game, self.kind, self.what, self.advice, self.where, self.before = game, kind, what, advice, where, before

    def url(self):
        """where the same trouble is reported; '' for none"""
        if self.where is None:
            return ''
        return f'{REPO}/{self.where}' if isinstance(self.where, int) else f'{REPO}?q={quote_plus(f"is:issue {chr(34)}{self.where}{chr(34)}")}'


def read_end(path):
    with open(path, 'rb') as f:
        size = f.seek(0, os.SEEK_END)
        f.seek(max(0, size - MOST))
        return f.read().decode('utf-8', 'replace')


def parse(text):
    """(frame, message) of each line; one that goes on from the line before (a message of more lines) has that one's frame"""
    out, frame = [], 0
    for line in text.splitlines():
        m = LINE.fullmatch(line)
        if m:
            frame, line = int(m[1]), m[2]
        out.append((frame, line))
    return out


def diagnose(text):
    """(kind, what happened, what to do, where it's reported) of one run's log, or None when it shows nothing wrong"""
    lines = parse(text)
    for _, line in reversed(lines):
        if line.startswith('FATAL: '):
            for pattern, kind, what, advice, where in FATAL:
                if re.search(pattern, line, re.I):
                    return kind, what, advice, where
            return 'stopped', 'The game stopped with this message: ' + line[7:].strip()[:300], SEND, None
    if any(line.startswith('[crash] ') for _, line in lines):
        return 'crash', 'The game crashed.', SEND, 'crash'
    last = lines[-1][0] if lines else 0
    closing = None  # the frame the keyboard began to close at, until it's closed
    for frame, line in lines:
        if line.startswith('[keyboard] '):
            closing = frame if 'fading out' in line else None
    if closing is not None:
        return 'keyboard', 'The game hung while the Wii U keyboard was closing.', SEND, 447
    # the watchdog looks at a game that draws nothing for a while, also one that goes on after it: frozen is one that never drew again
    hangs = [frame for frame, line in lines if line.startswith('[hang] no new drawing')]
    if hangs and not any(line.startswith('[quit]') for _, line in lines) and last - hangs[-1] < 3600:
        return 'frozen', 'The game froze: it stopped drawing.', SEND, 'freeze'
    if any(SAVE_FAILED.match(line) for _, line in lines):
        return FATAL[-1][1:]
    if any(line.startswith('[save backup] not completed') for _, line in lines):
        return 'backup', "A save backup to the SD card didn't finish.", "Check that the SD card isn't full or locked.", 382
    if any("the GPU thread still hasn't stopped" in line or 'gave up on the GPU thread' in line for _, line in lines):
        return 'home', "The game didn't stop in time when the HOME Menu was opened.", SEND, 486
    return None


def read_report(data):
    """(program id, kind) of a crash report (frontend_wiiu.cpp recovery_write_report), or None for a file that isn't one"""
    if len(data) < 320 or not data.startswith(b'3DSAFE1\0'):
        return None
    words = struct.unpack('>6I', data[:24])
    return f'{words[4] << 32 | words[5]:016x}', words[3]


def explain(folder, names=None, older=()):
    """the Findings in a folder of wiiu_logs.fetch, one a game, the most telling first. names: a 3DS program id (16 hex digits, lower case) to its
    game's name; older: the names of the games built by an older Builder"""
    names, found = names or {}, {}
    for here in sorted(os.listdir(folder)):
        path = os.path.join(folder, here)
        if here == 'crash reports' or not os.path.isdir(path):
            continue
        game = re.sub(r' \((NAND|USB)\)$', '', here)
        game = re.sub(r' \[[0-9a-f]{16}\]$', '', game)
        for name in ('log.txt', 'log.txt.prev'):
            file = os.path.join(path, name)
            said = diagnose(read_end(file)) if os.path.isfile(file) else None
            if said:
                found.setdefault(game, Finding(game, *said, before=name != 'log.txt'))
                break
    reports = os.path.join(folder, 'crash reports')
    for name in sorted(os.listdir(reports)) if os.path.isdir(reports) else ():
        with open(os.path.join(reports, name), 'rb') as f:
            report = read_report(f.read(8192))
        if not report or report[1] not in (2, 3):  # 1 is a debugger's own test
            continue
        game = names.get(report[0], report[0])
        # wiiu_logs.label leaves these characters out of a folder's name
        game = ''.join(c for c in game if c not in '<>:"/\\|?*').strip()
        if game not in found:  # a report can be of weeks ago; the log says more, and of the last run
            what = "The game's storage stopped answering." if report[1] == 2 else 'The game crashed.'
            found[game] = Finding(game, 'storage' if report[1] == 2 else 'crash', what, SEND, None if report[1] == 2 else 'crash')
    plain = {''.join(c for c in n if c not in '<>:"/\\|?*').strip() for n in older}
    for f in found.values():
        if f.game in plain and f.kind != 'system':
            f.advice = OLDER
    return sorted(found.values(), key=lambda f: (f.before, f.game.lower()))


def message(findings, translate=lambda text: text):
    """the findings as the window's message, a paragraph a game"""
    paragraphs = []
    for f in findings:
        said = [f.what] + (['This was in the run before the last one.'] if f.before else []) + [f.advice]
        paragraphs.append(f.game + '\n' + ' '.join(translate(s) for s in said))
    return '\n\n'.join(paragraphs)
