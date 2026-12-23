#!/usr/bin/env python3
# export_hud.py <SuperSmashFlash.fla> <calisto-mt.ttf>: the damage meters and the
# clock of a VS battle, from each stage's battle clip.
#
# Each player has a clip on the battle clip (player1health: Symbol 199,
# player2health: Symbol 211, 213, 215), kept where it is on the screen while the
# battle clip pans (centerit()). In it:
#   - a clip (p1health_num: Symbol 203) with the text field "health"
#     (ground.health + "%"), Calisto MT, right-aligned;
#   - the text field "lives" ("x " + ground.lives), Calisto MT;
#   - "lifehead", an empty clip the character's <id>life clip is attached to.
# The holder is hidden once its player is out (dead). It has a drop shadow: one
# picture per glyph and per stock icon, drawn before the meter itself.
# The clock (Clock_mc: Symbol 53) has three text fields, "minuteshow",
# "secondshow" and "millishow", and a ":", with the same shadow.
# The clips' scale on the page differs a little from a stage to another (0.96 to
# 0.99, 0.87 wide on Battlefield). The places follow it; the glyphs and icons
# are Final Destination's everywhere.
#
# The text fields' fonts aren't in the FLA (Flash embeds them when it
# publishes), so the glyphs are drawn from the font file given, at their size
# on the 3DS. The font file itself stays out of the repository.
#
# The original's 700 x 400 screen is put on the top screen at HUD_SCALE,
# centred, its bottom on the screen's bottom.
#
# Writes gfx/hud/*.png, gfx/hud.t3s and source/hud.c.
import math, os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from export_fighters import Fla, ROOT, mul
from export_stage import HUD_SCALE, HUD_X0, SAMPLES, STAGES, page_matrix, read_filter, spread
from flatimeline import frame_at, instances, timeline

BATTLE = 'FinalDestination'
HOLDERS = ['player1health', 'player2health', 'player3health', 'player4health']
CLOCK = 'Clock_mc'
GUTTER = 2  # Flash's text field margin, field pixels
CHARS = '0123456789%x: '
# The single player modes' meters, where the published game has them on its page:
# scale, x and y of each holder and of the clock (the others are on the VS stages)
SOLO = [
    ('Multi-Man Melee', (.9072, .9753), [(96.55, 354.04), (254.25, 354.04), (411.91, 354.04), (569.65, 354.04)], (398.06, 32.68)),
    ('the long levels', (.977, .9771), [(52.18, 349.4), (221.92, 349.4), (391.73, 349.4), (561.53, 349.4)], (376.82, 27.51)),
    ('the targets', (1, 1), [(53.2, 351.65), (227, 351.65), (400.8, 351.65), (574.6, 351.65)], (385.5, 22.2)),
    ('the waiting room', (.9905, .9906), [(60.46, 350.53), (232.62, 350.53), (404.7, 350.53), (576.88, 350.53)], (389.58, 24.16)),
]


def static_text(d, text):
    """the static text in a clip, as text_field()"""
    enc = text.encode('utf-16le')
    font = 'Calisto MT'.encode('utf-16le')
    p = 0
    while True:
        p = d.index(b'\xff\xfe\xff\x00\x01\x00\x0c', p)
        q = p + 7
        if d[q + 2] == 10 and d[q + 3:q + 3 + len(font)] == font and d[q + 62:q + 62 + len(enc)] == enc: break
        p += 1
    m = struct.unpack_from('<6i', d, p - 48)
    left, right, top, bottom = (v / 20 for v in struct.unpack_from('<4i', d, p - 24))
    return {'matrix': tuple(v / 65536 for v in m[:4]) + (m[4] / 20, m[5] / 20), 'bounds': (left, top, right, bottom),
            'size': struct.unpack_from('<H', d, q)[0] / 20, 'font': 'Calisto MT', 'color': tuple(d[q + 23:q + 27]), 'align': 0}


def text_field(d, var):
    """the text field (CPicText) with this variable: matrix, bounds, size, font, colour, alignment"""
    key = b'\xff\xfe\xff' + bytes([len(var)]) + var.encode('utf-16le')
    p = d.find(key)
    if p < 0: return None
    m = struct.unpack_from('<6i', d, p - 48)
    left, right, top, bottom = (v / 20 for v in struct.unpack_from('<4i', d, p - 24))
    q = p + len(key)
    assert d[q] == 0x0c, 'text field %s: unexpected layout' % var
    size = struct.unpack_from('<H', d, q + 1)[0] / 20
    n = d[q + 3]
    font = d[q + 4:q + 4 + 2 * n].decode('utf-16le')
    q += 4 + 2 * n
    rgba = tuple(d[q:q + 4])
    align = d[q + 11]  # 0 left, 1 right, 2 centre (as in SWF)
    return {'matrix': (m[0] / 65536, m[1] / 65536, m[2] / 65536, m[3] / 65536, m[4] / 20, m[5] / 20),
            'bounds': (left, top, right, bottom), 'size': size, 'font': font, 'color': rgba, 'align': align}


