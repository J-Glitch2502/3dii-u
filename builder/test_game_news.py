"""game_news.py: a game gets the changes of the Builders after the one that built it, those for other games left out, the ones worth it first, and
every text has its Dutch. Run: python builder/test_game_news.py"""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import game_news


def main():
    versions = [game_news.number(v) for v, _ in game_news.CHANGES]
    assert versions == sorted(versions, reverse=True) and len(set(versions)) == len(versions)
    nl = json.load(open(os.path.join(HERE, 'lang', 'nl.json'), encoding='utf-8'))
    for _, items in game_news.CHANGES:
        for who, worth, text in items:
            assert text in nl, text
            assert isinstance(worth, bool) and (who == '' or isinstance(who, tuple) and all(re.fullmatch(r'[0-9A-F]{16}|[A-Z0-9]{3}', w) for w in who)), who

    kart = ('0004000000030800', 'CTR-P-AMKE')
    texts, worth = game_news.changes(*kart, '2.3.0', '2.3.1')
    assert len(texts) == 1 and not worth, texts
    texts, worth = game_news.changes(*kart, '2.1.0', '2.3.1')
    assert worth and 'Course music' in texts[0] and not any('Miis' in t or 'Cemu' in t for t in texts)
    assert game_news.changes(*kart, '2.3.1', '2.3.1') == ([], False)
    every = game_news.changes(*kart, '', '2.3.1')[0]  # built before the history kept the version
    assert len(every) > len(texts) and len(set(every)) == len(every)
    assert not any('time limit' in t for t in every), 'a version that is not out yet'
    assert any('stutters' in t for t in game_news.changes('0004000000000100', 'CTR-P-AT3A', '2.2.0', '2.3.1')[0])

    tile = dict(path='a', name='B game', id=kart[0], product=kart[1], stale=True, builtVersion='2.3.0')
    shown = game_news.for_library([tile, dict(tile, path='b', name='Z game', builtVersion='2.2.0'), dict(tile, path='c', stale=False)], '2.3.1')
    assert [(g['name'], g['worth']) for g in shown] == [('Z game', True), ('B game', False)], shown
    print('game news: the right changes for each game')


if __name__ == '__main__':
    main()
