"""What each Builder version changed in the games themselves, for "What's new for your games": a game built by an older Builder is listed with what a
new build gives it, and whether that's worth the wait. Only changes in the built game belong here, not the Builder's own.

A release adds its version on top, before builder/credits.py's VERSION is raised to it (a version newer than VERSION isn't shown yet). English here;
each window translates it (lang/<code>.json)."""
import re

# who it is for: '' every game, else program ids (16 hex digits) or the first three letters of game codes (CTR-P-xxxE);
# whether it alone is worth building the game again; what it is
CHANGES = (
    ('2.4.0', (
        ('', False, 'A new in-game menu, where you choose what each button does.'),
        ('', True, "Closing a game has a time limit, so that it shouldn't freeze the console any more."),
        ('', True, 'The game frees more memory when it runs full.'),
        ('', False, 'The Wii U keyboard closes properly, and its touch screen and every controller work.'),
        (('000400000008C300', '000400000008C400'), True, "Miis are chosen in the Wii U's own look, with their faces."),
        ('', False, 'A 3DS save you pack in is taken in at the first start.'),
    )),
    ('2.3.1', (
        ('', False, 'Fixes for Nunchuks, Classic Controllers, the GameCube adapter and the Wii Balance Board.'),
    )),
    ('2.3.0', (
        ('', True, 'The game makes room when its memory is full, where it used to stop.'),
        ('', False, 'Wii Remotes, GameCube controllers and more screen layouts.'),
        (('AJ8', 'AT3', 'ATS', 'BAL', 'BE4', 'BHR', 'BZP'), True, 'Fewer stutters the first time a scene appears.'),
        (('0004000000033500',), False, 'The Single Screen Experience mod can be built in.'),
    )),
    ('2.2.0', (
        ('', True, 'Lower memory use during play.'),
        (('0004000000030600', '0004000000030700', '0004000000030800'), True, 'Course music loads ahead, for fewer stalls.'),
        (('00040000001B5000', '00040000001B5100'), True, 'Fewer stutters the first time a scene appears.'),
        (('0004000000055F00', '0004000000076500'), True, 'The first save no longer fails in Cemu.'),
    )),
    ('2.1.0', (
        ('', False, 'A menu in the look of the DS Virtual Console.'),
    )),
)


def number(version):
    """a version as numbers to compare; an unknown one is older than all"""
    return tuple(int(n) for n in re.findall(r'\d+', str(version or ''))[:3])


def changes(title, product, built, now):
    """(the changes a game built by Builder `built` gets from Builder `now`, its own first, then newest first, whether they're worth building it again)"""
    code = (product or '').upper().split('-')[-1][:3]
    own, every, worth = [], [], False  # what's for this game alone comes first
    for version, items in CHANGES:
        if not number(built) < number(version) <= number(now):
            continue
        for who, weighs, text in items:
            if who and title.upper() not in who and code not in who:
                continue
            worth = worth or weighs
            if text not in own + every:
                (own if who else every).append(text)
    return own + every, worth


def for_library(library, now):
    """the window's list, from the library's tiles (gui.App.refresh_library): the games built by an older Builder that get something, those worth
    building again first"""
    out = []
    for g in library:
        if not g.get('stale'):
            continue
        texts, worth = changes(g.get('id', ''), g.get('product', ''), g.get('builtVersion', ''), now)
        if texts:
            out.append(dict(path=g['path'], name=g['name'], built=g.get('builtVersion', ''), worth=worth, changes=texts))
    return sorted(out, key=lambda g: (not g['worth'], g['name'].lower()))
