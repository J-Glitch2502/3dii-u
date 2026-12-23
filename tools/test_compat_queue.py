"""Self-check for tools/compat_queue.py: many reports approved at once all reach the list, also when main moves meanwhile. It works in
a temporary git repository with a stand-in for gh; nothing goes to GitHub. python tools/test_compat_queue.py"""
import json
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compat_queue as q  # noqa: E402

SINCE, LABELED, LATER = '2026-01-01T00:00:00Z', '2026-01-01T10:00:00Z', '2026-01-01T11:00:00Z'


def issue(number, events=(), title='Playtest: Some Game - Plays great on Wii U', body=None, edited=None, labeled=LABELED):
    body = body or (f'**Game:** Game {number} (`{0x0004000000100000 + number * 256:016X}`)\n**How it played:** Plays great\n**On:** Wii U\n\n'
                    '**Notes:**\n(none)\n')
    return dict(number=number, title=title, body=body, lastEditedAt=edited, timelineItems=dict(nodes=[
        dict(__typename='LabeledEvent', createdAt=labeled, label=dict(name=q.LABEL)), *events]))


def comment(login, when):
    return dict(__typename='IssueComment', createdAt=when, author=login and dict(login=login))


def numbers(*issues):
    return [n for n, _, _ in q.waiting(issues, SINCE)]


# which reports are waiting
assert numbers(issue(3), issue(2)) == [2, 3], 'oldest first'
assert numbers(issue(1, [comment(q.BOT, LATER)])) == [], 'answered'
assert numbers(issue(1, [comment(q.BOT, SINCE)])) == [1], 'approved again after an answer'
assert numbers(issue(1, [comment('someone', LATER), comment(None, LATER)])) == [1], "people's comments are no answer"
assert numbers(issue(1, labeled='2025-12-31T23:00:00Z')) == [], 'approved too long ago'
assert numbers(issue(1, title='A question')) == [] and numbers(issue(1, title='playtest: a game')) == [1]
assert q.waiting([issue(1, edited=LATER)], SINCE)[0][2] and not q.waiting([issue(1, edited=SINCE)], SINCE)[0][2]


def git(folder, *argv):
    return subprocess.run(['git', '-C', folder, *argv], check=True, stdout=subprocess.PIPE, encoding='utf-8').stdout


def clone(origin, folder):
    subprocess.run(['git', 'clone', '-q', '-b', 'main', origin, folder], check=True)
    git(folder, 'config', 'user.name', 'test')
    git(folder, 'config', 'user.email', 'test@example.com')
    git(folder, 'config', 'core.autocrlf', 'false')
    return folder


back = os.getcwd()
with tempfile.TemporaryDirectory() as tmp:
    origin = os.path.join(tmp, 'origin.git')
    subprocess.run(['git', 'init', '-q', '--bare', '-b', 'main', origin], check=True)
    seed = os.path.join(tmp, 'seed')
    subprocess.run(['git', 'init', '-q', '-b', 'main', seed], check=True)
    git(seed, 'config', 'user.name', 'test')
    git(seed, 'config', 'user.email', 'test@example.com')
    git(seed, 'config', 'core.autocrlf', 'false')
    os.mkdir(os.path.join(seed, 'builder'))
    with open(os.path.join(seed, 'builder', 'compat.json'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('{\n  "_wiiu": {\n    "0004000000000100": {"name": "Old", "status": "Plays", "note": "x"}\n  },\n  "_cemu": {\n  }\n}\n')
    git(seed, 'add', '.')
    git(seed, 'commit', '-q', '-m', 'start')
    git(seed, 'push', '-q', origin, 'main')
    work, other = clone(origin, os.path.join(tmp, 'work')), clone(origin, os.path.join(tmp, 'other'))

    def sleep(_):
        pass

    pushes = []
    run = q.run

    def racing(*argv, **kw):  # someone else pushes right before our first push
        if argv[:2] == ('git', 'push'):
            if not pushes:
                with open(os.path.join(other, 'other.txt'), 'w') as f:
                    f.write('x')
                git(other, 'add', '.')
                git(other, 'commit', '-q', '-m', 'someone else')
                git(other, 'push', '-q', 'origin', 'main')
            pushes.append(argv)
        return run(*argv, **kw)

    q.run, q.time.sleep = racing, sleep
    os.chdir(work)
    try:
        issues = [issue(n) for n in range(101, 121)] + [issue(130, body='no report'), issue(131, edited=LATER)]
        same = issue(101)['body'].replace('Plays great', "Doesn't work")
        reports = q.waiting(issues + [issue(140, body=same)], SINCE)
        comments = q.put_all(reports)
        assert len(comments) == 23 and len(pushes) == 2, (len(comments), len(pushes))
        assert all('Thanks!' in comments[n] for n in [*range(101, 121), 140])
        assert 'no **Game:** line' in comments[130] and 'edited after' in comments[131]
        now = json.loads(git(origin, 'show', 'main:builder/compat.json'))['_wiiu']
        assert len(now) == 21 and list(now) == sorted(now), 'the old game and the 20 new ones, in order'
        assert now[f'{0x0004000000100000 + 101 * 256:016X}']['status'] == 'Limited', 'the newest report of a game decides'
        log = git(origin, 'log', '--format=%s', 'main').splitlines()
        assert len(log) == 23 and 'someone else' in log and log[0] == 'Compatibility: playtest report #140', log
        # once more: nothing changes, and nothing is pushed
        assert 'already' in q.put_all(reports)[101] and len(pushes) == 2
    finally:
        os.chdir(back)
print('compat queue: ok')
