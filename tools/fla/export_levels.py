#!/usr/bin/env python3
# export_levels.py <SuperSmash.swf>: what only the single player modes have, from
# the published game: the levels of Adventure Mode, the races, the targets'
# building and each character's eight targets, All-Star's waiting room, the
# enemies, Master Hand and Crazy Hand. gfx/levels/*.png, gfx/level_*.t3s,
# source/levels.c, source/level_ids.h.
#
# Their scripts are translated by hand (source/level.c, source/boss.c).
import math, os, re, shutil, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cairo
from PIL import Image
from swf import ID, PLAIN, Swf, mul, to_pil

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
K = .6            # the page on the top screen
BOXES = (278, 2950, 2972, 2916, 2863, 265)  # clips that are never seen: boxes to stand on, empty clips
PLAYER = 265
# name, the page's label, its battle clip's frame, what it's called, its music
LEVELS = [
    ('smw', 'smw', 1, 'Super Mario World', 'mariosong'),
    ('island', 'island', 1, 'Floating Islands', 'allstarmusic'),
    ('race1', 'racetofinish1', 1, 'Race to the Finish!', 'emeraldhill'),
    ('race2', 'racetofinish2', 1, 'Race to the Finish!', 'emeraldhill'),
    ('targets', 'mariotarget', 0, 'Target Test', 'targets'),
    ('waiting', 'allstarlev', 0, 'All-Star Mode', 'allstarmusic'),
]
# the enemies' clips, what they do (their load scripts): speeds, on the ground,
# damage, how far they see, and what's done out of sight: 0 nothing, 1 checkhit(),
# 2 checkhit() and checkground()
ENEMIES = {
    3241: ('koopa', 2, 4, True, 4, 750, 0), 3248: ('bill', 4, 4, False, 6, 750, 0), 3256: ('spiny', 2, 4, True, 4, 750, 0),
    3286: ('green', 4, 4, False, 3, 550, 2), 3292: ('blue', 4, 5, False, 4, 650, 2), 3298: ('red', 2, 2, False, 6, 450, 2),
    3303: ('walker', 4, 4, True, 3, 200, 2), 3332: ('badnik', 4, 5, False, 4, 750, 1),
}
TARGET_CHARS = ['blade', 'captainfalcon', 'fox', 'kirby', 'knuckles', 'link', 'mario', 'megaman', 'pikachu', 'samus', 'zelda', 'sonic', 'tails', 'blue',
                'cloud', 'crono', 'gameandwatch', 'inuyasha', 'jigglypuff', 'lloyd', 'luigi', 'mewtwo', 'incredible', 'naruto', 'shadow', 'supersonic',
                'younglink', 'zero']
CLIPS = {'incredible': 'mrincredible'}
g = lambda v: ('%g' % round(v, 2)).replace('-0', '0') if abs(v) < .005 else '%g' % round(v, 2)


class Sheets:
    """pictures shared out between atlases of 1024 x 1024 at most"""
    def __init__(self, name, top):
        self.name, self.top, self.sheets, self.room, self.seen = name, top, [[]], 0, {}

    def add(self, im):
        k = (im.size, im.tobytes())
        if k in self.seen: return self.seen[k]
        px = (im.size[0] + 2) * (im.size[1] + 2)
        if self.room + px > 860000: self.sheets.append([]); self.room = 0
        self.room += px
        n = '%s_%d_%02d.png' % (self.name, len(self.sheets), len(self.sheets[-1]))
        im.save(os.path.join(self.top, n))
        self.sheets[-1].append(n)
        self.seen[k] = len(self.sheets) - 1, len(self.sheets[-1]) - 1
        return self.seen[k]

    def files(self): return ['level_%s%s' % (self.name, '_%d' % (i + 1) if i else '') for i in range(len(self.sheets))]

    def write(self, fmt='rgba8888'):
        for f, names in zip(self.files(), self.sheets):
            open(os.path.join(ROOT, 'gfx', f + '.t3s'), 'w').write('--atlas -f %s -z auto\n' % fmt + ''.join('levels/%s\n' % n for n in names))
        print('%s: %s pictures' % (self.name, [len(n) for n in self.sheets]))


