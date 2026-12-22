#!/usr/bin/env python3
"""Our own drawings of the controllers for the options menu's Buttons page, into port/wiiu/controllers/<name>.png: drawn here as SVG, made into
pictures by a Chromium browser (Edge, Chrome). Only needed after a change to a drawing; the Builder has the pictures themselves
(builder/controllerpics.py). Everything is in the picture's own 588x456, where overlay_controllers.h's (x, y) is ((x - 232) * 1.5, (y - 100) * 1.5).

  python tools/draw_controllers.py [browser]"""
import math
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'port', 'wiiu', 'controllers')
W, H, LARGER = 588, 456, 3
INK = '#26282b'


def volume(name, edge, shade, light, depth, dark='#5b6472'):
    """a filter that gives whatever it's on (parts that overlap count as one) an outline, and a body: shade along its lower right edge and in
    all round, light along its upper left"""
    return f'''<filter id="{name}" x="-10%" y="-10%" width="120%" height="125%" color-interpolation-filters="sRGB">
<feMorphology in="SourceAlpha" operator="dilate" radius="{edge}" result="wide"/><feFlood flood-color="{INK}"/><feComposite in2="wide" operator="in" result="line"/>
<feComponentTransfer in="SourceAlpha" result="outside"><feFuncA type="table" tableValues="1 0"/></feComponentTransfer>
<feGaussianBlur in="outside" stdDeviation="{depth}"/><feOffset dx="{-depth * .55}" dy="{-depth * .8}" result="low"/>
<feFlood flood-color="{dark}" flood-opacity="{shade}"/><feComposite in2="low" operator="in"/><feComposite in2="SourceAlpha" operator="in" result="lowshade"/>
<feGaussianBlur in="outside" stdDeviation="{depth * .3}"/><feOffset dx="{depth * .2}" dy="{depth * .3}" result="high"/>
<feFlood flood-color="#fff" flood-opacity="{light}"/><feComposite in2="high" operator="in"/><feComposite in2="SourceAlpha" operator="in" result="shine"/>
<feMerge><feMergeNode in="line"/><feMergeNode in="SourceGraphic"/><feMergeNode in="lowshade"/><feMergeNode in="shine"/></feMerge></filter>'''


DEFS = '<defs>' + volume('body', 2, .62, .95, 15) + volume('part', 1.7, .6, .9, 6) + volume('small', 1.3, .55, .9, 3) + volume('tint', 2, .75, .4, 15, '#1c1748') + '''
<linearGradient id="white" x1="0" y1="0" x2=".25" y2="1"><stop offset="0" stop-color="#fff"/><stop offset=".55" stop-color="#f6f7f8"/><stop offset="1" stop-color="#dfe3e7"/></linearGradient>
<linearGradient id="side" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#eceef0"/><stop offset="1" stop-color="#c3c9cf"/></linearGradient>
<linearGradient id="across" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="#e9ecee"/><stop offset="1" stop-color="#bcc3ca"/></linearGradient>
<linearGradient id="indigo" x1="0" y1="0" x2=".2" y2="1"><stop offset="0" stop-color="#8d86cf"/><stop offset=".5" stop-color="#6e66b8"/><stop offset="1" stop-color="#574fa0"/></linearGradient>
<radialGradient id="dish" cx=".5" cy=".42" r=".6"><stop offset="0" stop-color="#d5dade"/><stop offset=".75" stop-color="#eef0f2"/><stop offset="1" stop-color="#fff"/></radialGradient>
<radialGradient id="well" cx=".5" cy=".4" r=".6"><stop offset="0" stop-color="#6b727a"/><stop offset="1" stop-color="#a9b0b7"/></radialGradient>
<linearGradient id="glass" x1="0" y1="0" x2=".7" y2="1"><stop offset="0" stop-color="#6b7077"/><stop offset=".5" stop-color="#4c5056"/><stop offset="1" stop-color="#3b3e43"/></linearGradient>
<filter id="soft"><feGaussianBlur stdDeviation="6"/></filter><filter id="blur2"><feGaussianBlur stdDeviation="1.6"/></filter></defs>'''


