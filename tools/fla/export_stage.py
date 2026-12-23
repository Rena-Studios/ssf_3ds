#!/usr/bin/env python3
# export_stage.py <SuperSmashFlash.fla>: the VS stages, from their battle clips.
#
# In a battle clip (Final Destination: Symbol 967) "ground" is an invisible
# platform (Symbol 969, invisiplatform) that player 1's code is on ("this"
# there). Players stand on its bounds, at its _y; deaths, respawns and walls
# are measured from its _x, _y and _width. The picture is another clip
# (object1: Symbol 970) that keeps the same distance above the ground
# (here = |this._y - ground._y|). "range" is where the CPU heads back to
# (rangex = range._x). The players' clips (characterholder) start where they
# are placed; the blast lines are set by the clip's scripts.
#
# The battle clip is scaled on its page (the VS Mode page); the original's
# camera moves it there (panLeft()...) and never zooms.
#
# The names over the players (player1_mc, player2_mc: Symbols 226 and 227) are
# shapes, black, with a glow filter on their instances. They're drawn at their
# size on the 3DS, the original's 700 x 400 screen at HUD_SCALE, centred.
#
# Writes gfx/stages/<id>.png (the picture's clip drawn at 1:1, its own
# coordinates), gfx/stages/player<n>.png (the names), gfx/stages.t3s and
# source/stage.c.
import os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image
from export_fighters import Fla, clip_bounds, coverage, pieces, render, ROOT
from flatimeline import frame_at, instances, TEXT

# id, the VS Mode page's label for it, and the battle clip, in the page's order
STAGES = [('greenhills', 'Green Hill Zone', 'Sonic Level'), ('finaldestination', 'Final Destination', 'FinalDestination'),
          ('hyrule', 'Hyrule Temple', 'Hyrule Castle'), ('peachescastle', "Peach's Castle", 'Peaches Castle'),
          ('battlefield', 'Battlefield', 'Battlefield'), ('subcon', 'Subcon', 'Subcon_mc'),
          ('pokemonstadium', 'Pokemon Stadium', 'Pokemon Stadium'), ('whispywoods', 'Whispy Woods', 'Whispy Woods')]
# their buttons on the Level Select page, in the same order
BUTTONS = ['greenhills_btn', 'finaldest_btn', 'hyrule_btn', 'peachescastle_btn', 'battlefieldbutton', 'subcon_btn',
           'pokestadium_btn', 'whispywoods_btn']
MUSIC = ['emeraldhill', 'finaldestination', 'temple', 'mariosong', 'menu2', 'mariosong', 'pokemonsong', 'kirbysong']
TAGS = ['player1_mc', 'player2_mc', 'player3_mc', 'player4_mc']
SHEET_PIXELS = 700000  # of a stage's pictures in one atlas
TILE = 1000  # wider pictures are cut
FLASH_W, FLASH_H = 700, 400
TOP_W, TOP_H = 400, 240
HUD_SCALE = TOP_H / FLASH_H
HUD_X0 = (TOP_W - FLASH_W * HUD_SCALE) / 2

# A filter, after an instance's symbol number: 02 03 04 01 01 for a glow, 00 04
# 01 01 for a drop shadow, 3 zeros, RGBA, then floats: distance (unused by a
# glow), blur x, blur y, angle, 8 zeros, u32 quality, u32 strength in %.
FILTERS = {kind: re.compile(head + rb'\x00{3}(.{4})(.{16})\x00{8}(.{8})', re.S)
           for kind, head in (('glow', rb'\x02\x03\x04\x01\x01'), ('shadow', rb'\x00\x04\x01\x01'))}
SAMPLES = 16  # per 3DS pixel, for the filters


def page_matrix(fla, sym):
    """where the battle clip is placed on its page"""
    for key in sorted(k for k in fla.ole.listdir() if k[0].startswith('Page')):
        for o, i in instances(fla.ole.openstream(key).read()):
            if i['sym'] == sym: return i['matrix']
    raise SystemExit('the battle clip is on no page')


def read_filter(d, sym, kind):
    """the filter on the instance of sym in the clip d"""
    ins = instances(d)
    k = [i['sym'] for o, i in ins].index(sym)
    g = FILTERS[kind].search(d, ins[k][0], ins[k][0] + 200)
    assert g, 'Symbol %d has no %s' % (sym, kind)
    dist, bx, by, angle = struct.unpack('<4f', g.group(2))
    passes, strength = struct.unpack('<2I', g.group(3))
    return {'color': tuple(g.group(1)), 'distance': dist, 'angle': angle, 'blur': (bx, by),
            'passes': passes, 'strength': strength / 100}