def main():
    s = Swf(sys.argv[1])
    top = os.path.join(ROOT, 'gfx', 'levels')
    shutil.rmtree(top, ignore_errors=True); os.makedirs(top)
    for f in os.listdir(os.path.join(ROOT, 'gfx')):
        if f.startswith('level_') and f.endswith('.t3s'): os.remove(os.path.join(ROOT, 'gfx', f))

    def corners(r, m):
        x0, y0, x1, y1 = r
        a, b, c, d, x, y = m
        p = [(a * u + c * v + x, b * u + d * v + y) for u in (x0, x1) for v in (y0, y1)]
        return min(q[0] for q in p), min(q[1] for q in p), max(q[0] for q in p), max(q[1] for q in p)

    def union(rs):
        rs = [r for r in rs if r]
        return (min(r[0] for r in rs), min(r[1] for r in rs), max(r[2] for r in rs), max(r[3] for r in rs)) if rs else None

    def bounds(i, m, t=0):
        """a clip's bounds at its frame t (what hitTest() compares)"""
        k = s.kind(i)
        if k == 'shape': return corners(s.shape(i)[0], m)
        if k == 'sprite' and s.sprite(i):
            fr = s.sprite(i)
            return union([bounds(o['id'], mul(m, o['m']), t - o['since']) for o in fr[t % len(fr)].values()])
        return None

    def draw(what, m, scale):
        """a picture drawn around the origin: image, left, top. what: (id, frame) or a frame's objects"""
        b = union([bounds(o['id'], mul(m, o['m']), t - o['since']) for o, t in what])
        if not b: return None
        x0, y0 = math.floor(b[0] * scale) - 2, math.floor(b[1] * scale) - 2
        w, h = math.ceil(b[2] * scale) + 2 - x0, math.ceil(b[3] * scale) + 2 - y0
        sf = cairo.ImageSurface(cairo.FORMAT_ARGB32, w, h)
        cr = cairo.Context(sf); cr.translate(-x0, -y0); cr.scale(scale, scale)
        for o, t in what: s.frame(cr, {1: o}, t, m, PLAIN)
        im = to_pil(sf); q = im.getchannel('A').getbbox()
        return (im.crop(q), x0 + q[0], y0 + q[1]) if q else None

    rect = lambda r: '{%s}' % ', '.join(map(g, r)) if r else '{0, 0, 0, 0}'
    box = lambda r: '{%s}' % ', '.join(map(g, (r[0], r[1], r[2] - r[0], r[3] - r[1])))
    linear = lambda m: tuple(m[:4]) + (0.0, 0.0)
    out = ['// Generated by tools/fla/export_levels.py from the published game: do not edit.', '#include <stddef.h>', '#include "level.h"', '']
    order = list(ENEMIES)
    enemysheets, rows, scales = Sheets('enemies', top), [], {}

    # --- the levels ---
    table = []
    for name, label, clip, title, music in LEVELS:
        for t in range(s.labels[label], s.labels[label] + 4):
            page = {o['name']: o for o in s.root[t].values() if o['name']}
            if 'stage' in page and len(s.sprite(page['stage']['id'])) > clip: break
        pm, f = page['stage']['m'], s.sprite(page['stage']['id'])[clip]
        named = {o['name']: o for o in f.values() if o['name']}
        kx, ky = pm[0] * K, pm[3] * K
        sheets, pics, back = Sheets(name, top), [], []
        # the backdrop, on the page
        b = s.picture({1: page['backgroundpic']}, t, K, (400 / K, 400), (50 / 3, 0))
        n = sheets.add(b)
        back.append('{%d, %d, %s, 0, %.6g, %.6g}' % (n + (g(50 / 3), 1 / K, 1 / K)))
        for d, o in sorted(f.items()):
            if s.kind(o['id']) != 'sprite' or o['id'] in BOXES or o['id'] in ENEMIES or not (o['name'] or '').startswith(('object', 'ground', 'platform')): continue
            r = draw([(dict(o, m=linear(o['m']), since=0), 0)], ID, kx)
            if not r: continue
            im, x, y = r
            for u in range(0, im.size[0], 1000):
                for v in range(0, im.size[1], 1000):
                    part = im.crop((u, v, min(u + 1000, im.size[0]), min(v + 1000, im.size[1])))
                    q = part.getchannel('A').getbbox()
                    if not q: continue
                    part = part.crop(q)
                    pics.append('{%d, %d, %s, %s, %.6g, %.6g}' % (sheets.add(part) + (g(o['m'][4] + (x + u + q[0]) / kx), g(o['m'][5] + (y + v + q[1]) / kx), 1 / kx, 1 / kx)))
        solid = {}
        for n_, o in named.items():
            q = re.match(r'(ground|platform)(\d*)$', n_)
            if q: solid[(q[1], int(q[2] or 0))] = bounds(o['id'], o['m'])
        grounds = [solid[k] for k in sorted(solid) if k[0] == 'ground' and not (name == 'targets' and k[1] in (2, 3))]
        plats = [solid[k] for k in sorted(solid) if k[0] == 'platform']
        walls = [solid[('ground', 3)], solid[('ground', 2)]] if name == 'targets' else None
        if walls: grounds += walls  # (they're stood on and block too)
        gr, rg = named['ground'], named.get('range')
        rb = bounds(rg['id'], rg['m']) if rg else grounds[0]
        spots, order_ = [], []
        for n_, o in named.items():
            q = re.match(r'enemy(\d+)$', n_)
            if q: order_.append((int(q[1]), o))
        for n_, o in sorted(order_, key=lambda e: e[0]):
            scales.setdefault(o['id'], (o['m'][0], kx))
            assert abs(scales[o['id']][0] - o['m'][0]) < .01 and abs(scales[o['id']][1] - kx) < .001
            spots.append('{%d, %s, %s}' % (order.index(o['id']), g(o['m'][4]), g(o['m'][5])))
        p = named['player1']
        # what ends the level, and the place that gives a life
        goal, kind, life = None, 'GOAL_NONE', None
        if name == 'smw': goal, kind, life = named['object2'], 'GOAL_TOUCH', named['object3']
        if name == 'island': goal, kind = named['object2'], 'GOAL_TOUCH'
        if name == 'waiting': goal, kind = named['object2'], 'GOAL_DOOR'
        if name.startswith('race'): goal, kind = named['ground17'], 'GOAL_FEET'
        out.append('static const char *const %s_sheets[] = {%s};' % (name, ', '.join('"romfs:/gfx/%s.t3x"' % f_ for f_ in sheets.files())))
        out.append('static const StagePic %s_pics[] = {%s};' % (name, ', '.join(pics)))
        out.append('static const StagePic %s_back[] = {%s};' % (name, ', '.join(back)))
        if spots: out.append('static const EnemySpot %s_enemies[] = {%s};' % (name, ', '.join(spots)))
        script = BOUNDS[name]
        table.append('\n'.join([
            '\t{ // %s' % name,
            '\t\t.stage = {',
            '\t\t\t.name = "%s", .id = "%s", .music = "romfs:/music/%s.ogg",' % (title, name, music),
            '\t\t\t.pagex = %s, .pagey = %s, .pagescale = %.4g, .pagescaley = %.4g,' % (g(pm[4]), g(pm[5]), pm[0], pm[3]),
            '\t\t\t.x = %s, .y = %s,' % (g(gr['m'][4]), g(gr['m'][5])),
            '\t\t\t.grounds = {%s}, .ground_count = %d,' % (', '.join(map(box, grounds)), len(grounds)),
            '\t\t\t.platforms = {%s}, .platform_count = %d,' % (', '.join(map(box, plats)) or '{0}', len(plats)),
            '\t\t\t.rangex = %s, .rangew = %s,' % (g(rg['m'][4] if rg else gr['m'][4]), g(rb[2] - rb[0])),
            '\t\t\t.leftbounds = %d, .rightbounds = %d, .topbounds = %d, .bottombounds = %d,' % script,
            '\t\t\t.startx = {%s}, .starty = {%s},' % (g(p['m'][4]), g(p['m'][5])),
            '\t\t\t.sheets = %s_sheets, .sheet_count = %d,' % (name, len(sheets.sheets)),
            '\t\t\t.pics = %s_pics, .pic_count = %d, .back = %s_back, .back_count = 1,' % (name, len(pics), name),
            '\t\t},',
            '\t\t.playerscale = %s,' % g(p['m'][0]),
            '\t\t.enemies = %s, .enemy_count = %d,' % (name + '_enemies' if spots else 'NULL', len(spots)),
            '\t\t.goal = %s, .goalbox = %s, .has_life = %s, .lifebox = %s,' % (
                kind, box(bounds(goal['id'], goal['m'])) if goal else '{0, 0, 0, 0}', 'true' if life else 'false', box(bounds(life['id'], life['m'])) if life else '{0, 0, 0, 0}'),
            '\t\t.pushes = %s, .pushleft = %s, .pushright = %s,' % (('true', g(walls[0][2]), g(named['ground2']['m'][4])) if walls else ('false', '0', '0')),
            '\t},']))
        sheets.write('rgba5551' if name in ('smw', 'island') else 'rgba8888')
        print('%s: %d grounds, %d platforms, %d enemies, %d pictures' % (name, len(grounds), len(plats), len(spots), len(pics)))
    out += ['const Level levels[LEVEL_COUNT] = {'] + table + ['};', '']

    # --- the enemies ---
    kinds = []
    for i, (name, xs, ys, ground, damage, sight, always) in ENEMIES.items():
        em, kx = scales[i]
        m, fr = (em, 0, 0, em, 0, 0), s.sprite(i)
        alive = sorted(fr[0].items())
        stance = next((o for _, o in alive if o['name'] == 'stance'), None)
        attack = next(o for _, o in alive if o['name'] == 'attackbox')
        body = stance or alive[0][1]
        sm = body['m']
        # turned right (_xscale positive); its own scripts turn it around its origin
        right = dict(body, m=(abs(sm[0]),) + tuple(sm[1:4]) + (0, 0), since=0) if stance else dict(body, m=linear(sm), since=0)
        rows, n = [], len(s.sprite(body['id']))
        for t in range(n):
            r = draw([(right, t)], m, kx)
            b = bounds(body['id'], mul(m, right['m']), t)
            rows.append('{%d, %d, %d, %s}' % (((enemysheets.add(r[0])[1], r[1], r[2]) if r else (-1, 0, 0)) + (rect(b),)))
        out.append('static const EnemyFrame %s_stance[] = {%s};' % (name, ', '.join(rows)))
        rows = []
        for t in range(1, len(fr)):
            r = draw([(o, t) for _, o in sorted(fr[t].items()) if o['id'] not in BOXES], m, kx)
            rows.append('{%d, %d, %d, {0, 0, 0, 0}}' % ((enemysheets.add(r[0])[1], r[1], r[2]) if r else (-1, 0, 0)))
        out.append('static const EnemyFrame %s_dead[] = {%s};' % (name, ', '.join(rows)))
        whole = union([bounds(o['id'], mul(m, o['m']), 0) for _, o in alive])
        kinds.append('\t{"%s", %d, %d, %s, %d, %d, %d, %s, %s, %s, %s, %s, %s_stance, %d, %s_dead, %d}, // %d' % (
            name, xs, ys, 'true' if ground else 'false', damage, sight, always, 'true' if stance else 'false', 'true' if sm[0] < 0 and stance else 'false',
            g(em * sm[4]) + ', ' + g(em * sm[5]), rect(bounds(attack['id'], mul(m, attack['m']))), rect(whole), name, n, name, len(fr) - 1, i))
    assert len(enemysheets.sheets) == 1
    enemysheets.write()
    out += ['const EnemyKind enemy_kinds[ENEMY_COUNT] = {'] + kinds + ['};', '']

    # --- the targets ---
    targetsheets = Sheets('targetart', top)
    paths, pathrows, lists = {}, [], []
    # a target breaking: its six frames, around its middle
    still = next(o for o in s.sprite(next(o for o in s.root[s.labels['mariotarget']].values() if o['name'] == 'stage')['id'])[0].values() if o['id'] == 3111)
    level = next(o for o in s.root[s.labels['mariotarget']].values() if o['name'] == 'stage')
    kt = level['m'][0] * K
    c0 = bounds(3111, linear(still['m']))
    mid = ((c0[0] + c0[2]) / 2, (c0[1] + c0[3]) / 2)
    rows = []
    for t in range(len(s.sprite(3111))):
        r = draw([(o, t) for _, o in sorted(s.sprite(3111)[t].items())], tuple(still['m'][:4]) + (-mid[0], -mid[1]), kt)
        rows.append('{%d, %d, %d}' % ((targetsheets.add(r[0])[1], r[1], r[2]) if r else (-1, 0, 0)))
    out.append('const ScreenPic target_pics[TARGET_FRAMES] = {%s};' % ', '.join(rows))
    out.append('const Rect target_box = %s;' % rect((c0[0] - mid[0], c0[1] - mid[1], c0[2] - mid[0], c0[3] - mid[1])))
    for ch in TARGET_CHARS:
        t0 = s.labels[ch + 'target']
        st = next(o for o in s.root[t0].values() if o['name'] == 'stage')
        f = s.sprite(st['id'])[0]
        row = []
        for n in range(1, 9):
            o = next(o for o in f.values() if o['name'] == 'target%d' % n)
            fr = s.sprite(o['id'])
            if o['id'] == 3111:
                b = bounds(o['id'], o['m']); where = [((b[0] + b[2]) / 2, (b[1] + b[3]) / 2)]
            else:
                where = []
                for t in range(len(fr)):
                    b = bounds(o['id'], o['m'], t) or b; where.append(((b[0] + b[2]) / 2, (b[1] + b[3]) / 2))
                w = b[2] - b[0]
                assert abs(w - (c0[2] - c0[0])) < 15, (ch, n, w)  # (they turn as they go: their bounds grow a little)
            key = tuple((round(x, 1), round(y, 1)) for x, y in where)
            if key not in paths:
                paths[key] = len(paths)
                pathrows.append('static const TargetPoint path%d[] = {%s};' % (paths[key], ', '.join('{%g, %g}' % q for q in key)))
            row.append('{path%d, %d}' % (paths[key], len(key)))
        lists.append('\t{"%s", {%s}},' % (CLIPS.get(ch, ch), ', '.join(row)))
    targetsheets.write()
    out += pathrows + ['const TargetSet target_sets[TARGET_SETS] = {'] + lists + ['};', '']
    print('targets: %d sets, %d paths, %d points' % (len(lists), len(paths), sum(map(len, paths))))

    # --- Master Hand and Crazy Hand ---
    st = next(o for t in range(s.labels['masterhand'], s.labels['masterhand'] + 2) for o in s.root[t].values() if o['name'] == 'stage')
    f = {o['name']: o for o in s.sprite(st['id'])[1].values() if o['name']}
    number = lambda at: at[0] * 1000 + at[1]
    for h, n in enumerate(('enemy1', 'enemy2')):
        o, fr = f[n], s.sprite(f[n]['id'])
        hands = Sheets(('masterhand', 'crazyhand')[h], top)
        m = linear(o['m'])
        images, frames = [], []
        k = 1 / abs(o['m'][0])  # at its bitmaps' size
        for t in range(len(fr)):
            # how many frames its inner clip plays while it's stopped there
            inner = max([len(s.sprite(q['id'])) for q in fr[t].values() if s.kind(q['id']) == 'sprite' and q['name'] == 'stance'] + [1]) if t in (0, 137, 186) else 1
            seen = [q for _, q in sorted(fr[t].items()) if q['id'] not in BOXES]
            first, pair = len(images), []
            for u in range(inner):
                # (the shots, far from the hand, are a picture of their own)
                for part in ([q for q in seen if q['name'] != 'attackbox'], [q for q in seen if q['name'] == 'attackbox']):
                    r = draw([(dict(q, since=t) if t in (0, 137, 186) else q, t + u) for q in part], m, k) if part else None
                    pair.append('{%d, %d, %d}' % ((number(hands.add(r[0])), r[1], r[2]) if r else (-1, 0, 0)))
                images.append('{%s}' % ', '.join(pair)); pair = []
            part = lambda who: next((bounds(q['id'], mul(m, q['m']), t - q['since']) for q in fr[t].values() if q['name'] == who), None)
            whole = union([bounds(q['id'], mul(m, q['m']), t - q['since']) for q in fr[t].values()])
            a, b = part('stance'), part('attackbox')
            frames.append('\t{%d, %d, %s, %s, %s, %s, %s},' % (first, inner, rect(whole), 'true' if a else 'false', rect(a), 'true' if b else 'false', rect(b)))
        out.append('static const ScreenPic hand%d_images[][2] = {%s};' % (h, ', '.join(images)))
        assert len(hands.sheets) <= 2
        hands.write()
        out += ['static const HandFrame hand%d_frames[] = {' % h] + frames + ['};']
    out.append('const HandGfx hand_gfx[2] = {%s};' % ', '.join('{%s, %s, %s, {"romfs:/gfx/level_%s.t3x", "romfs:/gfx/level_%s_2.t3x"}, hand%d_images, hand%d_frames}' % (
        g(f[n]['m'][4]), g(f[n]['m'][5]), g(abs(f[n]['m'][0])), ('masterhand', 'crazyhand')[h], ('masterhand', 'crazyhand')[h], h, h)
                                                               for h, n in enumerate(('enemy1', 'enemy2'))))
    open(os.path.join(ROOT, 'source', 'levels.c'), 'w').write('\n'.join(out) + '\n')
    ids = ['// Generated by tools/fla/export_levels.py from the published game: do not edit.', '#ifndef LEVEL_IDS_H', '#define LEVEL_IDS_H', '',
           'enum { %s, LEVEL_COUNT };' % ', '.join('LEVEL_' + l[0].upper() for l in LEVELS),
           'enum { %s, ENEMY_COUNT };' % ', '.join('ENEMY_' + e[0].upper() for e in ENEMIES.values()),
           'enum { TARGET_SETS = %d, TARGET_FRAMES = %d };' % (len(lists), len(s.sprite(3111))), '', '#endif']
    open(os.path.join(ROOT, 'source', 'level_ids.h'), 'w').write('\n'.join(ids) + '\n')


# the blast lines: ground.leftbounds, rightbounds, topbounds, bottombounds in each clip's frame script
BOUNDS = {
    'smw': (600, 9700, 1000, 800), 'island': (1400, 700, 5000, 800), 'race1': (600, 5000, 2000, 2000), 'race2': (600, 5000, 2000, 2000),
    'targets': (99999999,) * 4, 'waiting': (600, 600, 600, 600),
}

if __name__ == '__main__':
    main()