def g(filter_, *parts, fill='url(#white)', more=''):
    return f'<g filter="url(#{filter_})" fill="{fill}" {more}>' + ''.join(parts) + '</g>'


def path(d, **a):
    return f'<path d="{d}"' + attributes(a) + '/>'


def attributes(a):
    return ''.join(f' {k.rstrip("_").replace("_", "-")}="{v}"' for k, v in a.items())


def circle(x, y, r, **a):
    return f'<circle cx="{x}" cy="{y}" r="{r}"' + attributes(a) + '/>'


def oval(x, y, rx, ry, turned=0, **a):
    return f'<ellipse cx="{x}" cy="{y}" rx="{rx}" ry="{ry}" transform="rotate({turned} {x} {y})"' + attributes(a) + '/>'


def box(x, y, w, h, r, turned=0, **a):  # x, y: its middle
    return f'<rect x="{x - w / 2}" y="{y - h / 2}" width="{w}" height="{h}" rx="{r}" transform="rotate({turned} {x} {y})"' + attributes(a) + '/>'


def line(d, wide=1.4, colour='#aab1b8', **a):
    return path(d, fill='none', stroke=colour, stroke_width=wide, stroke_linecap='round', stroke_linejoin='round', **a)


def mirrored(centre, start, *curves):
    """a closed outline from its right half, drawn from the top middle to the bottom middle: each curve's points from the centre"""
    points = [start] + [p for c in curves for p in zip(c[::2], c[1::2])]
    right = ' '.join(f'{centre + x:.1f},{y:.1f}' for x, y in points[1:])
    left = ' '.join(f'{centre - x:.1f},{y:.1f}' for x, y in points[-2::-1])
    return f'M{centre + start[0]:.1f},{start[1]:.1f} C{right} C{left} Z'


def text(s, x, y, size, colour='#7d858d', weight=600, turned=0):
    return (f'<text x="{x}" y="{y}" font-family="Segoe UI, Arial, sans-serif" font-size="{size}" font-weight="{weight}" fill="{colour}" text-anchor="middle" '
            f'dominant-baseline="central" transform="rotate({turned} {x} {y})">{s}</text>')


def sign(s, x, y, r, colour='#7d858d', wide=2):
    d = f'M{x - r},{y}H{x + r}' + (f'M{x},{y - r}V{y + r}' if s == '+' else '')
    return line(d, wide, colour)


def button(s, x, y, r, size=None, fill='url(#white)', colour='#7d858d', turned=0):
    """a round button that stands up out of the body"""
    out = circle(x + r * .06, y + r * .16, r * 1.13, fill='#4b535c', opacity=.28, filter='url(#blur2)') + g('small' if r < 26 else 'part', circle(x, y, r), fill=fill)
    if s in ('+', '-'):
        return out + sign(s, x, y, r * .42, colour, max(1.6, r * .16))
    return out + (text(s, x, y, size or r * 1.05, colour, turned=turned) if s else '')


def home(x, y, r, colour='#3aa6d8'):
    k = r * .5
    return button('', x, y, r) + path(f'M{x},{y - k}L{x + k * 1.1},{y}H{x + k * .75}V{y + k * .85}H{x - k * .75}V{y}H{x - k * 1.1}Z', fill=colour)


def power(x, y, r):
    k = r * .42
    return button('', x, y, r) + line(f'M{x - k * .7},{y - k * .6}A{k},{k} 0 1 0 {x + k * .7},{y - k * .6}M{x},{y - k * 1.25}V{y - k * .1}', max(1.2, r * .15), '#e0443e')


