# export_fighters.py: the characters' animations from the original's FLA
#
#   python3 tools/fla/export_fighters.py <SuperSmashFlash.fla>
#
# (ssftitlelogo1.png, next to the FLA in the source, is the title logo.)
#
# For each character clip (mario_MC...), each pose label (standing, running...)
# is played like Flash would: the pose's clip, its layers, motion tweens (with
# ease), nested clips, and the script that ends it (stop(), or
# _parent.gotoAndPlay("falling")). Each frame is drawn at 1:1 in the
# character's coordinates (bitmaps not smoothed, as in the FLA) and written to
# gfx/<character>/NN.png, listed in gfx/<character>.t3s, with the frame table
# in source/fighter_gfx.c (a character with many images gets several atlases:
# <character>_2.t3s...). Every character clip of the FLA is exported (a clip
# with Poses, Detection and Labels layers and the pose labels). Coordinates are relative to the feet (the middle
# top of the "feet" detection box: where the ground is).
#
# Each frame also gets the clip's bounds, as hitTest() sees them: the game tests
# the character clip (player1.player1) against the other's "attackbox", and the
# ground against the player. Each pose gets its own "attackbox" and "feet"
# detection boxes (an attackbox is there for the whole pose).
import math, os, re, shutil, sys
import numpy as np
import olefile
from PIL import Image

sys.path.insert(0, os.path.dirname(__file__))
from flabmp import decode
from flalib import library
from flashape import find_shapes
from flatimeline import timeline, length, frame_at, instances

ROOT = os.path.join(os.path.dirname(__file__), '..', '..')
# images per atlas (pixels): a 3DS texture is at most 1024 x 1024, and the packing wastes some
SHEET_PIXELS = 600000
# feet when a clip has no "feet" box: where mario_MC's is
DEFAULT_FEET = (14.8, 36.5, 32.8, 37.3)
DEFAULT_FEET_REL = (-9, 0, 9, 0.8)
# the labels of the character clips, in source/fighter.h's Pose order
POSES = ['standing', 'running', 'ducking', 'jumping', 'falling', 'attacknormal', 'attackforward',
         'attackup', 'attackdown', 'rolling', 'hurt']
POSE_ENUM = dict(zip(POSES, ['STAND', 'RUN', 'DUCK', 'JUMP', 'FALL', 'ATTACK_NORMAL', 'ATTACK_FORWARD',
                             'ATTACK_UP', 'ATTACK_DOWN', 'ROLL', 'HURT']))


def mul(m, n):
    """m after n (both a b c d tx ty: x' = a x + c y + tx, y' = b x + d y + ty)"""
    a, b, c, d, tx, ty = m
    A, B, C, D, TX, TY = n
    return (a * A + c * B, b * A + d * B, a * C + c * D, b * C + d * D, a * TX + c * TY + tx, b * TX + d * TY + ty)


def inv(m):
    a, b, c, d, tx, ty = m
    k = a * d - b * c
    ia, ib, ic, id_ = d / k, -b / k, -c / k, a / k
    return (ia, ib, ic, id_, -(ia * tx + ic * ty), -(ib * tx + id_ * ty))


def apply(m, x, y):
    return m[0] * x + m[2] * y + m[4], m[1] * x + m[3] * y + m[5]


def ease(u, e):
    # Flash's classic ease as the FLA keeps it: 100 starts slowly, -100 slows down at the end
    return u - e / 100.0 * u * (1 - u)


def decompose(m):
    a, b, c, d, tx, ty = m
    return math.hypot(a, b), math.hypot(c, d), math.atan2(b, a), math.atan2(-c, d), tx, ty


def tween(m0, m1, u, p0, p1, rotate=(0, 0)):
    """Flash's motion tween: scale and rotation (the shorter way, or the way and turns asked) around the
    instance's transformation point, which moves in a straight line from p0 to
    p1 (where it is at each keyframe, in the parent's coordinates)"""
    p, q = decompose(m0), decompose(m1)
    sx, sy = p[0] + (q[0] - p[0]) * u, p[1] + (q[1] - p[1]) * u
    def ang(x, y):
        dlt = (y - x + math.pi) % (2 * math.pi) - math.pi
        if abs(dlt + math.pi) < 1e-4: dlt = math.pi  # half a turn is clockwise
        way, turns = rotate
        if way == 1: dlt = round((y - x) % (2 * math.pi), 9) % round(2 * math.pi, 9) + turns * 2 * math.pi
        if way == 2: dlt = -(round((x - y) % (2 * math.pi), 9) % round(2 * math.pi, 9)) - turns * 2 * math.pi
        return x + dlt * u
    ry, rx = ang(p[2], q[2]), ang(p[3], q[3])
    a, b, c, d = sx * math.cos(ry), sx * math.sin(ry), -sy * math.sin(rx), sy * math.cos(rx)
    point = apply(inv(m0), *p0)
    x, y = p0[0] + (p1[0] - p0[0]) * u, p0[1] + (p1[1] - p0[1]) * u
    return (a, b, c, d, x - (a * point[0] + c * point[1]), y - (b * point[0] + d * point[1]))


def active(script):
    """the script without its commented lines"""
    return '\n'.join(l for l in script.splitlines() if not l.strip().startswith('//'))


