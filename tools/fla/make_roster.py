#!/usr/bin/env python3
"""Makes gfx/roster.t3s and source/roster_gfx.c: each character standing and in one
of its moves, for the bottom screen and the character select, and the select's hand.

    tools/fla/make_roster.py

The pictures are the ones export_fighters.py wrote (gfx/<character>/): run it after."""
import os, re
from PIL import Image

R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..') + '/'
# the picture of the move, by its number in the character's list
MOVE = dict(mario=24, pikachu=24, blade=25, samus=28, link=22, captainfalcon=28, sheik=14, zelda=24, kirby=50, fox=25, megaman=16,
            sonic=41, tails=28, knuckles=22, luigi=28, jigglypuff=27, cloud=12, crono=10, naruto=13, shadow=12, supersonic=43,
            zero=25, younglink=18, inuyasha=14, gameandwatch=12, mewtwo=33, mrincredible=17, blue=22, lloyd=5, metaknight=10)
HAND = """
..##............
.#oo#...........
.#oo#...........
.#oo#...........
.#oo#...........
.#oo####........
.#oo#oo####.....
.#oo#oo#oo###...
##oo#oo#oo#oo#..
#o#oooo#oo#oo#..
#oo#ooooooooo#..
#ooooooooooooo#.
.#oooooooooooo#.
.#oooooooooooo#.
..#oooooooooo#..
..#oooooooooo#..
...#oooooooo#...
...##########...
""".split()

src = open(R + 'source/fighter_gfx.c').read()


def array(name):
    m = re.search(r'\b' + name + r'\[[^\]]*\] = \{(.*?)\};', src, re.S)
    return [[float(v) for v in t.split(',')] for t in re.findall(r'\{([^{}]*)\}', m[1])]


def files(sheet):
    return [l.strip() for l in open(R + 'gfx/' + sheet) if l.strip() and not l.startswith('-')]


hand = Image.new('RGBA', (max(map(len, HAND)), len(HAND)))
for y, row in enumerate(HAND):
    for x, c in enumerate(row):
        if c != '.': hand.putpixel((x, y), (40, 20, 50, 255) if c == '#' else (255, 255, 255, 255))
os.makedirs(R + 'gfx/roster', exist_ok=True)
hand.save(R + 'gfx/roster/hand.png')

sheet, lines = ['roster/hand.png'], []
for m in re.finditer(r'\n\t\{"(\w+)", (\w+)_sheets, \d+, (\w+)_images', src):
    who = m[1]
    images = array(m[3] + '_images')
    atlases = [files(p[len('romfs:/gfx/'):].replace('.t3x', '.t3s'))
               for p in re.findall(r'"([^"]+)"', re.search(r'\b' + m[2] + r'_sheets\[[^\]]*\] = \{(.*?)\}', src, re.S)[1])]
    row = []
    for n in (int(array(who + '_standing')[0][0]), MOVE[who]):
        _, _, w, h, atlas, index = images[n]
        row.append('{%d, %d, %d}' % (len(sheet), w, h))
        sheet.append(atlases[int(atlas)][int(index)])
    lines.append('\t{"%s", {%s}},' % (who, ', '.join(row)))

open(R + 'gfx/roster.t3s', 'w').write('--atlas -f rgba8888 -z auto\n' + '\n'.join(sheet) + '\n')
open(R + 'source/roster_gfx.c', 'w').write('// Made by tools/fla/make_roster.py: do not edit.\n#include "roster.h"\n\n'
                                           'const RosterEntry roster_gfx[] = {\n%s\n};\nconst int roster_gfx_count = %d;\n' % ('\n'.join(lines), len(lines)))
print(len(lines), 'characters,', len(sheet), 'pictures')