def cross(x, y, reach, half, dish=True):
    """the D-pad, in its dish"""
    a, b, c = reach, half, 2.2
    arm = (f'M{x - b + c},{y - a}H{x + b - c}Q{x + b},{y - a} {x + b},{y - a + c}V{y - b}H{x + a - c}Q{x + a},{y - b} {x + a},{y - b + c}V{y + b - c}Q{x + a},{y + b} {x + a - c},{y + b}'
           f'H{x + b}V{y + a - c}Q{x + b},{y + a} {x + b - c},{y + a}H{x - b + c}Q{x - b},{y + a} {x - b},{y + a - c}V{y + b}H{x - a + c}Q{x - a},{y + b} {x - a},{y + b - c}'
           f'V{y - b + c}Q{x - a},{y - b} {x - a + c},{y - b}H{x - b}V{y - a + c}Q{x - b},{y - a} {x - b + c},{y - a}Z')
    under = path(arm, fill='#4b535c', opacity=.35, filter='url(#blur2)', transform='translate(1.5 3)') if dish else ''
    m, n = reach * .62, reach * .28
    return (under + g('part' if reach > 20 else 'small', path(arm)) + line(f'M{x},{y - m - n / 2}v{n}M{x},{y + m - n / 2}v{n}M{x - m - n / 2},{y}h{n}M{x + m - n / 2},{y}h{n}', max(1.2, reach * .05), '#b4bbc1')
            + circle(x, y, half * .55, fill='#d9dde1', opacity=.9))


def stick(x, y, r, gate=None, fill='url(#white)', ring='#b6bdc4', cap='url(#dish)'):
    out = ''
    if gate == 8:
        p = ' '.join(f'{x + r * 1.27 * math.cos(math.radians(a)):.1f},{y + r * 1.27 * math.sin(math.radians(a)):.1f}' for a in range(0, 360, 45))
        out += f'<polygon points="{p}" fill="url(#well)" stroke="{INK}" stroke-width="2" stroke-linejoin="round"/>'
    else:
        out += circle(x, y, r * 1.3, fill='url(#well)', stroke=INK, stroke_width=2)
    out += oval(x + 2, y + r * .22, r, r * .98, fill='#1d2125', opacity=.4, filter='url(#blur2)')
    return out + g('part', circle(x, y, r), fill=fill) + circle(x, y, r * .7, fill=cap, stroke=ring, stroke_width=1.4)


def dots(x, y, columns, rows, step, r):
    return ''.join(circle(x + (i - (columns - 1) / 2) * step, y + (j - (rows - 1) / 2) * step, r, fill='#6f777f') for i in range(columns) for j in range(rows))


def lamps(x, y, step, down=False, size=5):
    return ''.join(box(x + (0 if down else (i - 1.5) * step), y + ((i - 1.5) * step if down else 0), size, size, 1, fill='#4a4f55') for i in range(4))


def shadow(*parts):
    return '<g filter="url(#soft)" opacity=".28" transform="translate(3 6)" fill="#39424c">' + ''.join(parts) + '</g>'


def gamepad():
    top = path('M66,14H510Q536,14 540,40L544,72Q545,96 520,96H56Q31,96 32,72L36,40Q40,14 66,14Z')
    front = mirrored(290.5, (0, 128), (110, 128, 160, 128, 190, 129), (245, 131, 277, 160, 279, 215), (281, 250, 281, 300, 279, 335), (276, 392, 245, 420, 190, 421), (120, 422, 60, 422, 0, 422))
    out = shadow(top, path(front)) + g('part', box(91, 22, 54, 26, 9), box(490, 22, 54, 26, 9)) + g('body', top)
    out += line('M40,78H536', 1.6)
    for x, z, s, dx in ((91.6, 'ZL', 'L', 2.8), (490.5, 'ZR', 'R', -2)):
        out += g('small', box(x, 34, 40, 19, 7)) + g('small', box(x + dx, 63, 34, 27, 7)) + text(z, x, 34, 12) + text(s, x + dx, 63, 15)
    out += box(200, 60, 24, 11, 2, fill='#555b62') + circle(228, 60, 6, fill='#555b62') + box(263, 58, 28, 26, 3, fill='#474c52') + box(390, 66, 34, 6, 3, fill='#b4bbc1')
    out += g('body', path(front)) + box(290.5, 152, 156, 18, 9, fill='url(#glass)', stroke=INK, stroke_width=2) + circle(290.5, 152, 5.5, fill='#1f2225') + circle(289, 150.5, 1.8, fill='#8fb7d0')
    out += box(290.5, 275, 316, 186, 7, fill='#eceef0', stroke=INK, stroke_width=2) + box(290.5, 275, 304, 173, 2, fill='url(#glass)', stroke=INK, stroke_width=1.6)
    out += path('M140,190H300L215,360H140Z', fill='#fff', opacity=.07)
    out += stick(63, 195, 17) + stick(519, 195, 17) + cross(86.2, 260, 26, 8.6)
    for s, x, y in (('X', 500, 240), ('A', 523.8, 261), ('B', 500, 283.8), ('Y', 475.5, 261)):
        out += button(s, x, y, 11, 12.5)
    out += button('+', 475.5, 317.7, 7.8) + button('-', 475.5, 345.7, 7.8) + home(290.5, 392, 10) + power(416, 392, 8)
    return out + box(84, 336, 25, 16, 3, fill='#f1f3f4', stroke='#9aa2a9', stroke_width=1.4) + box(110, 392, 15, 5, 2.5, fill='#4a4f55') + box(472, 392, 15, 5, 2.5, fill='#4a4f55')