class Fla:
    def __init__(self, path):
        self.ole = olefile.OleFileIO(path)
        self.lib = library(path)
        self.names = {v: k for k, v in self.lib.items()}
        self.tl = {}
        self.bmp = {}

    def timeline(self, sym):
        if sym not in self.tl:
            L = timeline(self.ole.openstream('Symbol %d' % sym).read())
            # a placed bitmap draws (and has the bounds of) a rectangle filled with it
            for l in L:
                for f in l['frames']:
                    for b in f.pop('bitmaps', []):
                        if not self.ole.exists('Media %d' % b['media']): continue
                        h, w = self.bitmap(b['media']).shape[:2]
                        a, bb, c, d, tx, ty = b['matrix']
                        pts = [(20 * (a * x + c * y + tx), 20 * (bb * x + d * y + ty)) for x, y in ((0, 0), (w, 0), (w, h), (0, h))]
                        edges = [(0, 1, 0, *pts[i], None, None, *pts[(i + 1) % 4]) for i in range(4)]
                        fill = {'type': 0x43, 'media': b['media'], 'color': (0, 0, 0, 255),
                                'matrix': (20 * a, 20 * bb, 20 * c, 20 * d, 20 * tx, 20 * ty)}
                        f['shapes'].append({'fills': [fill], 'lines': [], 'edges': edges})
            self.tl[sym] = L
        return self.tl[sym]

    def bitmap(self, media):
        if media not in self.bmp:
            im = decode(self.ole.openstream('Media %d' % media).read())
            self.bmp[media] = np.asarray(im.convert('RGBA'))
        return self.bmp[media]

    def symbol(self, name):
        return int(self.names[name].split()[1])


def ending(fla, sym):
    """how a clip ends: ('loop', n), ('stop', t), ('fall', t) or ('fallair', t)"""
    L = fla.timeline(sym)
    n = length(L)
    for t in range(n):
        for l in L:
            f = frame_at(l, t)
            if not f or f['start'] != t: continue
            for s in f['scripts']:
                s = active(s)
                fall = 'gotoAndPlay("falling")' in s
                if fall and 'onground' in s: return ('fallair', t)
                if fall: return ('fall', t)
                if 'stop()' in s: return ('stop', t)
    return ('loop', n)


PLAIN = (1, 1, 1, 1, 0, 0, 0, 0)


def tint(outer, inner):
    """the colour effect of an instance with another inside it"""
    return tuple(o * i for o, i in zip(outer[:4], inner[:4])) + tuple(outer[k] * inner[4 + k] + outer[4 + k] for k in range(4))


def children(fla, l, f, t):
    """the instances of frame f of layer l at time t: [(symbol, matrix, the symbol's own frame, colour effect)]"""
    out = []
    frames = l['frames']
    k = frames.index(f)
    for j, inst in enumerate(f['objects']):
        im, color = inst['matrix'], inst['color']
        # motion tween to the next keyframe's instance
        if f['tween'] and k + 1 < len(frames) and frames[k + 1]['objects']:
            nxt = frames[k + 1]['objects'][min(j, len(frames[k + 1]['objects']) - 1)]
            if nxt['sym'] == inst['sym']:
                u = ease((t - f['start']) / f['duration'], f['ease'])
                im = tween(im, nxt['matrix'], u, inst['point'], nxt['point'], f['rotate'])
                lin = (t - f['start']) / f['duration'] if not f['ease'] else u
                color = tuple(a + (b - a) * lin for a, b in zip(color, nxt['color']))
        # a nested clip plays from the first keyframe it's on
        s0 = f['start']
        for g in reversed(frames[:k]):
            if g['objects'] and g['objects'][0]['sym'] == inst['sym']: s0 = g['start']
            else: break
        mode, end = ending(fla, inst['sym'])
        lt = t - s0
        lt = lt % end if mode == 'loop' else min(lt, end)
        out.append((inst['sym'], im, lt, color))
    return out


def shape_rect(sh):
    """a shape's bounds as Flash keeps them (twips): its edges, curves included
    (their extremes, not their control points), widened by half the widest line"""
    xs, ys = [], []
    for ln, f0, f1, x0, y0, cx, cy, x1, y1 in sh['edges']:
        xs += [x0, x1]; ys += [y0, y1]
        if cx is None: continue
        for a, c, b, out in ((x0, cx, x1, xs), (y0, cy, y1, ys)):
            den = a - 2 * c + b
            if den:
                u = (a - c) / den
                if 0 < u < 1: out.append((1 - u) ** 2 * a + 2 * u * (1 - u) * c + u * u * b)
    if not xs: return None
    w = max([l['width'] for l in sh['lines']] or [0]) / 2
    return min(xs) - w, min(ys) - w, max(xs) + w, max(ys) + w


def union(r, q):
    if q is None: return r
    if r is None: return q
    return min(r[0], q[0]), min(r[1], q[1]), max(r[2], q[2]), max(r[3], q[3])


def clip_bounds(fla, sym, t, m, layers=None):
    """what getBounds / hitTest see of clip sym at its frame t, drawn with matrix
    m: each shape's rectangle taken through the whole matrix down to it, all
    together (Flash pixels). Mask layers count (they are clips like the others).
    layers: the clip's layers to use (default: all)"""
    r = None
    for l in fla.timeline(sym):
        if layers is not None and l['name'] not in layers: continue
        f = frame_at(l, t)
        if not f: continue
        for sh in f['shapes']:
            q = shape_rect(sh)
            if q is None: continue
            pts = [apply(m, x / 20, y / 20) for x in (q[0], q[2]) for y in (q[1], q[3])]
            r = union(r, (min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts)))
        for csym, im, lt, cc in children(fla, l, f, t):
            r = union(r, clip_bounds(fla, csym, lt, mul(m, im)))
    return r


