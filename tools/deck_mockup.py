"""Phase 212.0: put the telemetry deck's mock-up together.

The 3D in each scene and every label's place come from the deck's own code
(tests/telemetry_deck.cpp --dump DIR --deck W H, which draws
core/TelemetryScene.h with a sample night); this only lays the panels, the
titles and the text over them the way gui/TelemetryDeck.h does, in the
bundled fonts, so the picture is the window as it will look.

    python tools/deck_mockup.py DIR OUT.png [--night]
"""
import sys
from PIL import Image, ImageDraw, ImageFont

ROOT = __file__.rsplit('/', 2)[0] if '/' in __file__ else '..'
FONTS = ROOT + '/assets/fonts/'

def font(name, px):
    return ImageFont.truetype(FONTS + name, int(px))

def hexrgb(h, a=1.0):
    v = int(h, 16)
    return ((v >> 16) & 255, (v >> 8) & 255, v & 255, int(255 * a))

def nv(c):
    r, g, b = c[:3]
    lum = 0.299 * r + 0.587 * g + 0.114 * b
    return (int(lum), int(lum * 0.10), 0) + tuple(c[3:])

def main():
    d, out = sys.argv[1], sys.argv[2]
    night = '--night' in sys.argv
    rows = [l.rstrip('\n').split('\t') for l in open(d + '/layout.tsv', encoding='utf-8')]
    deck = next(r for r in rows if r[0] == 'deck')
    W, H = int(deck[1]), int(deck[2])
    textPx, titlePx, bigPx, gap, pad = map(float, deck[3:8])
    img = Image.new('RGBA', (W, H), (12, 13, 15, 255))
    dr = ImageDraw.Draw(img, 'RGBA')
    tint = nv if night else (lambda c: c)
    body = font('SpaceMono-Regular.ttf', textPx)
    small = font('SpaceMono-Regular.ttf', titlePx)
    big = font('SpaceMono-Bold.ttf', bigPx)
    title = font('BarlowCondensed-Bold.ttf', titlePx * 1.25)
    label = font('BarlowCondensed-Regular.ttf', titlePx * 1.15)

    # The header.
    hx, hy, hw, hh = map(float, next(r for r in rows if r[0] == 'header')[1:5])
    dr.rounded_rectangle([hx, hy, hx + hw, hy + hh], radius=6, fill=tint((18, 19, 22, 255)), outline=tint((43, 46, 51, 255)))
    x = hx + pad * 1.6
    for r in rows:
        if r[0] != 'head':
            continue
        rgb, isbig, dot, text = r[1], r[2] == '1', r[3] == '1', r[4]
        f = big if isbig else title
        bb = dr.textbbox((0, 0), text, font=f)
        ty = hy + (hh - (bb[3] - bb[1])) / 2 - bb[1]
        if dot:
            rr = bigPx * 0.22
            cy = hy + hh / 2
            dr.ellipse([x, cy - rr, x + 2 * rr, cy + rr], fill=tint(hexrgb(rgb)))
            x += 2 * rr + pad
        dr.text((x, ty), text, font=f, fill=tint(hexrgb(rgb)))
        x += bb[2] - bb[0] + pad * 3.0
    hint = next((r[1] for r in rows if r[0] == 'hint'), '')
    bb = dr.textbbox((0, 0), hint, font=label)
    dr.text((hx + hw - pad * 1.6 - (bb[2] - bb[0]), hy + (hh - (bb[3] - bb[1])) / 2 - bb[1]), hint, font=label, fill=tint(hexrgb('8E9096')))

    names = {'ribbons': 'FOCUS AND TEMPERATURE', 'sky': 'SKY AND MOUNT', 'waterfall': 'HISTOGRAM',
             'sharpness': 'SHARPNESS AND SEEING', 'capture': 'CAPTURE'}
    keys = {'ribbons': '1', 'sky': '2', 'waterfall': '3', 'sharpness': '4', 'capture': '5'}
    lines = [(r[1], r[2]) for r in rows if r[0] == 'line']
    for r in rows:
        if r[0] != 'scene':
            continue
        name = r[1]
        sx, sy, sw, sh, vx, vy, vw, vh = map(float, r[2:10])
        sbig = font('SpaceMono-Bold.ttf', float(r[10])) if len(r) > 10 else big
        dr.rounded_rectangle([sx, sy, sx + sw, sy + sh], radius=8, fill=tint((18, 19, 22, 255)), outline=tint((43, 46, 51, 255)))
        scene = Image.open(d + '/' + name + '.ppm').convert('RGBA')
        if night:
            scene = Image.eval(scene.convert('RGB'), lambda v: v).convert('RGBA')
            px = scene.load()
            for yy in range(scene.size[1]):
                for xx in range(scene.size[0]):
                    px[xx, yy] = nv(px[xx, yy])
        mask = Image.new('L', scene.size, 0)
        ImageDraw.Draw(mask).rounded_rectangle([0, 0, scene.size[0] - 1, scene.size[1] - 1], radius=8, fill=255)
        img.paste(scene, (int(vx), int(vy)), mask)
        # Title, its key, and (the ribbons) the dock's lines along the row.
        t = keys[name] + '  ' + names[name]
        dr.text((sx + pad * 1.4, sy + pad * 0.7), t, font=title, fill=tint(hexrgb('8E9096')))
        if name == 'ribbons' and lines:
            bb = dr.textbbox((0, 0), t, font=title)
            lx = sx + pad * 1.4 + (bb[2] - bb[0]) + pad * 3
            for rgb, text in lines:
                tb = dr.textbbox((0, 0), text, font=small)
                if lx + tb[2] - tb[0] > sx + sw - pad:
                    break
                dr.text((lx, sy + pad * 0.7 + titlePx * 0.15), text, font=small, fill=tint(hexrgb(rgb)))
                lx += tb[2] - tb[0] + pad * 3
        for l in open(d + '/' + name + '.tsv', encoding='utf-8'):
            p = l.rstrip('\n').split('\t')
            lxp, lyp, rgb, a, align, size, text = float(p[0]), float(p[1]), p[2], float(p[3]), int(p[4]), int(p[5]), p[6]
            f = small if size == 1 else sbig if size == 2 else body
            bb = dr.textbbox((0, 0), text, font=f)
            tw = bb[2] - bb[0]
            ax = vx + lxp - (tw / 2 if align == 1 else tw if align == 2 else 0)
            # A dark halo under the text, as the window draws it, so it reads over the 3D.
            for ox, oy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                dr.text((ax + ox, vy + lyp - bb[1] + oy), text, font=f, fill=(8, 9, 11, 200))
            dr.text((ax, vy + lyp - bb[1]), text, font=f, fill=tint(hexrgb(rgb, a)))
    img.convert('RGB').save(out)

if __name__ == '__main__':
    main()
