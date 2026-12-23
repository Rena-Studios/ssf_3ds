# flabmp.py: decode the bitmap streams ("Media N") of a binary Flash 8 FLA
#   03 05 = 32-bit ARGB (premultiplied), 03 03 = 8-bit palette
# usage: flabmp.py file.fla outdir   -> outdir/Media_N.png + index.txt
import olefile, struct, zlib, sys, os
from PIL import Image


def chunks(d, p):
    out = b''
    while p + 2 <= len(d):
        n = struct.unpack_from('<H', d, p)[0]; p += 2
        if n == 0: break
        out += d[p:p + n]; p += n
    return zlib.decompress(out)


def decode(d):
    sig, stride, w, h = struct.unpack_from('<HHHH', d, 0)
    if sig == 0x0503:
        alpha, comp = d[24], d[25]
        raw = chunks(d, 26) if comp else d[26:26 + stride * h]
        im = Image.new('RGBA', (w, h)); px = []
        for y in range(h):
            row = raw[y * stride:y * stride + w * 4]
            for x in range(w):
                a, r, g, b = row[x * 4:x * 4 + 4]
                if not alpha: a = 255
                if 0 < a < 255: r, g, b = (min(255, r * 255 // a), min(255, g * 255 // a), min(255, b * 255 // a))
                px.append((r, g, b, a))
        im.putdata(px); return im
    if sig == 0x0303:
        alpha = d[24]; nc = struct.unpack_from('<H', d, 25)[0] or 256
        pal = []
        for i in range(nc):
            a, r, g, b = d[27 + i * 4:31 + i * 4]
            pal.append((r, g, b, a))
        raw = chunks(d, 28 + nc * 4)
        im = Image.new('RGBA', (w, h)); px = []
        for y in range(h):
            row = raw[y * stride:y * stride + w]
            for x in range(w): px.append(pal[row[x]] if row[x] < nc else (0, 0, 0, 0))
        im.putdata(px); return im
    return None


if __name__ == '__main__':
    o = olefile.OleFileIO(sys.argv[1]); out = sys.argv[2]; os.makedirs(out, exist_ok=True)
    idx = open(os.path.join(out, 'index.txt'), 'w')
    for e in sorted(o.listdir(), key=lambda e: int(e[0].split()[1]) if e[0].startswith('Media') else 0):
        if not e[0].startswith('Media'): continue
        d = o.openstream(e).read()
        if len(d) < 30 or d[0] != 3 or d[1] not in (3, 5): continue
        try: im = decode(d)
        except Exception as ex: print(e[0], 'fail', ex); continue
        if im is None: continue
        fn = e[0].replace(' ', '_') + '.png'; im.save(os.path.join(out, fn))
        idx.write(f'{e[0]}\t{im.width}x{im.height}\t{"argb" if d[1] == 5 else "pal"}\n')
    print('done')