def pro():
    c = 289.6
    body = mirrored(c, (0, 73), (42, 73, 74, 67, 103, 55), (128, 45, 152, 40, 176, 43), (207, 47, 226, 68, 239, 100), (260, 152, 273, 232, 279, 312),
                    (283, 352, 281, 389, 262, 405), (243, 420, 219, 411, 203, 392), (180, 364, 168, 339, 139, 319), (103, 297, 52, 296, 0, 296))
    out = shadow(path(body))
    for m in (-1, 1):  # ZL and L over the shoulders, then the body in front of them
        x = c + m * 151.5
        out += g('part', box(x + m * 1, 29, 47, 34, 12, m * 7)) + g('part', path(f'M{c + m * 92},56Q{c + m * 96},36 {c + m * 120},35L{c + m * 176},38Q{c + m * 200},41 {c + m * 210},62L{c + m * 205},75L{c + m * 96},66Z'))
        out += text('ZR' if m > 0 else 'ZL', x + m * 1, 23, 12, turned=m * 7)
    out += g('body', path(body))
    out += ''.join(text(s, c + m * 113, 45, 10.5, turned=m * -6) for m, s in ((-1, 'L'), (1, 'R')))
    # the face, a little raised, and the light over it
    out += line(mirrored(c, (0, 83), (46, 83, 80, 77, 108, 66), (132, 56, 154, 51, 174, 54), (200, 58, 216, 76, 228, 106), (247, 156, 260, 232, 266, 310),
                         (268, 330, 268, 345, 266, 360)).split(' C')[0] + ' C' + ' '.join(f'{c + a},{b}' for a, b in ((46, 83), (80, 77), (108, 66), (132, 56), (154, 51), (174, 54), (200, 58), (216, 76), (228, 106), (247, 156), (260, 232), (266, 310))), 1.6, '#c9ced3')
    out += line(f'M{c},83 C' + ' '.join(f'{c - a},{b}' for a, b in ((46, 83), (80, 77), (108, 66), (132, 56), (154, 51), (174, 54), (200, 58), (216, 76), (228, 106), (247, 156), (260, 232), (266, 310))), 1.6, '#c9ced3')
    for m in (-1, 1):
        out += circle(c + m * 162, 144, 47, fill='#e8ebee', opacity=.75) + stick(c + m * 162, 144, 29)
    out += cross(188.7, 228.6, 41, 12.6)
    for s, x, y in (('X', 390.3, 196), ('A', 429.1, 232.8), ('B', 390.3, 267.4), ('Y', 352.5, 230.7)):
        out += button(s, x, y, 17.6, 19)
    out += button('-', 244.4, 165.6, 11.5) + button('+', 334.7, 165.6, 11.5) + home(289.6, 165.6, 12) + power(289.6, 230.7, 12)
    return out + lamps(c, 281, 22, size=6) + box(c, 79, 26, 5, 2, fill='#4a4f55') + box(c, 98, 5, 5, 1, fill='#4a4f55')


