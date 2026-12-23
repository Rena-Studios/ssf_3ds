# flatimeline.py: the timeline of a symbol (or scene) stream of a binary Flash 8 FLA
#
# Layers come one after the other, the bottom one first; a layer is its frames
# then its name (a MFC string followed by 3 bytes and ff ff ff ff). A frame is its objects
# (instances, raw shapes), then "18 <u16 duration> <tween> <06|1e> <ease> 00*4 01 00" and its
# properties, then its label or script strings (MFC strings).
import re, struct
from flashape import find_shapes

# 18, u16 duration, u8 tween (1 = motion tween), 06 or 1e, i16 ease (-100..100), 4 zeros, 01 00;
# a frame with a sound has its Media number (u16) then 01 and 5 zeros there
DUR = re.compile(rb'\x18(..)([\x00\x01])[\x06\x1e](..)(?:\x00{4}\x01\x00|(?!\x00\x00)(..)\x01\x00{5})', re.S)
# after it, the label's string and a few bytes, an empty string, then the tween's
# rotation: u32 direction (0: the shorter way, 1: clockwise, 2: counterclockwise), u32 turns
ROT = re.compile(rb'\x04\x00{3}\x01\x00{3}.{8}\xff\xfe\xff\x00(.{4})(.{4})', re.S)
# 04, flags (02: the instance has a colour effect), 00 00, the transformation point, 00 00 13, the matrix
INST = re.compile(rb'\x04[\x00-\x0f]\x00\x00.{8}\x00[\x00\x01]\x13(.{24})', re.S)
STR = re.compile(rb'\xff\xfe\xff(.)', re.S)
TEXT = re.compile(rb'(?:[\x09\x0a\x0d\x20-\x7e]\x00){20,}')
# a bitmap placed as it is (CPicBitmap): laid out like an instance, with 02 for 13, then u32 = its Media number
BMP = re.compile(rb'\x04[\x00-\x0f]\x00\x00.{8}\x00\x00\x02(.{24})(.{4})', re.S)


def strings(d):
    out = []
    for m in STR.finditer(d):
        n, k = m.group(1)[0], m.end()
        if n == 255:  # longer: a u16 length follows
            n = struct.unpack_from('<H', d, k)[0]; k += 2
            if k + 2 * n > len(d): continue
        if n: out.append((m.start(), d[k:k + 2 * n].decode('utf-16le', 'replace'), k + 2 * n))
    return out


def instances(d):
    out = []
    found = list(INST.finditer(d))
    for j, m in enumerate(found):
        a, b, c, dd, tx, ty = struct.unpack('<6i', m.group(1))
        if max(abs(tx), abs(ty)) > 1000000: continue  # not one: bytes of a drawing that look like it
        # the transformation point (what tweens turn and scale around), twips
        px, py = struct.unpack_from('<2i', d, m.start() + 4)
        # its colour effect: 5 bytes on, a multiplier (256 = 1) and an offset each for alpha, red, green, blue
        ma, oa, mr, dr, mg, dg, mb, db = struct.unpack_from('<8h', d, m.end() + 5)
        color = (mr / 256, mg / 256, mb / 256, ma / 256, dr, dg, db, oa)
        q = d.find(b'\xff\xfe\xff\x00', m.end())
        sym = struct.unpack_from('<I', d, q + 4)[0]
        # the instance name: the next string followed by 02 00 00 00, after its script
        stop = found[j + 1].start() if j + 1 < len(found) else len(d)
        name = ''
        for n in STR.finditer(d, q + 8, stop):
            k = n.group(1)[0]; e = n.end() + 2 * k
            if k == 255: continue  # (a long script)
            if d[e:e + 4] == b'\x02\x00\x00\x00':
                name = d[n.end():e].decode('utf-16le', 'replace')
                break
        out.append((m.start(), {'sym': sym, 'name': name, 'point': (px / 20, py / 20), 'script': '', 'color': color,
                                'matrix': (a / 65536, b / 65536, c / 65536, dd / 65536, tx / 20, ty / 20)}))
    # its clip events (onClipEvent): text between it and the next instance (a
    # script over 255 characters has a longer length prefix, and comes before the name)
    for k, (o, i) in enumerate(out):
        end = out[k + 1][0] if k + 1 < len(out) else len(d)
        for t in TEXT.finditer(d, o, end):
            txt = t.group().decode('utf-16le')
            if 'onClipEvent' in txt:
                i['script'] = txt[txt.index('onClipEvent'):]
                break
    return out


