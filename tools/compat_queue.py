"""Every approved playtest report that is still waiting, into builder/compat.json on main.

The GitHub Action .github/workflows/compat-from-playtest.yml runs this when a report gets the label compat-approved. GitHub keeps only one
run waiting and cancels the others, so a run can't count on the rest having had their own: it takes all the reports that were approved in
the past day and have had no answer (this script's comment) since. compat_from_issue.py does the reading and the change to the list.

  python tools/compat_queue.py [--dry-run]     in a checkout of main, with gh logged in (GH_TOKEN) and GITHUB_REPOSITORY set"""
import argparse
import datetime
import json
import os
import subprocess
import sys
import tempfile
import time
import traceback

import compat_from_issue

LABEL = 'compat-approved'
COMPAT = 'builder/compat.json'
BOT = 'github-actions'
PAST = datetime.timedelta(days=1)  # not longer: an old report put in now would undo what newer ones said about its game
TRIES = 5
QUERY = '''query($owner: String!, $name: String!, $since: DateTime!, $endCursor: String) {
  repository(owner: $owner, name: $name) {
    issues(first: 50, after: $endCursor, labels: ["%s"], filterBy: {since: $since}) {
      pageInfo { hasNextPage endCursor }
      nodes { number title body lastEditedAt timelineItems(last: 100, itemTypes: [LABELED_EVENT, ISSUE_COMMENT]) { nodes {
        __typename ... on LabeledEvent { createdAt label { name } } ... on IssueComment { createdAt author { login } } } } }
    }
  }
}''' % LABEL


def run(*argv, check=True):
    return subprocess.run(argv, check=check, stdout=subprocess.PIPE, encoding='utf-8')


def waiting(issues, since):
    """the approved reports without an answer, oldest first: [(number, body, whether it was edited after the approval)]"""
    found = []
    for issue in issues:
        events = issue['timelineItems']['nodes']
        approved = max((e['createdAt'] for e in events if e['__typename'] == 'LabeledEvent' and e['label']['name'] == LABEL), default='')
        answered = any(e['__typename'] == 'IssueComment' and (e['author'] or {}).get('login') == BOT and e['createdAt'] >= approved for e in events)
        if issue['title'].lower().startswith('playtest:') and approved >= since and not answered:
            found.append((issue['number'], issue['body'] or '', (issue['lastEditedAt'] or '') > approved))
    return sorted(found)


def approved_reports():
    owner, name = os.environ['GITHUB_REPOSITORY'].split('/')
    since = (datetime.datetime.now(datetime.timezone.utc) - PAST).strftime('%Y-%m-%dT%H:%M:%SZ')
    pages = json.loads(run('gh', 'api', 'graphql', '--paginate', '--slurp', '-f', f'query={QUERY}', '-f', f'owner={owner}', '-f', f'name={name}',
                           '-f', f'since={since}').stdout)
    return waiting([i for page in pages for i in page['data']['repository']['issues']['nodes']], since)


def put(number, body, edited):
    """one report into the checkout's list, as a commit of its own: the comment for its issue"""
    cannot = 'This report could not be put in the compatibility list automatically:\n\n'
    if edited:  # the label approved another text
        return cannot + f'It was edited after it was approved. To approve it as it is now, take the label {LABEL} off and put it on again.'
    with open(COMPAT, 'rb') as f:
        text = f.read().decode('utf-8')
    try:
        out, summary = compat_from_issue.apply(text, number, body)
    except compat_from_issue.Unreadable as e:
        return cannot + str(e)
    if summary is None:
        return f'Report #{number} is in the compatibility list already.'
    with open(COMPAT, 'wb') as f:
        f.write(out.encode('utf-8'))
    run('git', 'commit', '-q', '-m', f'Compatibility: playtest report #{number}', '--', COMPAT)
    sha = run('git', 'rev-parse', 'HEAD').stdout.strip()
    return f'Thanks! Your report is in the compatibility list now, and every Builder shows it from its next start.\n\n{summary}\n\nChange: {sha}'


def put_all(reports):
    """the reports' comments {number: text}, once main has the changes; a report that breaks the script holds up no other"""
    for attempt in range(1, TRIES + 1):
        start = run('git', 'rev-parse', 'HEAD').stdout
        comments = {}
        for number, body, edited in reports:
            try:
                comments[number] = put(number, body, edited)
            except Exception:
                print(f'Report #{number} failed:')
                traceback.print_exc(file=sys.stdout)
                run('git', 'checkout', '-q', 'HEAD', '--', COMPAT)
        if run('git', 'rev-parse', 'HEAD').stdout == start or run('git', 'push', '-q', 'origin', 'HEAD:main', check=False).returncode == 0:
            return comments
        # someone pushed to main meanwhile: the reports go onto the newest main again
        time.sleep(attempt * 5)
        run('git', 'fetch', '-q', 'origin', 'main')
        run('git', 'reset', '-q', '--hard', 'FETCH_HEAD')
    sys.exit(f'main could not be pushed to in {TRIES} tries; the next approval takes these reports along.')


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--dry-run', action='store_true', help='only list the waiting reports')
    args = a.parse_args()
    sys.stdout.reconfigure(encoding='utf-8')
    reports = approved_reports()
    print('Waiting:', ', '.join(f'#{number}' for number, _, _ in reports) or 'nothing')
    if args.dry_run or not reports:
        return 0
    comments = put_all(reports)
    for number, text in comments.items():
        print(f'\n#{number}: {text}')
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, 'comment.md')
            with open(path, 'w', encoding='utf-8') as f:
                f.write(text)
            run('gh', 'issue', 'comment', str(number), '--repo', os.environ['GITHUB_REPOSITORY'], '--body-file', path)
    return 0 if len(comments) == len(reports) else 1


if __name__ == '__main__':
    sys.exit(main())