def gamecube():
    c = 292.5
    grips = ''.join(path(f'M{c + m * 178},250C{c + m * 178},320 {c + m * 192},372 {c + m * 206},402C{c + m * 216},425 {c + m * 246},428 {c + m * 258},402C{c + m * 268},378 {c + m * 268},280 {c + m * 256},205Z') for m in (-1, 1))
    front = mirrored(c, (0, 72), (72, 72, 128, 84, 172, 106), (228, 128, 262, 160, 263, 208), (264, 256, 232, 290, 188, 300), (164, 306, 156, 312, 153, 328), (146, 366, 122, 392, 88, 392),
                     (50, 392, 22, 362, 22, 326), (22, 300, 34, 282, 50, 268), (62, 257, 58, 244, 40, 241), (26, 239, 12, 238, 0, 238))
    out = shadow(grips, path(front))
    out += line(f'M{c + 6},76C{c + 2},22 {c + 34},4 {c + 58},14C{c + 82},24 {c + 90},42 {c + 92},66', 13, INK) + line(f'M{c + 6},76C{c + 2},22 {c + 34},4 {c + 58},14C{c + 82},24 {c + 90},42 {c + 92},66', 8.5, '#5a6068')
    out += line(f'M{c + 9},60C{c + 10},26 {c + 34},9 {c + 56},16', 2, '#9aa2aa')
    out += g('part', path('M58,132Q52,84 96,69Q140,58 160,84L166,112Z'), path('M527,132Q533,84 489,69Q445,58 425,84L419,112Z'), fill='#cfd3da')  # L, R
    out += g('part', path('M421,83Q440,76 470,88Q508,103 527,126Q531,140 519,141L418,104Z'), fill='#3f3a9c')  # Z
    out += g('tint', grips, fill='url(#indigo)') + g('tint', path(front), fill='url(#indigo)')
    out += text('L', 108, 88, 20, '#6d747c', turned=-20) + text('R', 487, 79, 13, '#6d747c', turned=22) + text('Z', 484, 101, 13, '#e6e4fb', 700, 25)
    out += circle(127.5, 211.5, 66, fill='#7d76c6', stroke='#4d4694', stroke_width=1.6) + stick(127.5, 211.5, 35, 8, '#d8dade', '#9aa0a8', 'url(#dish)') + circle(127.5, 211.5, 14, fill='none', stroke='#aab0b7', stroke_width=1.6) + circle(127.5, 211.5, 6, fill='none', stroke='#aab0b7', stroke_width=1.6)
    out += circle(205.2, 326.7, 47, fill='#625ab0', stroke='#4d4694', stroke_width=1.6) + cross(205.2, 326.7, 36, 11.5)
    out += circle(380.5, 325.5, 47, fill='#625ab0', stroke='#4d4694', stroke_width=1.6) + stick(380.5, 325.5, 27, 8, '#ffd13a', '#d79a00', '#ffdc63') + text('C', 380.5, 325.5, 24, '#a87400', 700)
    out += circle(462, 211, 78, fill='#7d76c6', stroke='#4d4694', stroke_width=1.6)
    bean = lambda x, y, turned: f'<g transform="translate({x} {y}) rotate({turned})">' + g('part', path('M-30,8C-34,-10 -14,-19 2,-18C20,-17 32,-6 30,7C28,18 17,16 8,13C-2,10 -8,11 -16,15C-23,18 -29,15 -30,8Z'), fill='#e2e4e8') + '</g>'  # noqa: E731
    out += bean(444, 153, -14) + text('Y', 444, 151, 21, '#6d747c', turned=-8) + bean(518, 195, 80) + text('X', 519, 195, 21, '#6d747c', turned=6)
    out += button('A', 459, 210, 33, 34, '#24b08a', '#0c6b52') + button('B', 396.5, 240.3, 20.5, 21, '#ee4a55', '#8f1822')
    return out + button('', c, 204.7, 12, fill='#e2e4e8') + text('START/PAUSE', c, 183, 11, '#d9d6f2')


