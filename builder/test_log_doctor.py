"""log_doctor.py on logs as the runtime writes them: each way a game stops is named, a run that ended well isn't, the last run comes before the one
before it, and a crash report counts where the log says nothing; and every sentence has its Dutch. Run: python builder/test_log_doctor.py"""
import json
import os
import re
import struct
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import log_doctor as doctor

GOOD = '     0 [loader] build 2026-12-20 10:00 kirby\n   600 [gx2] a line\n  9000 [keyboard] the Wii U keyboard\n  9100 [keyboard] the player is done: fading out\n  9130 [keyboard] closed\n'


def kind(text):
    said = doctor.diagnose(text)
    return said and said[0]


def report(program, why, magic=b'3DSAFE1\0'):
    return (magic + struct.pack('>4I', 2, why, program >> 32, program & 0xFFFFFFFF)).ljust(400, b'\0')


def main():
    assert kind('') is None and kind(GOOD) is None and kind('no frame numbers here\n') is None
    for line, want in (('FATAL: out of memory for a 4718592 byte surface\n12 KB free, the largest block 3 KB', 'memory'),
                       ('FATAL: no memory for a guest thread', 'memory'),
                       ('FATAL: no recompiled code at 0x001037d1 (lr=0010)', 'code'),
                       ('FATAL: jump to 00000000 (lr=0010)', 'jump'), ('FATAL: undefined instruction e7f000f0 at 00100000', 'jump'),
                       ('FATAL: This game asked for the bad-word list from your 3DS (system archive 0004009b00010402), which', 'system'),
                       ('FATAL: shaders.idx is the wrong version', 'shaders'),
                       ('FATAL: [save] Cannot read migration state at /vol/save/x.', 'save'), ('FATAL: [svc] Break(0) from thread 1, lr=1', 'stopped'),
                       ('[crash] The game crashed: DSI', 'crash'), ('[save] wrote /a, 12 bytes, FAILED, 3 ms', 'save'),
                       ('[save backup] not completed: the card is full', 'backup'), ("[home] the GPU thread still hasn't stopped", 'home'),
                       ('[hang] no new drawing for 10 s, or asked for', 'frozen'), ('[keyboard] the player is done: fading out', 'keyboard')):
        assert kind(GOOD + '  9200 ' + line + '\n') == want, (line, kind(GOOD + '  9200 ' + line + '\n'))
    # a game that went on for minutes after a slow start, or was closed, isn't frozen
    hang = '   700 [hang] no new drawing for 10 s, or asked for\n'
    assert kind(hang + '  9000 [gx2] a line\n') is None and kind(hang + '   900 [quit] sound system shut down\n') is None
    assert kind('   100 [save] wrote /a, 12 bytes, done, 3 ms\n') is None

    with tempfile.TemporaryDirectory() as d:
        def put(path, data):
            os.makedirs(os.path.dirname(os.path.join(d, path)), exist_ok=True)
            with open(os.path.join(d, path), 'wb') as f:
                f.write(data if isinstance(data, bytes) else data.encode())
        memory = GOOD + '  9200 FATAL: out of memory for a 5 byte surface\n'
        put('Kirby A Game [000500001d054500] (NAND)/log.txt', GOOD)
        put('Kirby A Game [000500001d054500] (NAND)/log.txt.prev', memory)
        put('Zelda [000500001d033500] (USB)/log.txt', GOOD + '  9200 FATAL: no recompiled code at 0x1\n')
        put('Zelda [000500001d033500] (USB)/log.txt.prev', memory)
        put('Fine [000500001d033600] (USB)/log.txt', GOOD)
        put('crash reports/a.bin', report(0x0004000000033500, 3))    # Zelda's log says more
        put('crash reports/b.bin', report(0x0004000000030800, 2))
        put('crash reports/c.bin', report(0x0004000000099900, 1))    # a debugger's test
        put('crash reports/d.bin', report(0x0004000000099900, 3, b'OTHER\0\0\0'))
        put('crash reports/e.bin', b'3DSAFE1 short')
        names = {'0004000000033500': 'Zelda', '0004000000030800': 'Kart: 7'}
        found = doctor.explain(d, names, older=['Kirby: A Game'])
        assert [(f.game, f.kind, f.before) for f in found] == [('Kart 7', 'storage', False), ('Zelda', 'code', False), ('Kirby A Game', 'memory', True)], \
            [(f.game, f.kind, f.before) for f in found]
        assert found[2].advice == doctor.OLDER and found[1].advice != doctor.OLDER
        assert not found[0].url() and found[1].url() == doctor.REPO + '?q=is%3Aissue+%22No+Recompiled+Code%22'
        assert doctor.Finding('', '', '', '', 388).url() == doctor.REPO + '/388'
        text = doctor.message(found, lambda s: '<' + s + '>')
        assert text.count('\n\n') == 2 and '<This was in the run before the last one.>' in text and text.startswith('Kart 7\n<')

    # every sentence it can say is in the translations (test_window_features.py compares the other languages with the Dutch)
    nl = json.load(open(os.path.join(HERE, 'lang', 'nl.json'), encoding='utf-8'))
    source = open(os.path.join(HERE, 'log_doctor.py'), encoding='utf-8').read().split('import os', 1)[1]
    said = {a or b for a, b in re.findall(r"""'((?:The|This|Send|Choose|Check|Build) [^'\n]*\.)'|"((?:The|This|Send|Choose|Check|Build) [^"\n]*\.)\"""", source)}
    assert len(said) > 18 and not said - set(nl), said - set(nl)
    print('log doctor: each kind of stop named, a good run left alone')


if __name__ == '__main__':
    main()