def shadow(alpha, scale, f):
    """the drop shadow of a picture (its alpha) drawn at scale on the 3DS: image, and
    where it starts from the picture's top-left corner"""
    N, P = SAMPLES, 4  # P: pixels added around
    w, h = alpha.width * scale, alpha.height * scale
    big = alpha.resize((round(w * N), round(h * N)), Image.NEAREST)
    mask = np.zeros(((math.ceil(h) + 2 * P) * N, (math.ceil(w) + 2 * P) * N))
    d = f['distance'] * HUD_SCALE * N
    x, y = P * N + round(d * math.cos(f['angle'])), P * N + round(d * math.sin(f['angle']))
    mask[y:y + big.height, x:x + big.width] = np.asarray(big) / 255
    a = spread(mask, f).reshape(mask.shape[0] // N, N, -1, N).mean((1, 3)) * f['color'][3]
    out = np.zeros(a.shape + (4,), np.uint8)
    out[..., :3] = f['color'][:3]
    out[..., 3] = a.round()
    ys, xs = np.nonzero(out[..., 3])
    out = out[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    return Image.fromarray(out), int(xs.min()) - P, int(ys.min()) - P


def to_screen(m, x, y):
    a, b, c, d, tx, ty = m
    return HUD_X0 + (a * x + c * y + tx) * HUD_SCALE, (b * x + d * y + ty) * HUD_SCALE


def main():
    if len(sys.argv) != 3: raise SystemExit('usage: export_hud.py SuperSmashFlash.fla calisto-mt.ttf')
    fla = Fla(sys.argv[1])
    parts = {}  # each clip's fields: matrix in the clip, field
    for name in HOLDERS:
        sym = fla.symbol(name)
        d = fla.ole.openstream('Symbol %d' % sym).read()
        # the health number: the child clip with the "health" field, on the first frame
        for l in fla.timeline(sym):
            f = frame_at(l, 0)
            for o in (f['objects'] if f else []):
                t = text_field(fla.ole.openstream('Symbol %d' % o['sym']).read(), 'health')
                if t: health = (o['matrix'], t)
        head = [i['matrix'] for o, i in instances(d) if i['name'] == 'lifehead'][0]
        parts[name] = [health, ((1, 0, 0, 1, 0, 0), text_field(d, 'lives'))], head
    d = fla.ole.openstream('Symbol %d' % fla.symbol(CLOCK)).read()
    parts[CLOCK] = [((1, 0, 0, 1, 0, 0), t) for t in (text_field(d, 'minuteshow'), static_text(d, ':'),
                    text_field(d, 'secondshow'), text_field(d, 'millishow'))], None
    assert all(t['font'] == 'Calisto MT' for fields, _ in parts.values() for _, t in fields)

    def placed(battle):
        pm, out = page_matrix(fla, battle), {}
        for l in fla.timeline(battle):
            f = frame_at(l, 0)
            for o in (f['objects'] if f else []):
                out.setdefault(fla.lib.get('Symbol %d' % o['sym']), mul(pm, o['matrix']))
        return out

    battle = fla.symbol(BATTLE)
    base = placed(battle)
    fonts, stages = {}, []
    where = [(sid, placed(fla.symbol(clip))) for sid, _, clip in STAGES]
    for sid, (kx, ky), at, clock in SOLO:
        where.append((sid, {n: (kx, 0, 0, ky, x, y) for n, (x, y) in zip(HOLDERS + [CLOCK], at + [clock])}))
    for sid, at in where:
        holders = {}
        for name, (parts_, head) in parts.items():
            hm, fields = at[name], []
            for m, t in parts_:
                fm = mul(mul(hm, m), t['matrix'])
                em = round(t['size'] * mul(mul(base[name], m), t['matrix'])[0] * HUD_SCALE, 2)
                fonts.setdefault(em, None)
                x0, y0, x1, y1 = t['bounds']
                sx, sy = to_screen(fm, x0 + GUTTER, y0 + GUTTER)
                fields.append({'x': sx, 'y': sy, 'w': (x1 - x0 - 2 * GUTTER) * fm[0] * HUD_SCALE, 'em': em,
                               'align': t['align'], 'color': t['color']})
            holders[name] = fields, to_screen(mul(hm, head), 0, 0) if head else None
        stages.append((sid, holders))
    scale = base[HOLDERS[0]][0] * HUD_SCALE
    assert all(base[n][0] * HUD_SCALE == scale for n in HOLDERS)

    # they all have the same shadow
    bd = fla.ole.openstream('Symbol %d' % battle).read()
    drop = read_filter(bd, fla.symbol(HOLDERS[0]), 'shadow')
    for n in parts:  # (the clock's is at 45 degrees, the meters' at 44)
        f = read_filter(bd, fla.symbol(n), 'shadow')
        assert abs(f['angle'] - drop['angle']) < .02 and dict(f, angle=drop['angle']) == drop
    print('shadow:', drop)

    # the glyphs, at each size
    outdir = os.path.join(ROOT, 'gfx', 'hud')
    os.makedirs(outdir, exist_ok=True)
    for f in os.listdir(outdir):
        if f.endswith('.png'): os.remove(os.path.join(outdir, f))
    names, glyphs, metrics = [], {}, {}
    for k, em in enumerate(sorted(fonts)):
        font = ImageFont.truetype(sys.argv[2], em)
        metrics[em] = font.getmetrics()[0]
        for ch in CHARS:
            adv = font.getlength(ch)
            box = font.getbbox(ch, anchor='ls')
            img = -1
            if ch != ' ':
                x0, y0, x1, y1 = box
                im = Image.new('RGBA', (x1 - x0, y1 - y0), (255, 255, 255, 0))
                mask = Image.new('L', im.size, 0)
                ImageDraw.Draw(mask).text((-x0, -y0), ch, font=font, fill=255, anchor='ls')
                im.putalpha(mask)
                n = 'f%d_%02x' % (k, ord(ch))
                im.save(os.path.join(outdir, n + '.png'))
                names.append(n)
                img = len(names) - 1
                sh, sx, sy = shadow(mask, 1, drop)
                sh.save(os.path.join(outdir, 's' + n[1:] + '.png'))
                names.append('s' + n[1:])
                box = box[:2] + (sx, sy)
            glyphs[(em, ch)] = (img, box[0], box[1], adv) + tuple(box[2:])
    # the stock icons' shadows, in the order of the interface's pictures (gfx/ui.t3s)
    lifes = []
    for line in open(os.path.join(ROOT, 'gfx', 'ui.t3s')).read().split('\n')[1:]:
        if not line: continue
        if not line.endswith('life.png'):
            lifes.append((-1, 0, 0))
            continue
        icon = Image.open(os.path.join(ROOT, 'gfx', line)).convert('RGBA').getchannel('A')
        sh, sx, sy = shadow(icon, scale, drop)
        n = 's_' + os.path.basename(line)[:-4]
        sh.save(os.path.join(outdir, n + '.png'))
        names.append(n)
        lifes.append((len(names) - 1, sx, sy))
    with open(os.path.join(ROOT, 'gfx', 'hud.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n')
        for n in names: f.write('hud/%s.png\n' % n)

    out = ['// Generated by tools/fla/export_hud.py from SuperSmashFlash.fla: do not edit.',
           '#include "hud.h"', '']
    ems = sorted(fonts)
    for k, em in enumerate(ems):
        out.append('static const HudGlyph font%d[] = {%s};' % (k, ', '.join(
            '{%d, %g, %g, %g, %d, %d}' % (glyphs[(em, ch)][:3] + (round(glyphs[(em, ch)][3], 3),) + glyphs[(em, ch)][4:])
            for ch in CHARS)))
    out.append('const HudFont hud_fonts[%d] = {%s};' % (len(ems), ', '.join(
        '{font%d, %d}' % (k, metrics[em]) for k, em in enumerate(ems))))
    out.append('const char hud_chars[] = "%s";' % CHARS)
    out.append('const HudShadow hud_lifeshadows[%d] = {%s};' % (len(lifes), ', '.join('{%d, %d, %d}' % s for s in lifes)))
    def field(f):
        return '{%g, %g, %g, %d, %d, 0x%02x%02x%02x%02x}' % (round(f['x'], 2), round(f['y'], 2), round(f['w'], 2),
            ems.index(f['em']), f['align'], f['color'][3], f['color'][2], f['color'][1], f['color'][0])
    out.append('const HudPlayer hud_players[%d][%d] = {' % (len(stages), len(HOLDERS)))
    for sid, holders in stages:
        out.append('\t{ // %s' % sid)
        for n in HOLDERS:
            fields, head = holders[n]
            out.append('\t\t{%s, %s, %g, %g, %g},' % (field(fields[0]), field(fields[1]),
                round(head[0], 2), round(head[1], 2), round(scale, 4)))
        out.append('\t},')
    out.append('};')
    out.append('const HudClock hud_clocks[%d] = {' % len(stages))
    for sid, holders in stages:
        out.append('\t{%s},' % ', '.join(field(f) for f in holders[CLOCK][0]))
    out.append('};')
    out.append('const char hud_sheet_path[] = "romfs:/gfx/hud.t3x";')
    open(os.path.join(ROOT, 'source', 'hud.c'), 'w').write('\n'.join(out) + '\n')
    print('hud: %d glyph images, sizes %s' % (len(names), ems))


if __name__ == '__main__':
    main()