def remote_face(x, y, w, h, r=9):
    return box(x + w / 2, y + h / 2, w, h, r)


def nunchuk():
    # the cord: out of the Nunchuk, a loop, and into the plug under the remote
    cord = 'M209,268C206,350 250,440 322,436C372,433 392,400 372,376C346,346 236,344 228,384C224,420 300,436 344,416C378,400 384,372 386,322'
    out = shadow(remote_face(342, 6, 74, 286), path('M150,60Q200,20 250,90L230,262H190Z'))
    out += line(cord, 9.5, INK) + line(cord, 5.6, '#eceef0') + line(cord, 1.4, '#fff')
    out += g('small', box(209, 266, 17, 20, 4), box(209, 279, 12, 12, 3))
    out += g('small', path('M178,54Q160,52 161,66L163,76L184,78Z')) + g('small', path('M172,72Q152,72 153,88Q154,103 164,106L182,104Z'))  # C, Z
    out += g('body', path('M206,42C236,40 256,62 257,96C258,140 246,206 232,247C227,262 194,262 188,247C172,206 180,176 174,138C170,112 164,96 168,76C172,54 186,43 206,42Z'))
    out += line('M186,60C176,82 184,104 188,132C194,176 190,214 206,254', 1.6, '#c3c9cf') + stick(219, 79.5, 16.5)
    # the remote, its right side seen along it, with B under it
    out += g('part', path('M410,62Q430,64 429,86Q428,104 410,108Z'))
    out += g('part', path('M386,8L404,14Q414,18 414,30V272Q414,282 404,286L386,292Z'), fill='url(#across)') + line('M402,120V270', 1.4, '#9ba3ab')
    out += g('part', box(384, 304, 32, 34, 4), fill='#e6e9ec') + box(384, 312, 18, 12, 2, fill='#c3c9cf')
    out += g('body', remote_face(342, 6, 52, 286)) + power(352.5, 19, 6)
    out += cross(368, 54.6, 15.5, 5) + button('A', 368, 97.6, 11, 12) + button('-', 355.4, 145.5, 5.6) + home(368, 146, 5.6) + button('+', 380.6, 146.5, 5.6)
    return out + dots(368, 183, 4, 6, 5, 1.15) + button('1', 368, 219.3, 8, 10) + button('2', 368, 243, 8, 10) + lamps(368, 265, 8, size=3.6)


def sideways():
    under = path('M16,186H566Q578,188 577,202L574,226Q571,243 554,243H232Q214,243 202,236C192,229 184,226 168,225L34,214Q16,212 15,200Z')
    face = path('M30,106H556Q572,106 575,120L579,176Q580,197 560,197H28Q8,197 9,176L13,120Q15,106 30,106Z')
    out = shadow(under, face) + g('part', path('M132,216H196Q194,240 184,255Q176,264 164,261Q146,256 132,216Z')) + g('body', under, fill='url(#side)')
    out += line('M20,209H200Q216,210 226,213H568', 1.4, '#9ba3ab') + line('M250,242Q252,226 268,226H560', 1.4, '#9ba3ab')
    out += g('body', face) + line('M24,188H564', 1.4, '#d5d9dd') + power(36, 164, 10) + cross(105.3, 154.5, 34.5, 10.8) + button('A', 186.3, 154.5, 19.5, 21)
    out += button('+', 277, 134.5, 9.6) + home(277, 154.8, 9) + button('-', 277, 175, 9.6) + dots(346, 154.5, 7, 4, 9.5, 1.8)
    return out + button('1', 417.5, 154.5, 14.5, 17) + button('2', 466, 154.5, 14.5, 17) + lamps(510, 154.5, 13, True, 5.5)