def pieces(fla, sym, t, m, out, solid=False, only=None, color=PLAIN):
    """the bitmaps of clip sym at its frame t, drawn with matrix m and a colour effect:
    [(media, matrix, edges, fill type, colour effect)], and its clip if it's masked"""
    L = fla.timeline(sym)
    for li, l in enumerate(L):  # the bottom layer first
        if only is not None and li != only: continue
        f = frame_at(l, t)
        if not f or (l.get('mask') and only is None): continue
        start = len(out)
        for sh in f['shapes']:
            for k, fill in enumerate(sh['fills'], 1):
                if fill['type'] & 0x40:
                    a, b, c, d, tx, ty = fill['matrix']
                    fm = (a / 20, b / 20, c / 20, d / 20, tx / 20, ty / 20)  # bitmap px -> clip px
                elif solid and fill['type'] == 0:
                    fm = None
                elif solid and fill['type'] & 0x10 and fill.get('stops'):
                    # gradient: from its square (-16384 to 16384 twips) to the clip
                    a, b, c, d, tx, ty = fill['matrix']
                    fm = (a, b, c, d, tx / 20, ty / 20)
                    fill = dict(fill, media=fill['stops'])
                else:
                    continue
                # the fill's outline: the edges with this fill on either side
                segs = []
                for ln, f0, f1, x0, y0, cx, cy, x1, y1 in sh['edges']:
                    if (f0 & 0x7fff) != k and (f1 & 0x7fff) != k: continue
                    pts = [(x0, y0)]
                    if cx is not None:  # quadratic curve
                        for i in range(1, 8):
                            u = i / 8
                            pts.append(((1 - u) ** 2 * x0 + 2 * u * (1 - u) * cx + u * u * x1,
                                        (1 - u) ** 2 * y0 + 2 * u * (1 - u) * cy + u * u * y1))
                    pts.append((x1, y1))
                    pts = [apply(m, x / 20, y / 20) for x, y in pts]
                    segs += [p + q for p, q in zip(pts, pts[1:])]
                if segs and fm is None: out.append((None, fill['color'], segs, 0, color))
                elif segs: out.append((fill['media'], mul(m, fm), segs, fill['type'], color))
        for csym, im, lt, cc in children(fla, l, f, t):
            pieces(fla, csym, lt, mul(m, im), out, solid, color=tint(color, cc))
        # a mask layer just above cuts this layer to its shapes
        if li + 1 < len(L) and L[li + 1].get('mask'):
            mf = frame_at(L[li + 1], t)
            if mf:
                clip = []
                for p in pieces(fla, sym, t, m, [], True, only=li + 1):
                    clip += p[2]
                out[start:] = [p[:5] + (clip,) for p in out[start:]]
    return out


def tween_dedupe(fla):
    """FLA tween keyframes can list the same object several times: keep the first"""
    for L in fla.tl.values():
        for l in L:
            for f in l['frames']:
                if len(f['objects']) > 1 and len({i['sym'] for i in f['objects']}) == 1 and any(g['tween'] for g in l['frames']):
                    f['objects'] = f['objects'][:1]


def coverage(segs, x0, y0, w, h):
    """pixels (centres) inside a set of edges, even-odd"""
    s = np.array(segs, float)
    ax, ay, bx, by = s[:, 0] - x0, s[:, 1] - y0, s[:, 2] - x0, s[:, 3] - y0
    mask = np.zeros((h, w), bool)
    xs = np.arange(w) + .5
    for row in range(h):
        yc = row + .5
        on = (np.minimum(ay, by) <= yc) & (np.maximum(ay, by) > yc)
        if not on.any(): continue
        cx = ax[on] + (yc - ay[on]) * (bx[on] - ax[on]) / (by[on] - ay[on])
        # even-odd: inside where an odd number of crossings is on the left
        mask[row] = (np.searchsorted(np.sort(cx), xs) % 2) == 1
    return mask


def over(canvas, mask, src, color):
    """src with a colour effect over the canvas (both RGBA, not premultiplied) where mask is"""
    top = mask & (src[..., 3] > 0)
    s = src[top].astype(float)
    if color != PLAIN:
        s = (s * np.array(color[:4]) + np.array(color[4:])).clip(0, 255)
    d = canvas[top].astype(float)
    a, b = s[:, 3:] / 255, d[:, 3:] / 255
    o = a + b * (1 - a)
    rgb = (s[:, :3] * a + d[:, :3] * b * (1 - a)) / np.maximum(o, 1e-9)
    canvas[top] = np.hstack([rgb, o * 255]).round().astype(np.uint8)


def render(fla, ps):
    """the pieces drawn on one canvas: (image, left, top) in clip px"""
    xs = [v for p in ps for s in p[2] for v in (s[0], s[2])]
    ys = [v for p in ps for s in p[2] for v in (s[1], s[3])]
    x0, y0 = int(np.floor(min(xs))), int(np.floor(min(ys)))
    x1, y1 = int(np.ceil(max(xs))), int(np.ceil(max(ys)))
    w, h = x1 - x0, y1 - y0
    canvas = np.zeros((h, w, 4), np.uint8)
    gy, gx = np.mgrid[0:h, 0:w]
    px, py = gx + x0 + .5, gy + y0 + .5
    for p in ps:
        media, m, segs, kind, color = p[:5]
        mask = coverage(segs, x0, y0, w, h)
        if len(p) > 5 and p[5]:
            mask &= coverage(p[5], x0, y0, w, h)
        if color[3] <= 0 and color[7] <= 0: continue
        if media is None:  # a solid colour (m is its RGBA)
            over(canvas, mask, np.broadcast_to(np.array(m, np.uint8), canvas.shape), color)
            continue
        a, b, c, d, tx, ty = inv(m)
        if kind & 0x10:  # a gradient: linear, or radial (0x12)
            gx_, gy_ = (a * px + c * py + tx) / 819.2, (b * px + d * py + ty) / 819.2
            u = np.hypot(gx_, gy_) * 255 if kind & 2 else (gx_ + 1) * 127.5
            ratios = [r for r, _ in media]
            src = np.dstack([np.interp(u, ratios, [col[i] for _, col in media]) for i in range(4)]).round().astype(np.uint8)
            over(canvas, mask, src, color)
            continue
        bmp = fla.bitmap(media)
        bx = np.floor(a * px + c * py + tx).astype(int)
        by = np.floor(b * px + d * py + ty).astype(int)
        # 0x40/0x42 repeat the bitmap, 0x41/0x43 stretch its edge pixels
        if kind & 1:
            bx, by = bx.clip(0, bmp.shape[1] - 1), by.clip(0, bmp.shape[0] - 1)
        else:
            bx, by = bx % bmp.shape[1], by % bmp.shape[0]
        over(canvas, mask, bmp[by, bx], color)
    # trim the empty border
    ys_, xs_ = np.nonzero(canvas[..., 3])
    if not len(xs_): return None
    cx0, cy0, cx1, cy1 = xs_.min(), ys_.min(), xs_.max() + 1, ys_.max() + 1
    return Image.fromarray(canvas[cy0:cy1, cx0:cx1]), x0 + int(cx0), y0 + int(cy0)


