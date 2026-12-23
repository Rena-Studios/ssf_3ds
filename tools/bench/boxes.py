# boxes.py shots/x.txt out.png [scale]: a frame of boxes.c (sprites, body in green, attackbox in red)
import sys, cairo
import os
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'gfx') + '/'
L = [l.split() for l in open(sys.argv[1])]
sc = float(sys.argv[3]) if len(sys.argv) > 3 else 3
B = [v for v in L if v[0] in ('body', 'atk')]
xs = [float(v[1]) for v in B] + [float(v[1]) + float(v[3]) for v in B]
ys = [float(v[2]) for v in B] + [float(v[2]) + float(v[4]) for v in B]
x0, y0 = min(xs) - 20, min(ys) - 20; W, H = int((max(xs) + 20 - x0) * sc), int((max(ys) + 20 - y0) * sc)
s = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H); c = cairo.Context(s)
c.set_source_rgb(.15, .15, .2); c.paint(); c.scale(sc, sc); c.translate(-x0, -y0)
for v in L:
    k = v[0]
    if k == 'ground':
        x, y, w, h = map(float, v[1:5]); c.set_source_rgba(.4, .4, .45, 1); c.rectangle(x, y, w, h); c.fill()
    elif k == 'spr':
        im = cairo.ImageSurface.create_from_png(R + v[1]); x, y, f = float(v[2]), float(v[3]), int(v[4])
        c.save(); c.translate(x, y); c.scale(f, 1); c.set_source_surface(im, 0, 0)
        c.get_source().set_filter(cairo.FILTER_NEAREST); c.paint(); c.restore()
    elif k in ('body', 'atk'):
        x, y, w, h = map(float, v[1:5]); c.set_line_width(1 / sc * 1.5)
        c.set_source_rgba(*((.2, 1, .3, .9) if k == 'body' else (1, .2, .2, .9))); c.rectangle(x, y, w, h); c.stroke()
    elif k == 'dot':
        c.set_source_rgba(1, 1, 0, 1); c.arc(float(v[1]), float(v[2]), 1.2, 0, 7); c.fill()
s.write_to_png(sys.argv[2])