def bitmaps(d):
    """the placed bitmaps: [(offset, {'media', 'matrix'})] (matrix: bitmap px -> symbol px)"""
    out = []
    for m in BMP.finditer(d):
        a, b, c, dd, tx, ty = struct.unpack('<6i', m.group(1))
        media = struct.unpack('<I', m.group(2))[0]
        if 0 < media < 10000:
            out.append((m.start(), {'media': media, 'matrix': (a / 65536, b / 65536, c / 65536, dd / 65536, tx / 20, ty / 20)}))
    return out


def timeline(d):
    """[{'name', 'mask', 'frames': [{'start', 'duration', 'objects', 'shapes', 'bitmaps', 'label', 'scripts'}]}],
    bottom layer first. A mask layer isn't drawn: it cuts the layer under it."""
    marks = [(m.start(), struct.unpack('<H', m.group(1))[0], m.group(2)[0], struct.unpack('<h', m.group(3))[0],
              struct.unpack('<H', m.group(4))[0] if m.group(4) else None)
             for m in DUR.finditer(d)]
    insts = instances(d)
    bmps = bitmaps(d)
    shapes = find_shapes(d)
    layers = []; frames = []; prev = 0; t = 0
    # layer names, and their type (the 20th byte after the name: 4 = mask)
    names = [(o, s, d[e + 19] if e + 19 < len(d) else 0) for o, s, e in strings(d) if d[e + 3:e + 7] == b'\xff\xff\xff\xff']
    texts = [(o, s, e) for o, s, e in strings(d) if d[e + 3:e + 7] != b'\xff\xff\xff\xff' and d[e:e + 4] != b'\x02\x00\x00\x00']
    ni = 0
    for pos, dur, tween, ease, sound in marks:
        while ni < len(names) and names[ni][0] < pos:
            layers.append({'name': names[ni][1], 'mask': names[ni][2] == 4, 'frames': frames}); frames = []; t = 0; ni += 1
        fr = {'start': t, 'duration': dur, 'at': pos, 'tween': tween == 1, 'ease': ease,
              'objects': [i for o, i in insts if prev <= o < pos],
              'shapes': [s for o, s in shapes if prev <= o < pos and s['fills']],
              'bitmaps': [b for o, b in bmps if prev <= o < pos],
              'label': None, 'scripts': [], 'rotate': (0, 0), 'sound': sound}
        r = ROT.search(d, pos + 13, pos + 200)
        if tween == 1 and r:
            way, turns = struct.unpack('<2I', r.group(1) + r.group(2))
            if way in (1, 2) and turns < 100: fr['rotate'] = (way, turns)
        frames.append(fr); prev = pos; t += dur
    while ni < len(names):
        layers.append({'name': names[ni][1], 'mask': names[ni][2] == 4, 'frames': frames}); frames = []; ni += 1
    # labels and scripts: the strings after a frame's mark
    allf = [f for l in layers for f in l['frames']]
    for o, s, e in texts:
        k = [f for f in allf if f['at'] < o]
        if not k: continue
        f = max(k, key=lambda f: f['at'])
        if d[e:e + 8] == b'\x04\x00\x00\x00\x01\x00\x00\x00': f['label'] = s
        elif not s.startswith('<component'): f['scripts'].append(s)
    return layers


def length(layers):
    return max((f['start'] + f['duration'] for l in layers for f in l['frames']), default=0)


def frame_at(layer, t):
    for f in layer['frames']:
        if f['start'] <= t < f['start'] + f['duration']: return f
    return None