def box(fla, inst):
    """an instance of a detection box clip: its bounds in the character's coordinates"""
    return clip_bounds(fla, inst['sym'], 0, inst['matrix'])


def export(fla, cid, clip):
    sym = fla.symbol(clip)
    L = fla.timeline(sym)
    layer = {l['name']: l for l in L}
    labels = {f['label']: f['start'] for f in layer['Labels']['frames'] if f['label']}
    feet = [i for i in frame_at(layer['Detection'], 0)['objects'] if i['name'] == 'feet']
    fx0, fy0, fx1, fy1 = box(fla, feet[0]) if feet else DEFAULT_FEET
    ax, ay = (fx0 + fx1) / 2, fy0
    outdir = os.path.join(ROOT, 'gfx', cid)
    os.makedirs(outdir, exist_ok=True)
    for f in os.listdir(outdir):
        if f.endswith('.png'): os.remove(os.path.join(outdir, f))
    images, keys, poses, boxes, bodies, spawns, loadspeed, unhandled = [], {}, [], {}, [], [], {}, []
    becomes, bounce, sounds = None, False, []
    rel = lambda b: (b[0] - ax, b[1] - ay, b[2] - ax, b[3] - ay)
    ident = (1, 0, 0, 1, 0, 0)
    others = [l['name'] for l in L if l['name'] != 'Poses']
    for pose in POSES:
        t0 = labels[pose]
        pf = frame_at(layer['Poses'], t0)
        # the rest of the clip on this label (the detection boxes): part of its bounds
        rest = clip_bounds(fla, sym, t0, ident, others)
        if pf is None:
            frames, mode, bnds = [None], 'stop', [rest]
        elif pf['objects']:
            inst = pf['objects'][0]
            mode, end = ending(fla, inst['sym'])
            n = end + 1 if mode == 'stop' else end
            frames = [pieces(fla, inst['sym'], t, inst['matrix'], [], True, color=inst['color']) for t in range(n)]
            # (Young Link's hurt: his body and his sword, two still clips)
            for more in pf['objects'][1:]:
                assert length(fla.timeline(more['sym'])) == 1, (cid, pose)
                for ps in frames: pieces(fla, more['sym'], 0, more['matrix'], ps, True, color=more['color'])
            # the pose's own clip at its frame t (and anything else on the Poses layer)
            other = clip_bounds(fla, sym, t0, ident, ['Poses']) if len(pf['objects']) > 1 or pf['shapes'] else None
            bnds = [union(union(rest, other), clip_bounds(fla, inst['sym'], t, inst['matrix'])) for t in range(n)]
        else:
            # a drawing straight in the character clip (the detection boxes aren't bitmaps)
            mode = 'stop'
            frames = [pieces(fla, sym, t0, ident, [])]
            bnds = [clip_bounds(fla, sym, t0, ident)]
        seq = []
        for ps, bd in zip(frames, bnds):
            bd = tuple(round(v, 2) for v in rel(bd))
            if bd not in bodies: bodies.append(bd)
            r = render(fla, ps) if ps else None
            if r is None:
                seq.append((-1, bodies.index(bd))); continue
            im, x, y = r
            key = (im.tobytes(), im.size, x, y)
            if key not in keys:
                keys[key] = len(images)
                images.append((im, x - ax, y - ay))
            seq.append((keys[key], bodies.index(bd)))
        # runs of the same image and bounds
        runs = []
        for i in seq:
            if runs and runs[-1][0] == i: runs[-1][1] += 1
            else: runs.append([i, 1])
        poses.append((pose, mode, [(i, b, n) for (i, b), n in runs]))
        # attachMovie("<shot>", ...) in a frame script of the pose's clip: a projectile
        if pf is not None and pf['objects']:
            for l in fla.timeline(pf['objects'][0]['sym']):
                for f in l['frames']:
                    for sc in f['scripts']:
                        for name in re.findall(r'p1attackbox\.attachMovie\("(\w+)"', active(sc))[:1]:
                            spawns.append((pose, f['start'], name, placement(active(sc), name)))
                        # a stat change and attachMovie("<character>", "player1"): it becomes that character
                        to = re.search(r'player1\.attachMovie\("(\w+)", "player1"', active(sc))
                        if to: becomes = (pose, f['start'], to.group(1), stats(active(sc), r'ground\.'))
                    # a sound on a frame of the pose's clip, or of the projectile it makes
                    if f['sound']: sounds.append((pose, f['start'], f['sound']))
            for p, fr, nm, at in spawns:
                if p != pose: continue
                sounds += [(pose, fr, f['sound']) for l in fla.timeline(linked(fla, nm)) for f in l['frames'] if f['sound']]
        # the pose's clip's own onClipEvent(load)
        loadspeed[pose] = 'LOAD_NONE', 0
        if pf is not None and pf['objects'] and pf['objects'][0]['script']:
            ev = pf['objects'][0]['script']
            ls = LOADSPEED.match(ev)
            lj = re.search(r'ground\.jump = (\d+);', ev)
            to = re.search(r'player1\.attachMovie\("(\w+)", "player1"', ev)
            if ls and len(set(ls.groups())) == 1: loadspeed[pose] = 'LOAD_SPEED', int(ls.group(1))
            elif lj: loadspeed[pose] = 'LOAD_JUMP', int(lj.group(1))
            elif 'ground.fading = true' in ev: loadspeed[pose] = 'LOAD_FADE', int(re.search(r'_alpha = (\d+)', ev).group(1))
            elif to:
                # sheik / zelda: once "wait", one more every enterFrame, is over 10
                assert 'wait>10' in ev
                becomes = (pose, 11, to.group(1), stats(ev, r'ground\.'))
            else: unhandled.append(pose)
        # the detection boxes on this label: attackbox (hit by it) and feet (stands on the ground with it)
        boxes[pose] = {}
        # Link's attackdown: its box's enterFrame sends him back up off whoever it touches
        for inst in frame_at(layer['Detection'], t0)['objects']:
            if inst['script']:
                assert pose == 'attackdown' and 'ground.jump = -6' in inst['script'], (cid, pose, inst)
                bounce = True
        for inst in frame_at(layer['Detection'], t0)['objects']:
            if inst['name'] in ('attackbox', 'feet'):
                boxes[pose][inst['name']] = rel(box(fla, inst))
    for n, (im, x, y) in enumerate(images):
        im.save(os.path.join(outdir, '%02d.png' % n))
    # one atlas per SHEET_PIXELS of images (a 3DS texture is at most 1024 x 1024)
    sheets, area = [[]], 0
    for n, (im, x, y) in enumerate(images):
        a = im.size[0] * im.size[1]
        if area + a > SHEET_PIXELS and sheets[-1]:
            sheets.append([]); area = 0
        sheets[-1].append(n); area += a
    for f in os.listdir(os.path.join(ROOT, 'gfx')):
        if f.endswith('.t3s') and (f == cid + '.t3s' or f.startswith(cid + '_') and f[len(cid) + 1:-4].isdigit()):
            os.remove(os.path.join(ROOT, 'gfx', f))
    names = [cid if k == 0 else '%s_%d' % (cid, k + 1) for k in range(len(sheets))]
    where = {}
    for k, (name, ns) in enumerate(zip(names, sheets)):
        with open(os.path.join(ROOT, 'gfx', name + '.t3s'), 'w') as f:
            f.write('--atlas -f rgba8888 -z auto\n')
            for j, n in enumerate(ns):
                f.write('%s/%02d.png\n' % (cid, n)); where[n] = (k, j)
    return {'images': [(x, y, im.size[0], im.size[1]) + where[n] for n, (im, x, y) in enumerate(images)],
            'sheets': names, 'poses': poses, 'boxes': boxes, 'bodies': bodies, 'spawns': spawns, 'origin': (-ax, -ay),
            'loadspeed': loadspeed, 'unhandled': unhandled, 'becomes': becomes, 'bounce': bounce, 'sounds': sounds}