def spread(mask, f):
    """a filter's blur on a mask (SAMPLES per 3DS pixel): a box blur, `passes` times, on the
    page's pixels (the clip's scale doesn't change it), times the strength"""
    for blur, axis in zip(f['blur'], (1, 0)):
        n = max(1, round(blur * HUD_SCALE * SAMPLES))
        for _ in range(f['passes']):
            mask = np.apply_along_axis(np.convolve, axis, mask, np.ones(n) / n, 'same')
    return np.minimum(mask * f['strength'], 1)


def tag(fla, battle, sym, scale):
    """a name with its glow at its size on the 3DS (scale: the battle clip's on
    the page): image, left, top (3DS pixels from the clip's origin)"""
    f = read_filter(fla.ole.openstream('Symbol %d' % battle).read(), sym, 'glow')
    N = SAMPLES
    k = scale * HUD_SCALE * N
    (none, ink, segs, kind, color), = pieces(fla, sym, 0, (k, 0, 0, k, 0, 0), [], True)
    xs = [v for s in segs for v in (s[0], s[2])]
    ys = [v for s in segs for v in (s[1], s[3])]
    x0, y0 = int(np.floor(min(xs) / N)) - 3, int(np.floor(min(ys) / N)) - 3
    x1, y1 = int(np.ceil(max(xs) / N)) + 3, int(np.ceil(max(ys) / N)) + 3
    w, h = x1 - x0, y1 - y0
    text = coverage(segs, x0 * N, y0 * N, w * N, h * N).astype(float)
    halo = spread(text, f)  # the text goes over it
    a = text + halo * (1 - text)
    rgb = text[..., None] * ink[:3] + (halo * (1 - text))[..., None] * np.array(f['color'][:3])
    a = a.reshape(h, N, w, N).mean((1, 3))
    rgb = rgb.reshape(h, N, w, N, 3).mean((1, 3)) / np.maximum(a, 1e-6)[..., None]
    out = np.dstack([rgb, a * 255]).round().clip(0, 255).astype(np.uint8)
    ys, xs = np.nonzero(out[..., 3])
    out = out[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    return Image.fromarray(out), x0 + int(xs.min()), y0 + int(ys.min())


def upright(im, x, y, m):
    """a picture (its top-left corner at x, y in its clip) placed with matrix m: turned or
    mirrored in advance when m does it by quarter turns. Its image, left, top and scales"""
    a, b, c, d, tx, ty = m
    w, h = im.size
    pts = [(a * u + c * v + tx, b * u + d * v + ty) for u, v in ((x, y), (x + w, y), (x + w, y + h), (x, y + h))]
    if abs(b) + abs(c) > abs(a) + abs(d):
        im = im.transpose(Image.TRANSPOSE)
        sx, sy = c, b
    else:
        sx, sy = a, d
    if sx < 0: im = im.transpose(Image.FLIP_LEFT_RIGHT)
    if sy < 0: im = im.transpose(Image.FLIP_TOP_BOTTOM)
    x0, y0 = min(p[0] for p in pts), min(p[1] for p in pts)
    return im, x0, y0, (max(p[0] for p in pts) - x0) / im.size[0], (max(p[1] for p in pts) - y0) / im.size[1]


def backdrop(fla, k):
    """the page's "backgroundpic" of the k-th stage: like upright(), in the page's pixels, with
    its edges mirrored as far as the 3DS screen shows past the page's sides"""
    page = next(key for key in sorted(k for k in fla.ole.listdir() if k[0].startswith('Page'))
                if any(i['name'] == 'backgroundpic' for o, i in instances(fla.ole.openstream(key).read())))
    pics = [i for o, i in instances(fla.ole.openstream(page).read()) if i['name'] == 'backgroundpic']
    im, x, y = render(fla, pieces(fla, pics[k]['sym'], 0, (1, 0, 0, 1, 0, 0), [], True))
    im, x, y, sx, sy = upright(im, x, y, pics[k]['matrix'])
    past = HUD_X0 / HUD_SCALE + 1
    left, right = (max(0, int(np.ceil(v / sx))) for v in (x + past, FLASH_W + past - (x + im.size[0] * sx)))
    if left or right:
        im = Image.fromarray(np.pad(np.asarray(im), ((0, 0), (left, right), (0, 0)), 'symmetric'))
        x -= left * sx
    # what's above and below the page is never seen
    top, bottom = max(0, int(-y / sy)), min(im.size[1], int(np.ceil((FLASH_H - y) / sy)))
    return im.crop((0, top, im.size[0], bottom)), x, y + top * sy, sx, sy


def stage(fla, clip):
    sym = fla.symbol(clip)
    d = fla.ole.openstream('Symbol %d' % sym).read()
    rng = None
    grounds, platforms, holders, pics = {}, {}, {}, []
    # all the text of each instance's clip events (its script can be in several pieces)
    ins = instances(d)
    byplace = {}
    for k, (o, i) in enumerate(ins):
        end = ins[k + 1][0] if k + 1 < len(ins) else len(d)
        byplace[(i['sym'], i['matrix'])] = ' '.join(t.group().decode('utf-16le') for t in TEXT.finditer(d, o, end))
    names = {fla.symbol(t) for t in TAGS}
    for l in fla.timeline(sym):
        f = frame_at(l, 0)
        if not f: continue
        for o in f['objects']:
            kind = fla.lib.get('Symbol %d' % o['sym'])
            n = re.match(r'(ground|platform)(\d*)$', o['name'])
            if kind == 'characterholder': holders[int(o['name'][-1]) - 1] = o
            elif kind == 'range': rng = o
            elif l['name'] == 'Background' and o['sym'] not in names:
                if n: (grounds if n.group(1) == 'ground' else platforms)[int(n.group(2) or 1)] = o
                r = pieces(fla, o['sym'], 0, (1, 0, 0, 1, 0, 0), [], True)
                r = render(fla, r) if r else None
                if r: pics.append(upright(*r, o['matrix']))
                if not n: assert '_parent.ground._y' in byplace[(o['sym'], o['matrix'])], (clip, o['name'])
    assert 'SSFplayer1.as' in byplace[(grounds[1]['sym'], grounds[1]['matrix'])]
    order = [i['sym'] for o, i in ins]
    first = next(k for k, (o, i) in enumerate(ins) if i['name'] == 'player1')
    text = ' '.join(t.group().decode('utf-16le') for t in TEXT.finditer(d))
    lines = {}
    for k in ('leftbounds', 'rightbounds', 'topbounds', 'bottombounds'):
        v = set(re.findall(k + r' = (\d+);', text))
        assert len(v) == 1, (clip, k, v)
        lines[k] = int(v.pop())
    box = lambda o: clip_bounds(fla, o['sym'], 0, o['matrix'])
    for o in list(grounds.values()) + list(platforms.values()):
        # the bounds start at its _y (and its _x, for a ground), which the scripts measure from
        assert (o in platforms.values() or abs(box(o)[0] - o['matrix'][4]) < 3) and abs(box(o)[1] - o['matrix'][5]) < 3, (clip, o['name'], box(o), o['matrix'])
    rb = clip_bounds(fla, rng['sym'], 0, rng['matrix'])
    return {'sym': sym, 'page': page_matrix(fla, sym), 'grounds': [grounds[k] for k in sorted(grounds)],
            'platforms': [platforms[k] for k in sorted(platforms)], 'box': box, 'pics': pics,
            'tagsover': order.index(fla.symbol(TAGS[1])) > first,
            'rangex': rng['matrix'][4], 'rangew': rb[2] - rb[0], 'lines': lines,
            'holders': [holders[i]['matrix'][4:] for i in range(4)]}


def main():
    fla = Fla(sys.argv[1])
    outdir = os.path.join(ROOT, 'gfx', 'stages')
    for f in os.listdir(outdir):
        if f.endswith('.png'): os.remove(os.path.join(outdir, f))
    for f in os.listdir(os.path.join(ROOT, 'gfx')):
        if re.match(r'stage.*\.t3s$', f): os.remove(os.path.join(ROOT, 'gfx', f))
    out = ['// Generated by tools/fla/export_stage.py from the FLA: do not edit.',
           '#include "stage.h"', '']
    g = lambda v: '%g' % round(v, 2)
    table = []
    for k, (sid, title, clip) in enumerate(STAGES):
        s = stage(fla, clip)
        sheets, area = [[]], 0

        def add(name, im):
            """a picture in the stage's atlases: (sheet, index)"""
            nonlocal area
            a = im.size[0] * im.size[1]
            if area + a > SHEET_PIXELS and sheets[-1]:
                sheets.append([]); area = 0
            im.save(os.path.join(outdir, '%s_%s.png' % (sid, name)))
            sheets[-1].append(name); area += a
            return len(sheets) - 1, len(sheets[-1]) - 1

        def placed(name, im, x, y, sx, sy):
            """its StagePics: one, or several side by side"""
            r, n = [], -(-im.size[0] // TILE)
            for t in range(n):
                part = im.crop((t * TILE, 0, min((t + 1) * TILE, im.size[0]), im.size[1]))
                sh, i = add(name if n == 1 else '%s%d' % (name, t), part)
                r.append('{%d, %d, %s, %s, %.4g, %.4g}' % (sh, i, g(x + t * TILE * sx), g(y), sx, sy))
            return r

        same = {}  # the same picture in several places
        pics = []
        for n, (im, x, y, sx, sy) in enumerate(s['pics']):
            key = (im.size, im.tobytes())
            if key in same:
                pics += [re.sub(r'^\{(\d+, \d+), [^,]*, [^,]*, .*', lambda m: '{%s, %s, %s, %.4g, %.4g}' % (m.group(1), g(x), g(y), sx, sy), same[key])]
                continue
            r = placed('pic%d' % n, im, x, y, sx, sy)
            if len(r) == 1: same[key] = r[0]
            pics += r
        back = placed('back', *backdrop(fla, k))
        tags = []
        for n, name in enumerate(TAGS):
            im, x, y = tag(fla, s['sym'], fla.symbol(name), s['page'][0])
            tags.append('{%d, %d, %d, %d}' % (add('player%d' % (n + 1), im) + (x, y)))
        files = ['stage_%s%s' % (sid, '' if n == 0 else '_%d' % (n + 1)) for n in range(len(sheets))]
        for name, ns in zip(files, sheets):
            open(os.path.join(ROOT, 'gfx', name + '.t3s'), 'w').write(
                '--atlas -f rgba8888 -z auto\n' + ''.join('stages/%s_%s.png\n' % (sid, n) for n in ns))
        boxes = lambda os_: ', '.join('{%s, %s, %s, %s}' % (g(b[0]), g(b[1]), g(b[2] - b[0]), g(b[3] - b[1])) for b in map(s['box'], os_)) or '{0, 0, 0, 0}'
        gm = s['grounds'][0]['matrix']
        out += ['static const char *const %s_sheets[] = {%s};' % (sid, ', '.join('"romfs:/gfx/%s.t3x"' % n for n in files)),
                'static const StagePic %s_pics[] = {%s};' % (sid, ', '.join(pics)),
                'static const StagePic %s_back[] = {%s};' % (sid, ', '.join(back)), '']
        table += ['\t{',
                '\t\t.name = "%s", .id = "%s", .music = "romfs:/music/%s.ogg",' % (title, sid, MUSIC[k]),
                '\t\t.btnx = %s, .btny = %s,' % tuple(map(g, page_matrix(fla, fla.symbol(BUTTONS[k]))[4:])),
                '\t\t.pagex = %s, .pagey = %s, .pagescale = %s, .pagescaley = %s,' % (
                    g(s['page'][4]), g(s['page'][5]), '%g' % round(s['page'][0], 4), '%g' % round(s['page'][3], 4)),
                '\t\t.x = %s, .y = %s,' % (g(gm[4]), g(gm[5])),
                '\t\t.grounds = {%s}, .ground_count = %d,' % (boxes(s['grounds']), len(s['grounds'])),
                '\t\t.platforms = {%s}, .platform_count = %d,' % (boxes(s['platforms']), len(s['platforms'])),
                '\t\t.rangex = %s, .rangew = %s,' % (g(s['rangex']), g(s['rangew'])),
                '\t\t.leftbounds = %d, .rightbounds = %d, .topbounds = %d, .bottombounds = %d,' % tuple(
                    s['lines'][n] for n in ('leftbounds', 'rightbounds', 'topbounds', 'bottombounds')),
                '\t\t.startx = {%s}, .starty = {%s},' % tuple(', '.join(g(h[i]) for h in s['holders']) for i in (0, 1)),
                '\t\t.sheets = %s_sheets, .sheet_count = %d,' % (sid, len(sheets)),
                '\t\t.pics = %s_pics, .pic_count = %d, .back = %s_back, .back_count = %d,' % (sid, len(pics), sid, len(back)),
                '\t\t.tags = {%s}, .tagsover = %s,' % (', '.join(tags), 'true' if s['tagsover'] else 'false'),
                '\t},']
        print('%s: %d grounds, %d platforms, %d pictures, %d sheets' % (sid, len(s['grounds']), len(s['platforms']), len(pics), len(sheets)))
    out += ['// in the order of the original\'s VS Mode page', 'const Stage stages[STAGE_COUNT] = {'] + table + ['};']
    open(os.path.join(ROOT, 'source', 'stage.c'), 'w').write('\n'.join(out) + '\n')


if __name__ == '__main__':
    main()