def classic():
    c = 292.5
    body = mirrored(c, (0, 97), (44, 97, 84, 84, 134, 83), (222, 82, 279, 138, 279, 207), (279, 282, 222, 336, 136, 335), (88, 334, 48, 321, 0, 321))
    out = line(f'M{c},318V372', 15, INK) + line(f'M{c},318V370', 10.5, '#e3e6e9') + line(f'M{c - 2},322V370', 2, '#fff') + g('small', box(c, 334, 22, 24, 4))
    out = shadow(path(body)) + out
    for m in (-1, 1):
        out += g('part', path(f'M{c + m * 104},92L{c + m * 112},66Q{c + m * 116},58 {c + m * 130},59C{c + m * 168},61 {c + m * 204},74 {c + m * 226},98Q{c + m * 232},108 {c + m * 224},116Z'))
        out += g('part', box(c + m * 67.4, 72, 42, 30, 9))
        out += text('R' if m > 0 else 'L', c + m * 162, 74.5, 14, turned=m * 13) + text('ZR' if m > 0 else 'ZL', c + m * 67.4, 68, 12)
    out += g('body', path(body))
    ridge = ((46, 108), (88, 95), (136, 94), (214, 93), (267, 144), (267, 207))
    out += ''.join(line(f'M{c},108 C' + ' '.join(f'{c + m * a},{b}' for a, b in ridge), 1.6, '#c9ced3') for m in (-1, 1))
    out += cross(123.5, 185.2, 46, 14.4)
    for s, x, y in (('x', 462.6, 151.7), ('a', 514, 187.4), ('b', 458.4, 223), ('y', 408, 188.4)):
        out += button(s, x, y, 20, 23)
    out += button('-', 252.6, 187.4, 11.5) + home(292.9, 187.4, 11.5) + button('+', 333.5, 187.4, 11.5)
    return out + stick(220.5, 267, 29, 8) + stick(364.5, 267, 29, 8)


DRAWN = {'gamepad': gamepad, 'pro': pro, 'gamecube': gamecube, 'nunchuk': nunchuk, 'sideways': sideways, 'classic': classic}


def browser():
    places = [os.path.join(os.environ.get(p, ''), *rest) for p in ('ProgramFiles(x86)', 'ProgramFiles') for rest in (('Microsoft', 'Edge', 'Application', 'msedge.exe'), ('Google', 'Chrome', 'Application', 'chrome.exe'))]
    return next((p for p in places + [shutil.which(n) or '' for n in ('chromium', 'google-chrome', 'chromium-browser')] if os.path.isfile(p)), None)


def main():
    from PIL import Image
    program = sys.argv[1] if len(sys.argv) > 1 else browser()
    if not program:
        sys.exit('no Chromium browser found: give its path')
    os.makedirs(OUT, exist_ok=True)
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
        sheet = ''.join(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W * LARGER}" height="{H * LARGER}" viewBox="0 0 {W} {H}" style="display:block">{DEFS if i == 0 else ""}{draw()}</svg>'
                        for i, draw in enumerate(DRAWN.values()))
        with open(t + '/all.html', 'w', encoding='utf-8') as f:
            f.write(f'<!DOCTYPE html><meta charset="utf-8"><body style="margin:0;background:transparent">{sheet}')
        subprocess.run([program, '--headless=new', '--disable-gpu', '--hide-scrollbars', '--no-first-run', f'--user-data-dir={t}/profile', '--default-background-color=00000000',
                        f'--window-size={W * LARGER},{H * LARGER * len(DRAWN)}', f'--screenshot={t}/all.png', 'file:///' + t.replace(os.sep, '/').lstrip('/') + '/all.html'],
                       check=True, capture_output=True, timeout=90)
        whole = Image.open(t + '/all.png').convert('RGBa')
        for i, name in enumerate(DRAWN):
            part = whole.crop((0, i * H * LARGER, W * LARGER, (i + 1) * H * LARGER)).resize((W, H), Image.LANCZOS).convert('RGBA')
            part.save(f'{OUT}/{name}.png', optimize=True)
            print(name, os.path.getsize(f'{OUT}/{name}.png') // 1024, 'KB')


if __name__ == '__main__':
    main()