# onClipEvent(load) of a pose's clip that only sets the player's speed by its facing
# (Pikachu's attackforward: Skull Bash): the speed to the right
LOADSPEED = re.compile(r'onClipEvent \(load\) \{\s*if \(_parent\._parent\.player !== 1\) \{\s*'
                       r'if \(_parent\._parent\.facing == "left"\) \{\s*_parent\._parent\.speed = -(\d+);\s*\}'
                       r' else \{\s*_parent\._parent\.speed = (\d+);\s*\}\s*\} else \{\s*'
                       r'if \(_parent\._parent\._parent\.ground\.facing == "left"\) \{\s*_parent\._parent\._parent\.ground\.speed = -(\d+);\s*\}'
                       r' else \{\s*_parent\._parent\._parent\.ground\.speed = (\d+);\s*\}\s*\}\s*\}\s*$')


# the projectiles a script attaches, by linkage name (Mario's and Pikachu's first)
SHOTS = ['fireball', 'lightning', 'blaster', 'arrow', 'boomerang', 'falconpunch', 'needles', 'foxblaster',
         'megablast1', 'megablast2', 'megablast3', 'megablast4', 'megablast5', 'tailsblast', 'tailsdownblast',
         'tailsupblast', 'rock', 'greenball', 'zeroblast', 'flamearrow', 'airpump', 'sausage', 'purpleblast',
         'shadowball', 'demonfang']


def linked(fla, name):
    """the Symbol number of a linkage name: it comes after its entry in the library (Contents)"""
    contents = fla.ole.openstream('Contents').read()
    k = contents.index(b'\xff\xfe\xff' + bytes([len(name)]) + name.encode('utf-16le'))
    ms = re.findall(rb'S\x00y\x00m\x00b\x00o\x00l\x00 \x00((?:[0-9]\x00)+)', contents[max(0, k - 3000):k])
    return int(ms[-1].decode('utf-16le'))


def placement(script, name):
    """where a script puts the projectile it attaches (player 1's branch), from the player
    clip's _x, _y, _width and _height: x += _width * wx + cx, y += _height * hy + cy; facing
    left, mirrored or not, x -= _width * lw + lc"""
    s = re.sub(r'//[^\r\n]*', '', script).replace('_parent._parent._parent.', '')
    s = re.sub(r'[ \t]+', '', re.sub(r'[\r\n]+', ';', s))  # (a commented end of line takes its ; too)
    def coef(rx, size):
        e = re.search(rx, s).group(1).replace('(', '').replace(')', '')
        m = re.match(r'(?:([+-])player1\._%s(?:([*/])(\d+))?)?([+-]\d+)?$' % size, e)
        assert m, (name, e)
        k = 0.0
        if m.group(1):
            k = float(m.group(3) or 1)
            if m.group(2) == '/': k = 1 / k
            if m.group(1) == '-': k = -k
        return k, float(m.group(4) or 0)
    wx, cx = coef(r'p1attackbox\._x=player1\._x([^;]*);', 'width')
    hy, cy = coef(r'p1attackbox\._y=player1\._y([^;]*);', 'height')
    left = re.search(r'p1attackbox\._x-=player1\._width(?:\*(\d+))?([+-]\d+)?;', s)
    return wx, cx, hy, cy, 'p1attackbox._xscale*=-1' in s, float(left.group(1) or 1), float(left.group(2) or 0)


