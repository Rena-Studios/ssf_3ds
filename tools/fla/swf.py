#!/usr/bin/env python3
# swf.py: reads the published game (SuperSmash.swf): its clips, shapes, bitmaps,
# fonts, texts and buttons, frame by frame, and draws a clip with cairo.
#
#   python3 swf.py SuperSmash.swf FRAME out.png    draws a frame of the main timeline
#   python3 swf.py SuperSmash.swf labels           lists its labels
import html, io, math, re, struct, sys, zlib
import cairo
import numpy as np
from PIL import Image

ID = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)
PLAIN = (1.0, 1.0, 1.0, 1.0, 0, 0, 0, 0)


def mul(p, q):
    """q first, then p"""
    a, b, c, d, x, y = p
    e, f, g, h, u, v = q
    return (a * e + c * f, b * e + d * f, a * g + c * h, b * g + d * h, a * u + c * v + x, b * u + d * v + y)


def tint(p, q):
    return tuple(p[i] * q[i] for i in range(4)) + tuple(p[i] * q[4 + i] + p[4 + i] for i in range(4))


class Bits:
    def __init__(self, d, p): self.d, self.p = d, p * 8

    def u(self, n):
        if n == 0: return 0
        a, e = self.p >> 3, (self.p + n + 7) >> 3
        v = int.from_bytes(self.d[a:e], 'big') >> (e * 8 - self.p - n) & (1 << n) - 1
        self.p += n
        return v

    def s(self, n):
        v = self.u(n)
        return v - (1 << n) if n and v >> (n - 1) else v

    def end(self): return (self.p + 7) >> 3


def matrix(d, p):
    r = Bits(d, p)
    a = e = 1.0
    b = c = 0.0
    if r.u(1): n = r.u(5); a, e = r.s(n) / 65536, r.s(n) / 65536
    if r.u(1): n = r.u(5); b, c = r.s(n) / 65536, r.s(n) / 65536
    n = r.u(5)
    return (a, b, c, e, r.s(n) / 20, r.s(n) / 20), r.end()


def rect(d, p):
    r = Bits(d, p)
    n = r.u(5)
    x0, x1, y0, y1 = (r.s(n) / 20 for _ in range(4))
    return (x0, y0, x1, y1), r.end()


def cxform(d, p, alpha=True):
    r = Bits(d, p)
    add, mult, n = r.u(1), r.u(1), r.u(4)
    k = 4 if alpha else 3
    m, a = [256] * 4, [0] * 4
    if mult: m[:k] = [r.s(n) for _ in range(k)]
    if add: a[:k] = [r.s(n) for _ in range(k)]
    return tuple(v / 256 for v in m) + tuple(a), r.end()


def tags(d, p, e):
    while p < e:
        h, = struct.unpack_from('<H', d, p); p += 2
        c, l = h >> 6, h & 63
        if l == 63: l, = struct.unpack_from('<I', d, p); p += 4
        yield c, p, l
        p += l
        if c == 0: return


def string(d, p):
    e = d.index(b'\0', p)
    return d[p:e].decode('latin-1'), e + 1


FILTER_SIZE = {0: 23, 1: 9, 2: 15, 3: 27, 6: 80}


def filters(d, p):
    out, n = [], d[p]; p += 1
    for _ in range(n):
        k = d[p]; p += 1
        if k in (4, 7): p += 19 + d[p] * 5; continue
        if k == 5: p += 4 + 16 + 5 + 4 * d[p] * d[p + 1] + 0; continue
        fx = lambda o: struct.unpack_from('<i', d, p + o)[0] / 65536
        if k == 0:  # drop shadow
            out.append(('shadow', tuple(d[p:p + 4]), fx(4), fx(8), fx(12), fx(16), struct.unpack_from('<h', d, p + 20)[0] / 256, d[p + 22]))
        elif k == 1: out.append(('blur', None, fx(0), fx(4), 0, 0, 1, d[p + 8]))
        elif k == 2:  # glow
            out.append(('glow', tuple(d[p:p + 4]), fx(4), fx(8), 0, 0, struct.unpack_from('<h', d, p + 12)[0] / 256, d[p + 14]))
        elif k == 3:
            out.append(('bevel', tuple(d[p:p + 8]), fx(8), fx(12), fx(16), fx(20), struct.unpack_from('<h', d, p + 24)[0] / 256, d[p + 26]))
        p += FILTER_SIZE[k]
    return out, p


