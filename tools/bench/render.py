# render.py shots/x.txt out.png : redraws a frame's draw calls (top screen over the bottom one)
import sys, cairo
import os
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'gfx') + '/'
surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, 400, 480); cr = cairo.Context(surf)
def col(c):
    c = int(c); return ((c & 255) / 255, (c >> 8 & 255) / 255, (c >> 16 & 255) / 255, (c >> 24 & 255) / 255)
def origin(s):
    cr.restore(); cr.save()
    if s == 1: cr.translate(40, 240); cr.rectangle(0, 0, 320, 240); cr.clip()
    else: cr.rectangle(0, 0, 400, 240); cr.clip()
cache = {}
cr.set_source_rgb(0, 0, 0); cr.paint(); cr.save()
for line in open(sys.argv[1]):
    p = line.rstrip('\n').split(' '); op, s = p[0], int(p[1]); origin(s); v = p[2:]
    if op == 'clear': cr.set_source_rgba(*col(v[0])); cr.paint()
    elif op == 'rect': x, y, w, h = map(float, v[:4]); cr.set_source_rgba(*col(v[4])); cr.rectangle(x, y, w, h); cr.fill()
    elif op == 'grad':
        x, y, w, h = map(float, v[:4]); g = cairo.LinearGradient(0, y, 0, y + h)
        g.add_color_stop_rgba(0, *col(v[4])); g.add_color_stop_rgba(1, *col(v[6])); cr.set_source(g); cr.rectangle(x, y, w, h); cr.fill()
    elif op == 'circle': x, y, r = map(float, v[:3]); cr.set_source_rgba(*col(v[3])); cr.arc(x, y, r, 0, 6.2832); cr.fill()
    elif op == 'tri':
        a = list(map(float, v[:6])); cr.set_source_rgba(*col(v[6])); cr.move_to(a[0], a[1]); cr.line_to(a[2], a[3]); cr.line_to(a[4], a[5]); cr.fill()
    elif op == 'line':
        a = list(map(float, v[:5])); cr.set_source_rgba(*col(v[5])); cr.set_line_width(a[4]); cr.move_to(a[0], a[1]); cr.line_to(a[2], a[3]); cr.stroke()
    elif op == 'mask':
        x, y, sx, sy = map(float, v[:4]); path = v[5]
        if path not in cache: cache[path] = cairo.ImageSurface.create_from_png(R + path)
        cr.save(); cr.set_source_rgba(*col(v[4])); cr.translate(x, y); cr.scale(sx, sy); cr.mask_surface(cache[path], 0, 0); cr.restore()
    elif op == 'rot':
        x, y, a, sx, sy = map(float, v[:5]); path = v[5]
        if path not in cache: cache[path] = cairo.ImageSurface.create_from_png(R + path)
        im = cache[path]
        cr.save(); cr.translate(x, y); cr.rotate(a); cr.scale(sx, sy); cr.set_source_surface(im, -im.get_width() / 2, -im.get_height() / 2); cr.paint(); cr.restore()
    elif op == 'img':
        x, y, sx, sy = map(float, v[:4]); a = col(v[4])[3]; path = v[5]
        if path not in cache: cache[path] = cairo.ImageSurface.create_from_png(R + path)
        cr.save(); cr.translate(x, y); cr.scale(sx, sy); cr.set_source_surface(cache[path], 0, 0)
        cr.get_source().set_filter(cairo.FILTER_NEAREST); cr.paint_with_alpha(a); cr.restore()
    elif op == 'text':
        x, y, sc = map(float, v[:3]); c, fl = v[3], int(v[4]); t = ' '.join(v[5:])
        cr.set_font_size(sc * 26); w = cr.text_extents(t).x_advance
        if fl & 2: x -= w / 2
        elif fl & 4: x -= w
        cr.set_source_rgba(*col(c)); cr.move_to(x, y + sc * 26 * .85); cr.show_text(t)
surf.write_to_png(sys.argv[2])