def export_shots(fla):
    """each projectile clip, frame by frame until its removeMovieClip(): its picture
    and its bounds (what hitTest() sees), relative to the clip's origin.
    gfx/shots/<name>/NN.png, gfx/shot_<name>.t3s"""
    top = os.path.join(ROOT, 'gfx', 'shots')
    shutil.rmtree(top, ignore_errors=True)
    shots = []
    ident = (1, 0, 0, 1, 0, 0)
    for name in SHOTS:
        images, keys = [], {}
        sym = linked(fla, name)
        L = fla.timeline(sym)
        n = length(L)
        for t in range(n):
            if any(f and f['start'] == t and any('removeMovieClip' in active(sc) for sc in f['scripts'])
                   for f in (frame_at(l, t) for l in L)):
                n = t; break
        # one that stop()s instead stays until another takes its place
        stays = n == length(L)
        frames = []
        for t in range(n):
            ps = pieces(fla, sym, t, ident, [], solid=True)  # (some are drawn, not bitmaps)
            r = render(fla, ps) if ps else None
            bd = clip_bounds(fla, sym, t, ident)
            if r is None:
                frames.append((-1, 0, 0, bd)); continue
            im, x, y = r
            key = (im.tobytes(), im.size)
            if key not in keys:
                keys[key] = len(images); images.append(im)
            frames.append((keys[key], x, y, bd))
        outdir = os.path.join(top, name)
        os.makedirs(outdir)
        with open(os.path.join(ROOT, 'gfx', 'shot_%s.t3s' % name), 'w') as f:
            f.write('--atlas -f rgba8888 -z auto\n')
            for k, im in enumerate(images):
                im.save(os.path.join(outdir, '%02d.png' % k)); f.write('shots/%s/%02d.png\n' % (name, k))
        assert images, name
        assert sum(im.size[0] * im.size[1] for im in images) < 900000, name
        shots.append((name, frames, stays, [im.size for im in images]))
    return {'shots': shots}


STATS = ['maxmove', 'maxjump', 'jumpdamage', 'turnaround', 'recoveryrate', 'smash', 'normal', 'air', 'revdamage',
         'revspeed', 'healthdivision', 'attackboost', 'attackspace', 'attacklength', 'slow', 'speedup', 'speeddown', 'jumptimes']


def stats(script, prefix):
    """the stats a script gives a player: {name: value}"""
    return {k: float(re.search(prefix + k + r' = (-?[\d.]+);', script).group(1)) for k in STATS}


# the select screen's names for characters and what they're called elsewhere
CLIPS = {'incredible': 'mrincredible', 'shadowa': 'shadow'}
VOICES = {'gameandwatch': 'mrgame', 'mrincredible': 'mrincredible'}


def write_chars(fla, data):
    """source/chars.c and source/char_ids.h: every character's stats, from the VS Mode
    character select's script (player 2's) and, for the ones a character becomes, from
    the script that does it"""
    chars, name = {}, {}
    for key in fla.ole.listdir():
        if not key[0].startswith('Page') or chars: continue
        for m in re.finditer(rb'(?:[\x09\x0a\x0d\x20-\x7e]\x00){400,}', fla.ole.openstream(key).read()):
            s = m.group().decode('utf-16le')
            if 'this.center.hitTest' not in s or 'player2.maxmove' not in s: continue
            for b in s.split('this.center.hitTest(')[1:]:
                ch = re.search(r'player2character = "(\w+)"', b)
                if not ch: continue
                cid = CLIPS.get(ch.group(1), ch.group(1))
                chars[cid] = (ch.group(1), stats(b, r'player2\.'))
                name[cid] = re.search(r'p2name = "([^"]*)"', b).group(1)
    into = {CLIPS.get(d['becomes'][2], d['becomes'][2]): d['becomes'][3] for c, d in data if d['becomes']}
    for cid, st in into.items():
        if cid not in chars:
            chars[cid], name[cid] = (cid, st), {'sheik': 'Sheik', 'metaknight': 'Meta Knight'}[cid]
        elif chars[cid][1] != st:
            # (Zelda and Kirby: another healthdivision once they come back)
            assert [k for k in STATS if chars[cid][1][k] != st[k]] == ['healthdivision'], cid
    order = ['mario', 'pikachu'] + [c for c, d in data if c in chars and c not in ('mario', 'pikachu')]
    missing = [c for c, d in data if c not in chars] + [c for c in chars if c not in order]
    assert not missing, missing
    open(os.path.join(ROOT, 'source', 'char_ids.h'), 'w').write(
        '// Made by tools/fla/export_fighters.py: do not edit.\n#ifndef CHAR_IDS_H\n#define CHAR_IDS_H\n\nenum {\n' +
        ''.join('\tCHAR_%s,\n' % c.upper() for c in order) + '\tCHAR_COUNT\n};\n\n// the projectiles, by linkage name\nenum {\n' +
        ''.join('\tSHOT_%s,\n' % c.upper() for c in SHOTS) + '\tSHOT_COUNT\n};\n\n#endif\n')
    out = ["// Made by tools/fla/export_fighters.py from the original's FLA: do not edit.", '#include "chars.h"', '#include "fighter.h"', '',
           '// From the VS Mode character select (the same values for players 1 to 4).', 'const CharStats chars[CHAR_COUNT] = {']
    ds = dict(data)
    fl = lambda v: ('%g' % v) + ('f' if '.' in '%g' % v else '')
    for c in order:
        snd, st = chars[c]
        out.append('\t[CHAR_%s] = {' % c.upper())
        out.append('\t\t.name = "%s", .id = "%s", .sound = "%s", .voice = "%s",' % (name[c], c, snd, VOICES.get(c, c)))
        for row in (STATS[:5], STATS[5:10], STATS[10:14], STATS[14:]):
            out.append('\t\t' + ' '.join('.%s = %s,' % (k, fl(st[k])) for k in row))
        b = ds[c]['becomes']
        if c in into: out.append('\t\t.becomedivision = %s,' % fl(into[c]['healthdivision']))
        out.append('\t\t.becomes = %s,' % ('CHAR_%s, .becomespose = POSE_%s, .becomesframe = %d' % (
            CLIPS.get(b[2], b[2]).upper(), POSE_ENUM[b[0]], b[1]) if b else '-1'))
        out.append('\t},')
    out += ['};', '']
    open(os.path.join(ROOT, 'source', 'chars.c'), 'w').write('\n'.join(out))


