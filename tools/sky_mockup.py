"""Phase 213.0: draw the Sky Map wall view's mock-up from the map's own scene.

Everything placed in the picture comes from the map's code: the sky, the
bezel, every glyph's points, every label and the legend and launch card are
src/sky/SkyScene.h's output, and the stars, planets and Moon are where the
catalogue (src/sky/SkyObject.h) puts them, sized as gui/SkyMapWindow.h draws
them. tests/sky_scene.cpp --dump DIR W H [dusk|night|liftoff] writes it;
this only rasterises it, at twice the size and scaled down for smooth
edges, in the bundled fonts.

    python tools/sky_mockup.py DIR/scene.tsv OUT.png [--nv]

--nv draws it through night vision, as the app does.
"""
import math
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = __file__.rsplit('/', 2)[0] if '/' in __file__ else '..'
FONTS = ROOT + '/assets/fonts/'
SS = 2  # supersampling


def rgba(s):
    r, g, b, a = (float(v) for v in s.split(','))
    return (r, g, b, a)


def nv_px(c):
    r, g, b = c[:3]
    lum = 0.299 * r + 0.587 * g + 0.114 * b
    return (lum, lum * 0.10, 0.0) + tuple(c[3:])


def main():
    path, out = sys.argv[1], sys.argv[2]
    nv = '--nv' in sys.argv
    tint = nv_px if nv else (lambda c: c)
    rows = [l.rstrip('\n').split('\t') for l in open(path, encoding='utf-8')]
    fr = next(r for r in rows if r[0] == 'frame')
    W, H = int(fr[1]), int(fr[2])
    cx, cy, R, fpx = (float(v) for v in fr[3:7])
    w2, h2 = W * SS, H * SS

    def to8(c):
        c = tint(c)
        return (int(max(0, min(1, c[0])) * 255), int(max(0, min(1, c[1])) * 255),
                int(max(0, min(1, c[2])) * 255), int(max(0, min(1, c[3])) * 255))

    def hexc(h, a=1.0):
        v = int(h, 16)
        return (((v >> 16) & 255) / 255, ((v >> 8) & 255) / 255, (v & 255) / 255, a)

    base = np.zeros((h2, w2, 4), dtype=np.float32)
    base[..., :] = np.array(list(tint(hexc('0C0D0F'))), dtype=np.float32)
    base[..., 3] = 1.0
    img = Image.fromarray((base * 255).astype(np.uint8), 'RGBA')

    def font(name, scale):
        return ImageFont.truetype(FONTS + name, max(6, int(fpx * scale * SS)))

    fonts = {
        'label': font('BarlowCondensed-Regular.ttf', 1.0),
        'labelbold': font('BarlowCondensed-Bold.ttf', 1.08),
        'small': font('BarlowCondensed-Regular.ttf', 0.80),
        'data': font('SpaceMono-Regular.ttf', 0.85),
        'hero': font('SpaceMono-Bold.ttf', 1.90),
        'status': font('SpaceMono-Regular.ttf', 0.80),
        'site': font('SpaceMono-Regular.ttf', 0.95),
        'title': font('BarlowCondensed-Bold.ttf', 1.08),
    }

    yy, xx = np.mgrid[0:h2, 0:w2].astype(np.float32)
    sky_mask = ((xx - cx * SS) ** 2 + (yy - cy * SS) ** 2) <= (R * SS) ** 2

    def composite(layer):
        nonlocal img
        img = Image.alpha_composite(img, layer)

    def radial(r):
        x, y, rad, clip = float(r[1]) * SS, float(r[2]) * SS, float(r[3]) * SS, r[4] == '1'
        stops = []
        for i in range(5, len(r), 2):
            stops.append((float(r[i]), tint(rgba(r[i + 1]))))
        d = np.sqrt((xx - x) ** 2 + (yy - y) ** 2) / rad
        col = np.zeros((h2, w2, 4), dtype=np.float32)
        for ch in range(4):
            col[..., ch] = np.interp(d, [s[0] for s in stops], [s[1][ch] for s in stops])
        inside = d <= 1.0
        if clip or True:
            inside &= sky_mask if clip else inside
        col[~inside] = 0
        a = (col[..., 3:4] * 255).astype(np.uint8)
        arr = np.concatenate([(col[..., :3] * 255).astype(np.uint8), a], axis=2)
        composite(Image.fromarray(arr, 'RGBA'))

    layer = None
    dr = None

    def new_layer():
        nonlocal layer, dr
        if layer is not None:
            composite(layer)
        layer = Image.new('RGBA', (w2, h2), (0, 0, 0, 0))
        dr = ImageDraw.Draw(layer, 'RGBA')

    def flush():
        nonlocal layer
        if layer is not None:
            composite(layer)
            layer = None

    def dashed_line(x0, y0, x1, y1, c, w):
        L = math.hypot(x1 - x0, y1 - y0)
        if L < 1:
            return
        dash = 6 * SS
        n = int(L / dash)
        for i in range(0, n, 2):
            t0, t1 = i / n, min(1, (i + 1) / n)
            dr.line([(x0 + (x1 - x0) * t0, y0 + (y1 - y0) * t0), (x0 + (x1 - x0) * t1, y0 + (y1 - y0) * t1)],
                    fill=c, width=max(1, int(w * SS)))

    def text(x, y, s, f, c, align=0):
        ft = fonts[f]
        bb = dr.textbbox((0, 0), s, font=ft)
        tw = bb[2] - bb[0]
        X = x * SS - (tw / 2 if align == 1 else tw if align == 2 else 0)
        dr.text((X, y * SS), s, font=ft, fill=c)

    planet_style = {
        'Mercury': ('A0A0B0', 5), 'Venus': ('FFFFCC', 8), 'Mars': ('FF6633', 7),
        'Jupiter': ('FFD280', 10), 'Saturn': ('C8A860', 9), 'Uranus': ('7FDFFF', 6), 'Neptune': ('4488FF', 6),
    }
    labels = []
    new_layer()
    for r in rows:
        t = r[0]
        if t == 'radial':
            flush()
            radial(r)
            new_layer()
        elif t == 'circle':
            x, y, rad = float(r[1]) * SS, float(r[2]) * SS, float(r[3]) * SS
            fill, w, dashed, c = r[4] == '1', float(r[5]), r[6] == '1', to8(rgba(r[7]))
            if fill:
                dr.ellipse([x - rad, y - rad, x + rad, y + rad], fill=c)
            elif dashed:
                n = max(24, int(2 * math.pi * rad / (12 * SS)))
                for i in range(0, n, 2):
                    a0, a1 = 360 * i / n, 360 * (i + 1) / n
                    dr.arc([x - rad, y - rad, x + rad, y + rad], a0, a1, fill=c, width=max(1, int(w * SS)))
            else:
                ww = max(1, int(w * SS))
                dr.ellipse([x - rad - ww / 2, y - rad - ww / 2, x + rad + ww / 2, y + rad + ww / 2], outline=c, width=ww)
        elif t == 'line':
            x0, y0, x1, y1 = (float(v) * SS for v in r[1:5])
            w, dashed, c = float(r[5]), r[6] == '1', to8(rgba(r[7]))
            if dashed:
                dashed_line(x0, y0, x1, y1, c, w)
            else:
                dr.line([(x0, y0), (x1, y1)], fill=c, width=max(1, int(round(w * SS))))
        elif t == 'panel':
            x, y, w, h, rad = (float(v) * SS for v in r[1:6])
            dr.rounded_rectangle([x, y, x + w, y + h], radius=rad, fill=to8(rgba(r[6])), outline=to8(rgba(r[7])),
                                 width=SS)
        elif t == 'poly':
            w = float(r[1])
            fill, edge = to8(rgba(r[2])), to8(rgba(r[3]))
            pts = [tuple(float(v) * SS for v in p.split(',')) for p in r[4].split(';')]
            dr.polygon(pts, fill=fill)
            dr.line(pts + [pts[0]], fill=edge, width=max(1, int(w * SS)))
        elif t == 'text':
            x, y, f, align = float(r[1]), float(r[2]), r[3], int(r[4])
            text(x, y, r[6], f, to8(rgba(r[5])), align)
        elif t == 'star':
            x, y, sz, mag = (float(v) for v in r[1:5])
            x, y, sz = x * SS, y * SS, sz * SS
            if mag < 2.5:
                h = sz * 2.4
                dr.ellipse([x - h, y - h, x + h, y + h], fill=to8(hexc('E2E2DF', 0.12)))
            dr.ellipse([x - sz, y - sz, x + sz, y + sz], fill=to8(hexc('E2E2DF', 0.9)))
        elif t == 'dso':
            x, y, sz = (float(v) * SS for v in r[1:4])
            c = to8(hexc('8FA7C4', 0.8))
            if r[4] == '1':
                dr.ellipse([x - sz, y - sz, x + sz, y + sz], outline=c, width=max(1, int(1.2 * SS)))
            else:
                dr.ellipse([x - sz, y - sz, x + sz, y + sz], fill=c)
        elif t == 'sprite':
            # A lit globe from the map's own renderer (sky/PlanetGlobe.h).
            x, y, ox, oy = (float(v) for v in r[1:5])
            w, h, name = int(r[5]), int(r[6]), r[7]
            raw = np.fromfile(path.rsplit('/', 1)[0] + '/' + name, dtype=np.uint8).reshape(h, w, 4).astype(np.float32)
            a = raw[..., 3:4] / 255.0
            rgb = np.where(a > 0, raw[..., [2, 1, 0]] / 255.0 / np.maximum(a, 1e-6), 0)
            if nv:
                lum = 0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2]
                rgb = np.stack([lum, lum * 0.10, lum * 0], axis=-1)
            arr = np.concatenate([np.clip(rgb, 0, 1), a], axis=2)
            spr = Image.fromarray((arr * 255).astype(np.uint8), 'RGBA').resize((w * SS, h * SS), Image.LANCZOS)
            layer.alpha_composite(spr, (int(round((x - ox) * SS)), int(round((y - oy) * SS))))
        elif t == 'moonlabel':
            x, y = float(r[1]), float(r[2])
            dr.text((x * SS, y * SS), 'Moon', font=fonts['title'], fill=to8(hexc('BFCCE6', 0.95)))
        elif t == 'planet':
            x, y, name, mag = float(r[1]) * SS, float(r[2]) * SS, r[3], float(r[4])
            if name == 'Moon':
                sz = 12 * SS
                dr.ellipse([x - sz - 5 * SS, y - sz - 5 * SS, x + sz + 5 * SS, y + sz + 5 * SS], fill=to8(hexc('B3BFD9', 0.18)))
                dr.ellipse([x - sz, y - sz, x + sz, y + sz], fill=to8(hexc('D9DEE6', 1.0)))
                illum = 0.5 - 0.5 * math.cos(2 * math.pi * mag)
                sx = x + sz * (1 - 2 * illum)
                srx = sz * abs(1 - 2 * illum)
                if srx > 0.5 * SS:
                    dr.ellipse([sx - srx, y - sz, sx + srx, y + sz], fill=to8(hexc('121316', 0.85)))
                dr.text((x + sz + 5 * SS, y - 10 * SS), 'Moon', font=fonts['title'], fill=to8(hexc('BFCCE6', 0.95)))
                continue
            col, sz = planet_style.get(name, ('8FA7C4', 7))
            sz *= SS
            dr.ellipse([x - sz, y - sz, x + sz, y + sz], fill=to8(hexc(col)))
            g = sz + 3 * SS
            dr.ellipse([x - g, y - g, x + g, y + g], outline=to8(hexc(col, 0.25)), width=int(1.5 * SS))
        elif t == 'mount':
            x, y = float(r[1]) * SS, float(r[2]) * SS
            c = to8(hexc('7DB38E', 0.9))
            a = 12 * SS
            dr.line([(x - a, y), (x + a, y)], fill=c, width=int(1.5 * SS))
            dr.line([(x, y - a), (x, y + a)], fill=c, width=int(1.5 * SS))
            dr.ellipse([x - 6 * SS, y - 6 * SS, x + 6 * SS, y + 6 * SS], outline=c, width=SS)
        elif t == 'label':
            labels.append((float(r[1]), float(r[2]), int(r[3]), to8(rgba(r[4])), r[5]))

    # Labels: already placed by the map's own placer (SkyScene.h PlaceLabels) in the dump.
    ft = fonts['label']
    for x, y, pr, c, s in labels:
        dr.text((x * SS, y * SS), s, font=ft, fill=c)

    # The status lines and the site panel, as the window draws them.
    sh = fpx * 0.8 + 6
    H_body = H
    for r in rows:
        if r[0] in ('status', 'status2'):
            yb = H - sh if r[0] == 'status' else H - 2 * sh
            text(W / 2, yb + 2, r[1], 'status', to8(hexc('8E9096', 0.9)), 1)
        if r[0] == 'site':
            head, body = r[1], r[2:]
            pad, lh = 9, fpx * 0.95 * 1.4
            tw = max(dr.textbbox((0, 0), s, font=fonts['site'])[2] for s in body) / SS
            w, h = tw + pad * 2 + 4, pad * 2 + fpx * 1.35 + lh * len(body)
            dr.rounded_rectangle([12 * SS, 10 * SS, (12 + w) * SS, (10 + h) * SS], radius=4 * SS,
                                 fill=to8(hexc('121316', 0.85)), outline=to8(hexc('2B2E33', 1.0)), width=SS)
            text(12 + pad, 10 + pad, head, 'label', to8(hexc('8FA7C4')))
            for i, s in enumerate(body):
                text(12 + pad, 10 + pad + fpx * 1.35 + lh * i, s, 'site', to8(hexc('E2E2DF', 0.9)))
    flush()
    img = img.resize((W, H), Image.LANCZOS)
    img.convert('RGB').save(out)
    print('wrote', out)


if __name__ == '__main__':
    main()
