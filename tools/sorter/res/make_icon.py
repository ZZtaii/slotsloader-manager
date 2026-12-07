"""SF6 OVERDRIVE MANAGER's icon: two forward chevrons on a dark tile (Wael's choice 02/12/2026), in the Drive gauge's colours and style
(Wael 03/12/2026): each chevron a bright neon outline over a muted fill of the same hue, yellow to green from left to right, a soft
glow behind, as the in-game Drive gauge's segments (measured on a Training screenshot 03/12: outline #FFFF00 / fill #BCC200 at the
yellow end, outline #4EFF00 / fill #31B200 at the green end).
Drawn from scratch at 1024 px (no Capcom asset), written as manager.ico with Windows' sizes and manager_256.png.
Usage: python -I make_icon.py [out_dir]   (Pillow; out_dir defaults to this folder)"""
import math, os, sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
S = 1024
OUTLINE_Y, OUTLINE_G = (255, 255, 0, 255), (78, 255, 0, 255)      # the gauge's edges: yellow end, green end
FILL_Y, FILL_G = (188, 194, 0, 255), (49, 178, 0, 255)            # its segments' fill
BORDER = 30                                                       # the outline's width at 1024 px (the gauge: about a tenth of a segment's height)


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))


def gradient(size, c0, c1, x0, x1):
    """c0 at x0 to c1 at x1, left to right"""
    w, h = size
    row = Image.new("RGBA", (w, 1))
    px = row.load()
    for x in range(w):
        px[x, 0] = lerp(c0, c1, max(0.0, min(1.0, (x - x0) / float(x1 - x0))))
    return row.resize((w, h), Image.NEAREST)


def chevrons():
    """the two chevrons' polygons (Wael's shape, unchanged) and their horizontal extent"""
    w = 150
    polys = [[(ox, 220), (ox + w, 220), (ox + w + 260, 512), (ox + w, 804), (ox, 804), (ox + 260, 512)] for ox in (190, 470)]
    return polys, 190, 470 + w + 260


def draw():
    tile = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle([24, 24, S - 24, S - 24], radius=200, fill=255)
    dark = Image.new("RGBA", (S, S), (14, 14, 16, 255))
    ImageDraw.Draw(dark).rectangle([0, 0, S, S], fill=(14, 14, 16, 255))
    tile.paste(dark, (0, 0), mask)

    polys, x0, x1 = chevrons()
    shape = Image.new("L", (S, S), 0)
    edge = Image.new("L", (S, S), 0)
    ds, de = ImageDraw.Draw(shape), ImageDraw.Draw(edge)
    for p in polys:
        ds.polygon(p, fill=255)
        de.line(p + [p[0]], fill=255, width=2 * BORDER, joint="curve")
    border = ImageChops.multiply(edge, shape)                       # the outline: the inner half of the stroke
    inner = ImageChops.subtract(shape, border)

    outline_c = gradient((S, S), OUTLINE_Y, OUTLINE_G, x0, x1)
    fill_c = gradient((S, S), FILL_Y, FILL_G, x0, x1)
    art = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    art.paste(fill_c, (0, 0), inner)
    art.paste(outline_c, (0, 0), border)

    # the gauge's halo: the outline's colours blurred, a little wider than the shape, kept inside the tile
    halo_mask = shape.filter(ImageFilter.MaxFilter(9)).filter(ImageFilter.GaussianBlur(36))
    halo = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    halo.paste(gradient((S, S), FILL_Y, FILL_G, x0, x1), (0, 0), halo_mask.point(lambda v: int(v * 0.85)))
    halo = Image.composite(halo, Image.new("RGBA", (S, S)), mask)
    tile = Image.alpha_composite(tile, halo)
    return Image.alpha_composite(tile, art)


def main():
    out = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else HERE
    os.makedirs(out, exist_ok=True)
    img = draw()
    sizes = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
    big = img.resize((256, 256), Image.LANCZOS)
    big.save(os.path.join(out, "manager_256.png"))
    # each size reduced from the 1024 px drawing itself (sharper than Pillow's own reduction of the 256 px one)
    big.save(os.path.join(out, "manager.ico"), sizes=[(s, s) for s in sizes],
             append_images=[img.resize((s, s), Image.LANCZOS) for s in sizes if s != 256])
    print("manager.ico", sizes, "->", out)


if __name__ == "__main__":
    main()