class Frame(dict):
    """depth: {'id', 'm', 'c', 'name', 'clip', 'ratio', 'filters', 'since'}"""
    label = None


class Swf:
    def __init__(self, path):
        d = open(path, 'rb').read()
        if d[:3] == b'CWS': d = d[:8] + zlib.decompress(d[8:])
        self.d = d
        self.smooth = True  # bitmaps averaged when they're drawn smaller
        self.size, p = rect(d, 8)
        self.fps, self.count = d[p + 1], struct.unpack_from('<H', d, p + 2)[0]
        self.start = p + 4
        self.chars, self.tables, self.cache, self.names = {}, None, {}, {}
        for c, q, l in tags(d, self.start, len(d)):
            if c in (2, 22, 32, 83, 39, 34, 7, 20, 36, 6, 21, 35, 11, 33, 37, 48, 75, 46, 84):
                self.chars[struct.unpack_from('<H', d, q)[0]] = (c, q, l)
            elif c == 8: self.tables = d[q:q + l]
            elif c == 56:
                n, = struct.unpack_from('<H', d, q); o = q + 2
                for _ in range(n):
                    i, = struct.unpack_from('<H', d, o)
                    s, o = string(d, o + 2)
                    self.names[s] = i
        self.root = self.timeline(self.start, len(d))
        self.labels = {f.label: k for k, f in enumerate(self.root) if f.label}

    # --- the timelines ---

    def timeline(self, p, e):
        d, frames, now, label = self.d, [], {}, None
        for c, q, l in tags(d, p, e):
            if c == 1:
                f = Frame(now); f.label = label
                frames.append(f); now, label = dict(now), None
            elif c == 43: label = string(d, q)[0]
            elif c == 28: now.pop(struct.unpack_from('<H', d, q)[0], None)
            elif c == 5: now.pop(struct.unpack_from('<H', d, q + 2)[0], None)
            elif c in (26, 70):
                f1, o = d[q], q + 1
                f2 = 0
                if c == 70: f2 = d[o]; o += 1
                depth, = struct.unpack_from('<H', d, o); o += 2
                old = now.get(depth) if f1 & 1 else None
                ob = dict(old) if old else {'m': ID, 'c': PLAIN, 'name': None, 'clip': 0, 'ratio': 0, 'filters': [], 'since': len(frames)}
                if f1 & 2:
                    ob['id'], = struct.unpack_from('<H', d, o); o += 2
                    if old and old['id'] != ob['id']: ob['since'] = len(frames)
                if f1 & 4: ob['m'], o = matrix(d, o)
                if f1 & 8: ob['c'], o = cxform(d, o)
                if f1 & 16: ob['ratio'], = struct.unpack_from('<H', d, o); o += 2
                if f1 & 32: ob['name'], o = string(d, o)
                if f1 & 64: ob['clip'], = struct.unpack_from('<H', d, o); o += 2
                if f2 & 1: ob['filters'], o = filters(d, o)
                if 'id' in ob: now[depth] = ob
        return frames

    def sprite(self, i):
        if ('t', i) not in self.cache:
            c, q, l = self.chars[i]
            self.cache[('t', i)] = self.timeline(q + 4, q + l)
        return self.cache[('t', i)]

    def kind(self, i):
        c = self.chars[i][0] if i in self.chars else 0
        return {39: 'sprite', 34: 'button', 7: 'button', 11: 'text', 33: 'text', 37: 'edit', 46: 'morph', 84: 'morph'}.get(
            c, 'shape' if c in (2, 22, 32, 83) else None)

    def button(self, i, state=1):
        """its records in a state (1 up, 2 over, 4 down, 8 hit), as a frame"""
        c, q, l = self.chars[i]
        d, o, f = self.d, q + (5 if c == 34 else 2), Frame()
        while d[o]:
            st = d[o]
            ch, depth = struct.unpack_from('<HH', d, o + 1)
            m, o = matrix(d, o + 5)
            cx, fl = PLAIN, []
            if c == 34:
                cx, o = cxform(d, o)
                if st & 16: fl, o = filters(d, o)
                if st & 32: o += 1
            if st & state: f[depth] = {'id': ch, 'm': m, 'c': cx, 'name': None, 'clip': 0, 'ratio': 0, 'filters': fl, 'since': 0}
        return f

    # --- bitmaps ---

    def bitmap(self, i):
        """premultiplied BGRA array (cairo's)"""
        if ('b', i) in self.cache: return self.cache[('b', i)]
        out = None
        if i in self.chars:
            c, q, l = self.chars[i]
            b = self.d[q + 2:q + l]
            if c in (20, 36):
                fmt, w, h = struct.unpack_from('<BHH', b)
                if fmt == 3:
                    n = b[5] + 1; z = zlib.decompress(b[6:])
                    k = 4 if c == 36 else 3
                    pal = np.frombuffer(z[:n * k], np.uint8).reshape(n, k)
                    if k == 3: pal = np.dstack([pal[None], np.full((1, n, 1), 255, np.uint8)])[0]
                    pal = np.vstack([pal, np.zeros((256 - n, 4), np.uint8)])
                    st = (w + 3) & ~3
                    px = pal[np.frombuffer(z[n * k:n * k + st * h], np.uint8).reshape(h, st)[:, :w]]
                else:
                    px = np.frombuffer(zlib.decompress(b[5:])[:w * h * 4], np.uint8).reshape(h, w, 4)[..., [1, 2, 3, 0]].copy()
                    if c == 20: px[..., 3] = 255
            else:
                a = None
                if c == 35: n, = struct.unpack_from('<I', b); a, b = b[4 + n:], b[4:4 + n]
                b = b.replace(b'\xff\xd9\xff\xd8', b'', 1) if b[:4] == b'\xff\xd9\xff\xd8' else b
                if c == 6 and self.tables: b = self.tables[:-2] + b[2:]
                im = Image.open(io.BytesIO(b)).convert('RGB')
                w, h = im.size
                al = np.frombuffer(zlib.decompress(a), np.uint8).reshape(h, w) if a else np.full((h, w), 255, np.uint8)
                px = np.dstack([np.asarray(im), al])
                px = np.dstack([np.minimum(px[..., :3], px[..., 3:]), px[..., 3:]])
            out = np.ascontiguousarray(px[..., [2, 1, 0, 3]])
        self.cache[('b', i)] = out
        return out

    # --- shapes ---

    def fills(self, d, p, v):
        n = d[p]; p += 1
        if n == 255: n, = struct.unpack_from('<H', d, p); p += 2
        out = []
        for _ in range(n):
            f, p = self.fill(d, p, v); out.append(f)
        return out, p

    def fill(self, d, p, v):
        k = 4 if v >= 3 else 3
        t = d[p]; p += 1
        if t == 0: return ('solid', tuple(d[p:p + k]) + (255,) * (4 - k)), p + k
        if t in (0x10, 0x12, 0x13):
            m, p = matrix(d, p)
            n = d[p] & 15; p += 1
            st = []
            for _ in range(n): st.append((d[p] / 255, tuple(d[p + 1:p + 1 + k]) + (255,) * (4 - k))); p += 1 + k
            if t == 0x13: p += 2
            return ('linear' if t == 0x10 else 'radial', m, st), p
        i, = struct.unpack_from('<H', d, p)
        m, p = matrix(d, p + 2)
        return ('bitmap', i, m, t in (0x40, 0x42), t in (0x40, 0x41)), p

    def lines(self, d, p, v):
        n = d[p]; p += 1
        if n == 255: n, = struct.unpack_from('<H', d, p); p += 2
        out = []
        for _ in range(n):
            w, = struct.unpack_from('<H', d, p); p += 2
            if v >= 4:
                f, = struct.unpack_from('<H', d, p); p += 2
                if (f >> 4) & 3 == 2: p += 2
                if f & 8: s, p = self.fill(d, p, 3); out.append((w / 20, s[1] if s[0] == 'solid' else (0, 0, 0, 255))); continue
                out.append((w / 20, tuple(d[p:p + 4]))); p += 4
            else:
                k = 4 if v == 3 else 3
                out.append((w / 20, tuple(d[p:p + k]) + (255,) * (4 - k))); p += k
        return out, p

    def records(self, p, v, fl=None, ln=None):
        """[(fill or line style, is a line, [edges])], in the order they're drawn"""
        d = self.d
        r = Bits(d, p)
        nf, nl = r.u(4), r.u(4)
        fl, ln = fl or [('solid', (0, 0, 0, 255))], ln or []
        x = y = 0
        f0 = f1 = l0 = 0
        out, paths, strokes = [], {}, {}

        def flush():
            for k in sorted(paths): out.append((fl[k - 1], False, paths[k]))
            for k in sorted(strokes): out.append((ln[k - 1], True, strokes[k]))
            paths.clear(); strokes.clear()
        while True:
            if r.u(1):
                if r.u(1):
                    n = r.u(4) + 2
                    if r.u(1): dx, dy = r.s(n), r.s(n)
                    elif r.u(1): dx, dy = 0, r.s(n)
                    else: dx, dy = r.s(n), 0
                    e = (x, y, None, None, x + dx, y + dy)
                else:
                    n = r.u(4) + 2
                    cx, cy = x + r.s(n), y + r.s(n)
                    e = (x, y, cx, cy, cx + r.s(n), cy + r.s(n))
                e = tuple(None if q is None else q / 20 for q in e) if False else e
                if f0: paths.setdefault(f0, []).append((e[4], e[5], e[2], e[3], e[0], e[1]))
                if f1: paths.setdefault(f1, []).append(e)
                if l0: strokes.setdefault(l0, []).append(e)
                x, y = e[4], e[5]
            else:
                f = r.u(5)
                if f == 0: break
                if f & 1: n = r.u(5); x, y = r.s(n), r.s(n)
                if f & 2: f0 = r.u(nf)
                if f & 4: f1 = r.u(nf)
                if f & 8: l0 = r.u(nl)
                if f & 16:
                    flush()
                    fl, q = self.fills(d, r.end(), v)
                    ln, q = self.lines(d, q, v)
                    r = Bits(d, q)
                    nf, nl = r.u(4), r.u(4)
                    f0 = f1 = l0 = 0
        flush()
        return out

    def shape(self, i):
        if ('s', i) not in self.cache:
            c, q, l = self.chars[i]
            v = {2: 1, 22: 2, 32: 3, 83: 4}[c]
            b, p = rect(self.d, q + 2)
            if v == 4: _, p = rect(self.d, p); p += 1
            fl, p = self.fills(self.d, p, v)
            ln, p = self.lines(self.d, p, v)
            self.cache[('s', i)] = b, self.records(p, v, fl, ln)
        return self.cache[('s', i)]

    def font(self, i):
        """{'glyphs': [records], 'codes', 'adv', 'ascent', 'descent', 'em'}"""
        if ('f', i) not in self.cache:
            c, q, l = self.chars[i]
            d, f = self.d, self.d[q + 2]
            n = d[q + 4]; name = d[q + 5:q + 5 + n].decode('latin-1').rstrip('\0'); p = q + 5 + n
            ng, = struct.unpack_from('<H', d, p); p += 2
            wide, k = f & 8, '<I' if f & 8 else '<H'
            s = 4 if wide else 2
            offs = [struct.unpack_from(k, d, p + s * j)[0] for j in range(ng)]
            codes_at = p + struct.unpack_from(k, d, p + s * ng)[0] if ng else p + s
            glyphs = [self.records(p + o, 1) for o in offs]
            cs = 2 if f & 4 or c == 75 else 1
            codes = [struct.unpack_from('<H' if cs == 2 else '<B', d, codes_at + cs * j)[0] for j in range(ng)]
            q2 = codes_at + cs * ng
            em = 1024 * (20 if c == 75 else 1)
            adv, asc, desc = [em * .5] * ng, em * .8, em * .2
            if f & 128:
                asc, desc, lead = struct.unpack_from('<Hhh', d, q2)
                adv = [struct.unpack_from('<h', d, q2 + 6 + 2 * j)[0] for j in range(ng)]
            self.cache[('f', i)] = {'glyphs': glyphs, 'codes': codes, 'adv': adv, 'ascent': asc, 'descent': desc, 'em': em, 'name': name}
        return self.cache[('f', i)]

    def text(self, i):
        """a static text: bounds, [(glyph records, matrix, colour)]"""
        if ('x', i) not in self.cache:
            c, q, l = self.chars[i]
            d = self.d
            b, p = rect(d, q + 2)
            tm, p = matrix(d, p)
            gb, ab = d[p], d[p + 1]; p += 2
            out, font, size, col, x, y = [], None, 0, (0, 0, 0, 255), 0, 0
            while d[p]:
                f = d[p]; p += 1
                if f & 8: font = self.font(struct.unpack_from('<H', d, p)[0]); p += 2
                if f & 4: k = 4 if c == 33 else 3; col = tuple(d[p:p + k]) + (255,) * (4 - k); p += k
                if f & 1: x = struct.unpack_from('<h', d, p)[0]; p += 2
                if f & 2: y = struct.unpack_from('<h', d, p)[0]; p += 2
                if f & 8: size, = struct.unpack_from('<H', d, p); p += 2
                n = d[p]; r = Bits(d, p + 1)
                for _ in range(n):
                    g, a = r.u(gb), r.s(ab)
                    s = size / font['em']
                    # (glyphs are in em units, drawn as twips)
                    out.append((font['glyphs'][g], mul(tm, (s, 0, 0, s, x / 20, y / 20)), col))
                    x += a
                p = r.end()
            self.cache[('x', i)] = b, out
        return self.cache[('x', i)]

    def edit(self, i):
        """a text field"""
        c, q, l = self.chars[i]
        d = self.d
        b, p = rect(d, q + 2)
        f, = struct.unpack_from('>H', d, p); p += 2
        t = {'bounds': b, 'font': None, 'size': 12, 'color': (0, 0, 0, 255), 'align': 0, 'margin': (0, 0), 'text': '',
             'html': bool(f & 2), 'leading': 0, 'lines': bool(f & 0x2000), 'wrap': bool(f & 0x4000)}
        if f & 0x100: t['font'], = struct.unpack_from('<H', d, p); p += 2
        if f & 0x100: t['size'] = struct.unpack_from('<H', d, p)[0] / 20; p += 2
        if f & 0x400: t['color'] = tuple(d[p:p + 4]); p += 4
        if f & 0x200: p += 2
        if f & 0x20:
            t['align'] = d[p]; lm, rm, ind, lead = struct.unpack_from('<HHhh', d, p + 1)
            t['margin'] = lm / 20, rm / 20; t['leading'] = lead / 20; p += 9
        t['var'], p = string(d, p)
        if f & 0x8000: t['text'] = string(d, p)[0]
        t['default'] = t['text']
        if t['html']:
            # the first <font>'s colour and size, the paragraphs as lines
            m = re.search(r'color="#(\w{6})"', t['text'])
            if m: t['color'] = tuple(bytes.fromhex(m.group(1))) + (255,)
            m = re.search(r'size="(\d+)"', t['text'])
            if m: t['size'] = float(m.group(1))
            t['default'] = html.unescape(re.sub(r'<[^>]*>', '', re.sub(r'</p>|<br ?/?>', '\n', t['text']))).rstrip('\n')
        t['default'] = t['default'].replace('\r', '\n')
        return t

    # --- drawing ---
    # lines as high as the font says (the credits: 47 lines in one field), or 1.2 times its size
    fontlines = False


    def outline(self, cr, edges, k=.05):
        """joins the edges into closed outlines"""
        left = {}
        for e in edges: left.setdefault((e[0], e[1]), []).append(e)
        while left:
            e = next(iter(left.values()))[0]
            cr.move_to(e[0] * k, e[1] * k)
            at = (e[0], e[1])
            while at in left:
                e = left[at].pop(0)
                if not left[at]: del left[at]
                if e[2] is None: cr.line_to(e[4] * k, e[5] * k)
                else:
                    x0, y0, cx, cy, x1, y1 = (v * k for v in e)
                    cr.curve_to(x0 + (cx - x0) * 2 / 3, y0 + (cy - y0) * 2 / 3, x1 + (cx - x1) * 2 / 3, y1 + (cy - y1) * 2 / 3, x1, y1)
                at = (e[4], e[5])

    @staticmethod
    def rgba(col, cx):
        return tuple(min(1, max(0, col[i] / 255 * cx[i] + cx[4 + i] / 255)) for i in range(4))

    def paint(self, cr, recs, m, cx, k=.05, colour=None):
        for style, line, edges in recs:
            cr.save()
            cr.transform(cairo.Matrix(*m))
            if line:
                w, col = style
                for e in edges:
                    cr.move_to(e[0] * k, e[1] * k); self.outline(cr, [e], k)
                cr.set_source_rgba(*self.rgba(col, cx))
                s = math.sqrt(abs(m[0] * m[3] - m[1] * m[2])) or 1
                cr.set_line_width(max(w, 1 / s)); cr.set_line_cap(1); cr.set_line_join(1)
                cr.stroke(); cr.restore(); continue
            self.outline(cr, edges, k)
            cr.set_fill_rule(cairo.FILL_RULE_EVEN_ODD)
            if style[0] == 'solid' or colour:
                cr.set_source_rgba(*self.rgba(colour or style[1], cx)); cr.fill()
            elif style[0] in ('linear', 'radial'):
                g = cairo.LinearGradient(-819.2, 0, 819.2, 0) if style[0] == 'linear' else cairo.RadialGradient(0, 0, 0, 0, 0, 819.2)
                for u, col in style[2]: g.add_color_stop_rgba(u, *self.rgba(col, cx))
                im = cairo.Matrix(*style[1]); im.invert(); g.set_matrix(im)
                cr.set_source(g); cr.fill()
            else:
                px = self.bitmap(style[1])
                if px is not None:
                    if cx != PLAIN and any(abs(cx[j] - PLAIN[j]) > .002 for j in (0, 1, 2, 4, 5, 6)):
                        a = px[..., 3:].astype(float)
                        rgb = px[..., :3] * np.array([cx[2], cx[1], cx[0]]) + a / 255 * np.array([cx[6], cx[5], cx[4]])
                        px = np.dstack([np.clip(rgb, 0, a), a]).round().astype(np.uint8)
                    px = np.ascontiguousarray(px)
                    sf = cairo.ImageSurface.create_for_data(bytearray(px.tobytes()), cairo.FORMAT_ARGB32, px.shape[1], px.shape[0])
                    pt = cairo.SurfacePattern(sf)
                    a, b, c, e, x, y = style[2]
                    im = cairo.Matrix(a / 20, b / 20, c / 20, e / 20, x, y)
                    try: im.invert()
                    except cairo.Error: cr.restore(); continue
                    pt.set_matrix(im)
                    pt.set_extend(cairo.EXTEND_REPEAT if style[3] else cairo.EXTEND_PAD)
                    pt.set_filter(cairo.FILTER_GOOD if style[4] or self.smooth else cairo.FILTER_NEAREST)
                    cr.set_source(pt)
                    al = min(1, max(0, cx[3] + cx[7] / 255))
                    if al < .999: cr.clip(); cr.paint_with_alpha(al)
                    else: cr.fill()
            cr.restore()

    def draw(self, cr, i, t, m, cx=PLAIN, state=1, texts=None, hide=()):
        """a character at its frame t. texts: {variable: what a field shows}"""
        k = self.kind(i)
        if k == 'shape': self.paint(cr, self.shape(i)[1], m, cx)
        elif k == 'text':
            for g, gm, col in self.text(i)[1]: self.paint(cr, g, mul(m, gm), cx, .05, col)
        elif k == 'edit': self.field(cr, i, m, cx, texts)
        elif k == 'button': self.frame(cr, self.button(i, state), t, m, cx, texts, hide)
        elif k == 'sprite':
            fr = self.sprite(i)
            if fr: self.frame(cr, fr[t % len(fr)], t % len(fr), m, cx, texts, hide)

    def field(self, cr, i, m, cx, texts):
        t = self.edit(i)
        s = (texts or {}).get(t['var'], t['default']) if t['var'] else t['default']
        if not s or t['font'] not in self.chars: return
        f = self.font(t['font'])
        k = t['size'] / f['em']
        x0, y0, x1, y1 = t['bounds']
        y = y0 + 2 + f['ascent'] * k
        lines = []
        for line in s.split('\n'):
            # word wrap
            at = ''
            for word in line.split(' ') if t['wrap'] else [line]:
                w = sum(f['adv'][f['codes'].index(ord(ch))] for ch in at + ' ' + word if ord(ch) in f['codes']) * k
                if at and w > x1 - x0 - 4: lines.append(at); at = word
                else: at = at + ' ' + word if at else word
            lines.append(at)
        for line in lines:
            gl = [f['codes'].index(ord(ch)) for ch in line if ord(ch) in f['codes']]
            w = sum(f['adv'][g] for g in gl) * k
            x = x0 + 2 if t['align'] == 0 else x1 - 2 - w if t['align'] == 1 else (x0 + x1 - w) / 2
            for g in gl:
                self.paint(cr, f['glyphs'][g], mul(m, (k * 20, 0, 0, k * 20, x, y)), cx, .05, t['color'])
                x += f['adv'][g] * k
            y += ((f['ascent'] + f['descent']) * k if self.fontlines else t['size'] * 1.2) + t['leading']

    def frame(self, cr, f, t, m, cx, texts=None, hide=()):
        clips = []
        for depth in sorted(f):
            while clips and depth > clips[-1]: clips.pop(); cr.restore()
            o = f[depth]
            if o['name'] in hide: continue
            om = mul(m, o['m'])
            if o['clip']:
                cr.save(); self.path(cr, o['id'], t - o['since'], om); cr.set_fill_rule(cairo.FILL_RULE_WINDING); cr.clip()
                clips.append(o['clip']); continue
            if o['c'][3] <= 0 and o['c'][7] <= 0: continue
            if o['filters']: self.filtered(cr, o, t, om, cx, texts, hide)
            else: self.draw(cr, o['id'], t - o['since'], om, tint(cx, o['c']), 1, texts, hide)
        for _ in clips: cr.restore()

    def path(self, cr, i, t, m):
        k = self.kind(i)
        if k == 'shape':
            cr.save(); cr.transform(cairo.Matrix(*m))
            for style, line, edges in self.shape(i)[1]:
                if not line: self.outline(cr, edges)
            cr.restore()
        elif k == 'sprite':
            fr = self.sprite(i)
            for o in fr[t % len(fr)].values() if fr else (): self.path(cr, o['id'], t - o['since'], mul(m, o['m']))

    def filtered(self, cr, o, t, m, cx, texts, hide):
        import cairo as C
        x0, y0, x1, y1 = cr.clip_extents()
        dm = cr.get_matrix()
        s = math.hypot(dm.xx, dm.yx)
        w, h = int(math.ceil((x1 - x0) * s)) + 40, int(math.ceil((y1 - y0) * s)) + 40
        if w <= 0 or h <= 0: return
        sf = C.ImageSurface(C.FORMAT_ARGB32, w, h)
        c2 = C.Context(sf)
        c2.translate(20 - x0 * s, 20 - y0 * s); c2.scale(s, s)
        self.draw(c2, o['id'], t - o['since'], m, tint(cx, o['c']), 1, texts, hide)
        a = np.ndarray((h, w, 4), np.uint8, sf.get_data()).astype(float)

        def box(v, n, axis):
            n = max(1, int(round(n)))
            if n < 2: return v
            c = np.cumsum(np.insert(v, 0, 0, axis), axis)
            lo = np.clip(np.arange(v.shape[axis]) - n // 2, 0, v.shape[axis]); hi = np.clip(lo + n, 0, v.shape[axis])
            return (np.take(c, hi, axis) - np.take(c, lo, axis)) / n
        out = a
        for kind, col, bx, by, ang, dist, power, q in o['filters']:
            if kind == 'bevel': continue
            passes = max(1, q & 31 if kind in ('shadow', 'glow') else q >> 3)
            src = a if kind == 'blur' else a[..., 3]
            if kind == 'shadow':
                src = np.roll(src, (int(round(math.sin(ang) * dist * s)), int(round(math.cos(ang) * dist * s))), (0, 1))
            for _ in range(min(passes, 3)): src = box(box(src, bx * s, 1), by * s, 0)
            if kind == 'blur': out = src; continue
            g = np.clip(src * power, 0, 255) * (col[3] / 255)
            under = np.dstack([g * col[2] / 255, g * col[1] / 255, g * col[0] / 255, g])
            inner = not q & 32 if False else False
            out = out + under * (1 - out[..., 3:] / 255)
        out = np.ascontiguousarray(np.clip(out, 0, 255).round().astype(np.uint8))
        r = C.ImageSurface.create_for_data(bytearray(out.tobytes()), C.FORMAT_ARGB32, w, h)
        cr.save(); cr.translate(x0, y0); cr.scale(1 / s, 1 / s); cr.set_source_surface(r, -20, -20); cr.paint(); cr.restore()

    def picture(self, f, t, scale=1.0, size=None, origin=(0, 0), texts=None, hide=(), back=None):
        """a frame drawn on a canvas: PIL image (size, origin: in the page's pixels)"""
        w, h = size or (self.size[2], self.size[3])
        sf = cairo.ImageSurface(cairo.FORMAT_ARGB32, int(round(w * scale)), int(round(h * scale)))
        cr = cairo.Context(sf)
        if back: cr.set_source_rgb(*back); cr.paint()
        cr.scale(scale, scale); cr.translate(-origin[0], -origin[1])
        cr.rectangle(origin[0], origin[1], w, h); cr.clip()
        self.frame(cr, f, t, ID, PLAIN, texts, hide)
        return to_pil(sf)


def to_pil(sf):
    a = np.ndarray((sf.get_height(), sf.get_width(), 4), np.uint8, sf.get_data()).astype(float)
    al = np.maximum(a[..., 3:], 1)
    rgb = np.clip(a[..., [2, 1, 0]] * 255 / al, 0, 255).round()
    return Image.fromarray(np.dstack([rgb, a[..., 3]]).astype(np.uint8))


if __name__ == '__main__':
    s = Swf(sys.argv[1])
    if sys.argv[2] == 'labels':
        print(s.size, s.fps, 'fps', len(s.root), 'frames')
        for k, v in sorted(s.labels.items(), key=lambda a: a[1]): print(v, k)
    else:
        n = int(sys.argv[2]) if sys.argv[2].isdigit() else s.labels[sys.argv[2]]
        s.picture(s.root[n], n, back=(1, 1, 1)).save(sys.argv[3])
