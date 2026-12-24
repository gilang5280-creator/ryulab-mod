"""Draws a simulator frame's drawing (h.shot: R, T, U, I, P, M and E lines) as a PNG, as ViceHook's overlay would.

    python3 tools/theme_render.py <run folder> <name> [<name> ...]   ->  <run folder>/<name>.png

R a rectangle, T text, U text in one of ViceHook's fonts (drawTextFont), I a picture, P a polygon (drawPoly, even-odd), M a mask (beginMask: its grid is the PGM file the
theme run wrote), E the end of a mask. The game behind is a dusk gradient. Needs cairocffi and Pillow. The menu's part
of the window is kept (the whole window with --full).
"""
import os
import sys

import cairocffi as cairo
from PIL import Image

W, H = 1920, 1080


def rgba(hexs):
    c = int(hexs, 16)
    return ((c >> 24) & 255) / 255, ((c >> 16) & 255) / 255, ((c >> 8) & 255) / 255, (c & 255) / 255


_images = {}


def picture(path):
    if path not in _images:
        im = Image.open(path).convert('RGBA')
        r, g, b, a = im.split()
        # cairo wants premultiplied BGRA
        data = bytearray(Image.merge('RGBA', (b, g, r, a)).tobytes())
        for i in range(0, len(data), 4):
            al = data[i + 3]
            if al < 255:
                data[i] = data[i] * al // 255
                data[i + 1] = data[i + 1] * al // 255
                data[i + 2] = data[i + 2] * al // 255
        surf = cairo.ImageSurface.create_for_data(data, cairo.FORMAT_ARGB32, im.width, im.height, im.width * 4)
        _images[path] = (surf, im.width, im.height, data)
    return _images[path]


def mask_surface(path):
    im = Image.open(path).convert('L')
    data = bytearray(im.tobytes())
    stride = cairo.ImageSurface.format_stride_for_width(cairo.FORMAT_A8, im.width)
    buf = bytearray(stride * im.height)
    for y in range(im.height):
        buf[y * stride:y * stride + im.width] = data[y * im.width:(y + 1) * im.width]
    return cairo.ImageSurface.create_for_data(buf, cairo.FORMAT_A8, im.width, im.height, stride), im.width, im.height, buf


def render(folder, name, full):
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H)
    cr = cairo.Context(surf)
    sky = cairo.LinearGradient(0, 0, 0, H)
    sky.add_color_stop_rgb(0, 0.92, 0.47, 0.37)
    sky.add_color_stop_rgb(1, 0.16, 0.20, 0.37)
    cr.set_source(sky)
    cr.paint()
    cr.select_font_face('DejaVu Sans', cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)
    masks = []
    for line in open(os.path.join(folder, name + '.txt'), encoding='utf-8', errors='replace'):
        p = line.rstrip('\n').split(' ')
        k = p[0]
        if k == 'R':
            x, y, w, h = [float(v) for v in p[1:5]]
            cr.set_source_rgba(*rgba(p[5]))
            cr.rectangle(round(x * W), round(y * H), round((x + w) * W) - round(x * W), round((y + h) * H) - round(y * H))
            cr.fill()
        elif k == 'P':
            n = int(p[2])
            pts = [float(v) for v in p[3:3 + 2 * n]]
            cr.set_source_rgba(*rgba(p[1]))
            cr.set_fill_rule(cairo.FILL_RULE_EVEN_ODD)
            cr.move_to(pts[0] * W, pts[1] * H)
            for i in range(1, n):
                cr.line_to(pts[2 * i] * W, pts[2 * i + 1] * H)
            cr.close_path()
            cr.fill()
        elif k in ('T', 'U'):
            x, y, size = [float(v) for v in p[1:4]]
            align = int(p[5])
            font = int(p[6]) if k == 'U' else 0
            s = ' '.join(p[7:] if k == 'U' else p[6:])
            # ViceHook's fonts as near as the system has them: Segoe UI, Impact, Bahnschrift (condensed bold, semi, light), Georgia
            face = {1: ('DejaVu Sans Condensed', cairo.FONT_WEIGHT_BOLD), 2: ('DejaVu Sans Condensed', cairo.FONT_WEIGHT_BOLD),
                    3: ('DejaVu Sans Condensed', cairo.FONT_WEIGHT_NORMAL), 4: ('DejaVu Sans', cairo.FONT_WEIGHT_NORMAL),
                    5: ('DejaVu Serif', cairo.FONT_WEIGHT_NORMAL)}.get(font, ('DejaVu Sans', cairo.FONT_WEIGHT_BOLD))
            cr.select_font_face(face[0], cairo.FONT_SLANT_NORMAL, face[1])
            px = max(6.0, size * H)
            cr.set_font_size(px * 0.93)
            adv = cr.text_extents(s)[4]  # x_advance
            tx = x * W - (adv * 0.5 if align == 1 else adv if align == 2 else 0)
            cr.set_source_rgba(*rgba(p[4]))
            cr.move_to(tx, y * H + 1.079 * px * 0.93)
            cr.show_text(s)
        elif k == 'I':
            path = ' '.join(p[1:-5])  # a path may have spaces: the five numbers are the last
            x, y, w, h, o = [float(v) for v in p[-5:]]
            if not os.path.exists(path):
                continue
            img, iw, ih, _ = picture(path)
            cr.save()
            cr.rectangle(x * W, y * H, w * W, h * H)
            cr.clip()
            cr.translate(x * W, y * H)
            cr.scale(w * W / iw, h * H / ih)
            cr.set_source_surface(img, 0, 0)
            cr.get_source().set_filter(cairo.FILTER_GOOD)
            cr.paint_with_alpha(o)
            cr.restore()
        elif k == 'M':
            masks.append(os.path.join(folder, p[3]))
            cr.push_group()
        elif k == 'E' and masks:
            group = cr.pop_group()
            m, mw, mh, _ = mask_surface(masks.pop())
            cr.set_source(group)
            cr.save()
            cr.scale(W / mw, H / mh)
            pat = cairo.SurfacePattern(m)
            pat.set_filter(cairo.FILTER_BILINEAR)
            cr.restore()
            matrix = cairo.Matrix(xx=mw / W, yy=mh / H)
            pat.set_matrix(matrix)
            cr.mask(pat)
    out = os.path.join(folder, name + '.png')
    surf.write_to_png(out)
    if not full:
        Image.open(out).crop((20, 20, 1320, 860)).save(out)
    return out


if __name__ == '__main__':
    args = [a for a in sys.argv[2:] if a != '--full']
    for n in args:
        print(render(sys.argv[1], n, '--full' in sys.argv))
