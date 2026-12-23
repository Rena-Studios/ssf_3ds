# flashape.py: shapes of a binary Flash 8 FLA (CPicShape / frame drawings)
# Coordinates come out in twips (1/20 px).
import struct


class Bad(Exception):
    pass


def coord(d, p, t):
    """one point of edge type t: 0 none, 1 = 2*i16 /256, 2 = 2*i32 /256, 3 = 2*i16 /2 (twips)"""
    if t == 0: return None, p
    if t == 1: x, y = struct.unpack_from('<hh', d, p); return (x / 256, y / 256), p + 4
    if t == 2: x, y = struct.unpack_from('<ii', d, p); return (x / 256, y / 256), p + 8
    x, y = struct.unpack_from('<hh', d, p); return (x / 2, y / 2), p + 4


def read_fill(d, p):
    r, g, b, a = d[p:p + 4]; t = struct.unpack_from('<H', d, p + 4)[0]; p += 6
    f = {'type': t, 'color': (r, g, b, a)}
    if t == 0:
        return f, p
    if t & 0x40:  # bitmap
        m = struct.unpack_from('<6i', d, p); p += 24
        f['matrix'] = (m[0] / 65536, m[1] / 65536, m[2] / 65536, m[3] / 65536, m[4], m[5])
        f['media'] = struct.unpack_from('<H', d, p)[0]; p += 2
        return f, p
    if t & 0x10:  # gradient: matrix, n, 8 bytes (focal point, spread...), n * (ratio, rgba)
        m = struct.unpack_from('<6i', d, p); p += 24
        f['matrix'] = (m[0] / 65536, m[1] / 65536, m[2] / 65536, m[3] / 65536, m[4], m[5])
        n = d[p]; p += 1
        if n > 15: raise Bad('grad n %d' % n)
        p += 8
        st = []
        for i in range(n):
            st.append((d[p], tuple(d[p + 1:p + 5]))); p += 5
        f['stops'] = st
        return f, p
    raise Bad('fill type %x' % t)


def read_shape(d, p):
    """d[p] == 5. Returns (shape, end)"""
    if d[p] != 5: raise Bad('no 05')
    p += 5
    nf = struct.unpack_from('<H', d, p)[0]; p += 2
    if nf > 200: raise Bad('nfills')
    fills = []
    for i in range(nf):
        f, p = read_fill(d, p); fills.append(f)
    nl = struct.unpack_from('<H', d, p)[0]; p += 2
    if nl > 200: raise Bad('nlines')
    lines = []
    for i in range(nl):
        r, g, b, a = d[p:p + 4]; w = struct.unpack_from('<H', d, p + 4)[0]; p += 6
        extra = d[p:p + 10]; p += 10
        f, p = read_fill(d, p)
        lines.append({'color': (r, g, b, a), 'width': w, 'fill': f, 'extra': extra})
    # (line, fill0, fill1, x0, y0, cx, cy, x1, y1), cx None for a straight edge. Style
    # indices start at 1 (0: none); bit 15 is a flag to mask off
    edges = []
    ln = f0 = f1 = 0; x = y = 0.0
    while True:
        fl = d[p]; p += 1
        if fl == 0: break
        if fl & 0x40:
            if fl & 0x80: ln, f0, f1 = d[p], d[p + 1], d[p + 2]; p += 3
            else: ln, f0, f1 = struct.unpack_from('<HHH', d, p); p += 6
        mv, p = coord(d, p, fl & 3)
        if mv is not None: x, y = x + mv[0], y + mv[1]  # relative to the pen too (it starts at 0, 0)
        c, p = coord(d, p, (fl >> 2) & 3)
        a, p = coord(d, p, (fl >> 4) & 3)
        if a is None: raise Bad('no anchor fl=%x' % fl)
        if c is not None:
            # both the control point and the end are relative to the edge's start
            edges.append((ln, f0, f1, x, y, x + c[0], y + c[1], x + a[0], y + a[1]))
            x, y = x + a[0], y + a[1]
        else:
            edges.append((ln, f0, f1, x, y, None, None, x + a[0], y + a[1]))
            x, y = x + a[0], y + a[1]
        if len(edges) > 20000: raise Bad('too many edges')
    return {'fills': fills, 'lines': lines, 'edges': edges}, p


def bounds(sh):
    xs, ys = [], []
    for e in sh['edges']:
        xs += [e[3], e[7]]; ys += [e[4], e[8]]
        if e[5] is not None: xs.append(e[5]); ys.append(e[6])
    if not xs: return None
    return min(xs), min(ys), max(xs), max(ys)


def transform(sh, m):
    """apply a matrix (a b c d tx ty, translation in twips) to a shape: edges and fill matrices"""
    a, b, c, d, tx, ty = m
    def pt(x, y):
        return a * x + c * y + tx, b * x + d * y + ty
    edges = []
    for ln, f0, f1, x0, y0, cx, cy, x1, y1 in sh['edges']:
        x0, y0 = pt(x0, y0); x1, y1 = pt(x1, y1)
        if cx is not None: cx, cy = pt(cx, cy)
        edges.append((ln, f0, f1, x0, y0, cx, cy, x1, y1))
    sh['edges'] = edges
    for f in sh['fills'] + [l['fill'] for l in sh['lines']]:
        if 'matrix' in f:
            A, B, C, D, TX, TY = f['matrix']
            f['matrix'] = (a * A + c * B, b * A + d * B, a * C + c * D, b * C + d * D, a * TX + c * TY + tx, b * TX + d * TY + ty)


def find_shapes(d):
    """every parseable shape block in a stream: [(offset, shape)]
    A shape comes after its matrix (80 00 00 00 80 00 00 03, then a b c d in
    16.16 and tx ty in twips, as i32): groups are often moved, flipped or turned."""
    out = []; p = 0
    while True:
        p = d.find(b'\x05', p)
        if p < 0 or p + 8 > len(d): break
        try:
            sh, end = read_shape(d, p)
            if sh['edges'] or sh['fills']:
                if p >= 32 and d[p - 32:p - 24] == b'\x80\x00\x00\x00\x80\x00\x00\x03':
                    m = struct.unpack_from('<6i', d, p - 24)
                    transform(sh, (m[0] / 65536, m[1] / 65536, m[2] / 65536, m[3] / 65536, m[4], m[5]))
                out.append((p, sh)); p = end; continue
        except (Bad, struct.error, IndexError):
            pass
        p += 1
    return out