def rect(b):
    return '{%s}' % ', '.join('%g' % round(v, 2) for v in b)


def write_c(data, ui, shots):
    modes = {'loop': 'ANIM_LOOP', 'stop': 'ANIM_STOP', 'fall': 'ANIM_FALL', 'fallair': 'ANIM_FALL_IN_AIR'}
    out = ['// Made by tools/fla/export_fighters.py from the original\'s FLA: do not edit.',
           '#include <stddef.h>', '#include "fighter_gfx.h"', '']
    for cid, d in data:
        out.append('static const SpriteImage %s_images[] = {' % cid)
        for x, y, w, h, k, j in d['images']:
            out.append('\t{%g, %g, %d, %d, %d, %d},' % (round(x, 2), round(y, 2), w, h, k, j))
        out.append('};')
        out.append('static const char *const %s_sheets[] = {%s};' % (cid, ', '.join('"romfs:/gfx/%s.t3x"' % n for n in d['sheets'])))
        out.append('static const Rect %s_bodies[] = {%s};' % (cid, ', '.join(rect(b) for b in d['bodies'])))
        sp = d['spawns']
        if sp:
            out.append('static const ShotSpawn %s_spawns[] = {%s};' % (cid, ', '.join(
                '{POSE_%s, %d, SHOT_%s, %g, %g, %g, %g, %s, %g, %g}' % ((POSE_ENUM[p], fr, nm.upper()) + at[:4] + ('true' if at[4] else 'false',) + at[5:])
                for p, fr, nm, at in sp)))
        # two more sounds at most, after the seven of the bank
        extra = sorted({n for p, fr, n in d['sounds']})
        assert len(extra) <= 2, (cid, extra)
        if extra:
            out.append('static const PoseSound %s_sounds[] = {%s};' % (cid, ', '.join(
                '{POSE_%s, %d, %d}' % (POSE_ENUM[p], fr, 8 + extra.index(n)) for p, fr, n in d['sounds'])))
        d['extra'] = extra
        for pose, mode, runs in d['poses']:
            out.append('static const AnimFrame %s_%s[] = {%s};' % (cid, pose, ', '.join('{%d, %d, %d}' % (i, n, b) for i, b, n in runs)))
        out.append('')
    out.append('const int char_gfx_count = %d;' % len(data))
    out.append('const CharGfx char_gfx[%d] = {' % len(data))
    for cid, d in data:
        sp = d['spawns']
        lx, ly = ui['lifeat'].get(cid, (0, 0))
        out.append('\t{"%s", %s_sheets, %d, %s_images, %s_bodies, %s, %d, %g, %g, %d, %d, %d, %d, %s, %s, %d, {%s}, {' % (
            cid, cid, len(d['sheets']), cid, cid, cid + '_spawns' if sp else 'NULL', len(sp),
            round(d['origin'][0], 2), round(d['origin'][1], 2), ui['pic'].get(cid, -1), ui['life'].get(cid, -1), lx, ly, 'true' if d['bounce'] else 'false',
            cid + '_sounds' if d['sounds'] else 'NULL', len(d['sounds']), ', '.join('"media%d"' % n for n in d['extra']) or 'NULL'))
        for pose, mode, runs in d['poses']:
            b = d['boxes'][pose]
            feet = b.get('feet', DEFAULT_FEET_REL)
            atk = ('true, ' + rect(b['attackbox'])) if 'attackbox' in b else 'false, {0, 0, 0, 0}'
            out.append('\t\t{%s_%s, %d, %s, %s, %s, %s, %d}, // %s' % (cid, pose, len(runs), modes[mode], rect(feet), atk,
                                                            *d['loadspeed'][pose], pose))
        out.append('\t}},')
    out.append('};')
    out.append('')
    out.append('// the VS Mode character select, as placed in the original (Flash pixels, top-left)')
    out.append('const SelectSlot select_slots[%d] = {' % len(ui['slots']))
    for cid, x, y, sc, lk in ui['slots']:
        out.append('\t{"%s", %g, %g, %g, %s},' % (cid, round(x, 1), round(y, 1), round(sc, 3), 'true' if lk else 'false'))
    out.append('};')
    out.append('const int select_slot_count = %d;' % len(ui['slots']))
    out.append('')
    out.append('// the projectiles, until their removeMovieClip() (Flash pixels, from the clip\'s origin)')
    for name, frames, stays, sizes in shots['shots']:
        out.append('static const ShotFrame shot_%s[] = {' % name)
        for i, x, y, bd in frames:
            out.append('\t{%d, %g, %g, %s, %s},' % (i, round(x, 2), round(y, 2), 'true' if bd else 'false', rect(bd or (0, 0, 0, 0))))
        out.append('};')
    out.append('const ShotGfx shot_gfx[%d] = {%s};' % (len(shots['shots']), ', '.join(
        '\n\t{"romfs:/gfx/shot_%s.t3x", shot_%s, %d, %s}' % (n, n, len(fr), 'true' if st else 'false') for n, fr, st, sz in shots['shots'])))
    out.append('const UiGfx ui_gfx = {"romfs:/gfx/ui.t3x", %d, %d, {%s}};' % (ui['locked'], ui['logo'],
               ', '.join('{%d, %d}' % wh for wh in ui['sizes'])))
    open(os.path.join(ROOT, 'source', 'fighter_gfx.c'), 'w').write('\n'.join(out) + '\n')


def export_ui(fla, ids, logo):
    """the select screen's portraits (and their places, from the VS Mode page), the
    stock icons and the title logo: gfx/ui/*.png, gfx/ui.t3s"""
    outdir = os.path.join(ROOT, 'gfx', 'ui')
    os.makedirs(outdir, exist_ok=True)
    for f in os.listdir(outdir):
        if f.endswith('.png'): os.remove(os.path.join(outdir, f))
    names = []  # png names in atlas order

    def add(name, im):
        im.save(os.path.join(outdir, name + '.png'))
        names.append(name)
        return len(names) - 1

    def symbol_image(sym):
        ps = pieces(fla, sym, 0, (1, 0, 0, 1, 0, 0), [], solid=True)
        return render(fla, ps) if ps else None

    # symbol names that don't follow <id>_pic / <id>life
    alias = {'megaman': 'megman', 'mrincredible': 'incredible'}
    pic, life, lifeat = {}, {}, {}
    for cid in ids:
        key = alias.get(cid, cid)
        for table, sname in ((pic, key + '_pic'), (life, key + 'life')):
            if sname in fla.names:
                r = symbol_image(fla.symbol(sname))
                if r: table[cid] = add(sname, r[0])
                # where the stock icon's picture starts in its clip (it is attached at the clip's origin)
                if r and table is life: lifeat[cid] = r[1:]
    locked = add('locked_pic', symbol_image(fla.symbol('locked_pic'))[0])
    im = Image.open(logo).convert('RGBA')
    logo_i = add('logo', im.crop(im.getbbox()))
    # the select screen: the portraits placed on the VS Mode page (with locked_pic over the locked ones)
    slots = []
    pics = {fla.symbol(alias.get(c, c) + '_pic'): c for c in pic}
    lockpic = fla.symbol('locked_pic')
    for key in sorted(k for k in fla.ole.listdir() if k[0].startswith('Page')):
        found = [(i['sym'], i['matrix']) for p, i in instances(fla.ole.openstream(key).read())
                 if i['sym'] in pics or i['sym'] == lockpic]
        if sum(1 for s, m in found if s in pics) >= 20:
            seen = set()
            for s, m in found:
                if s not in pics or pics[s] in seen: continue
                seen.add(pics[s])
                lk = any(t == lockpic and abs(n[4] - m[4]) < 4 and abs(n[5] - m[5]) < 4 for t, n in found)
                slots.append((pics[s], m[4], m[5], m[0], lk))
            break
    slots.sort(key=lambda sl: (round(sl[2] / 20), sl[1]))  # rows, then left to right
    with open(os.path.join(ROOT, 'gfx', 'ui.t3s'), 'w') as f:
        f.write('--atlas -f rgba8888 -z auto\n')
        for n in names: f.write('ui/%s.png\n' % n)
    return {'pic': pic, 'life': life, 'lifeat': lifeat, 'locked': locked, 'logo': logo_i, 'slots': slots,
            'sizes': [Image.open(os.path.join(outdir, n + '.png')).size for n in names]}


def characters(fla):
    """every character clip: [(id, clip name)]"""
    out = []
    for key, name in sorted(fla.lib.items(), key=lambda kv: int(kv[0].split()[1])):
        if not key.startswith('Symbol '): continue
        try:
            L = fla.timeline(int(key.split()[1]))
        except Exception:
            continue
        names = {l['name'] for l in L}
        labels = {f['label'] for l in L for f in l['frames'] if f['label']}
        if {'Poses', 'Detection', 'Labels'} <= names and set(POSES) <= labels:
            cid = name.lower()
            if cid.endswith('_mc'): cid = cid[:-3]
            out.append((cid, name))
    return out


if __name__ == '__main__':
    fla = Fla(sys.argv[1])
    chars = characters(fla)
    # timelines are read on demand: a first pass reads every clip used, then the
    # duplicate tween objects are dropped, then the real export
    for cid, clip in chars:
        export(fla, cid, clip)
    tween_dedupe(fla)
    data = []
    for cid, clip in chars:
        d = export(fla, cid, clip)
        data.append((cid, d))
        empty = [p for p, m, runs in d["poses"] if all(i < 0 for i, b, n in runs)]
        print('%-14s %3d images%s' % (cid, len(d['images']), '  no bitmap in: ' + ', '.join(empty) if empty else ''))
    logo = os.path.join(os.path.dirname(os.path.abspath(sys.argv[1])), 'ssftitlelogo1.png')
    ui = export_ui(fla, [c for c, _ in chars], logo)
    print('ui: %d portraits, %d stock icons, %d select slots' % (len(ui['pic']), len(ui['life']), len(ui['slots'])))
    shots = export_shots(fla)
    print('shots: %s' % ', '.join('%s %d frames' % (n, len(fr)) for n, fr, st, sz in shots['shots']))
    ev = ['%s %s' % (cid, p) for cid, d in data for p in d['unhandled']]
    if ev: print('clip events not exported yet:', ', '.join(ev))
    write_c(data, ui, shots)
    write_chars(fla, data)
