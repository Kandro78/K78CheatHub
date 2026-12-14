# K78 app icon: PixelLab emblem art + "K78" set in Manrope ExtraBold.
# usage: python make_icon.py sheet|ico <art.png> <out.png|out.ico> [light|red] [text width 0..1] [small art.png]
# app.ico: python make_icon.py ico emblem.png ..\..\src\TrainerApp\app.ico light 0.42 emblem-small.png
import sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter

FONT = r"G:\Modding stuff\Trainer App\src\TrainerApp\Fonts\Manrope-ExtraBold.ttf"
LIGHT, RED, BG = (244, 244, 245), (239, 35, 60), (5, 5, 6)
ICO_SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]
GROW = {32: 1.43, 40: 1.33, 48: 1.24, 64: 1.14}  # wider text on the smaller frames, or K78 blurs


def text_layer(size, text, style, width=0.70):
    """Text with a red glow on a transparent canvas, centered, filling ~ width."""
    S = size * 4  # supersample
    img = Image.new("RGBA", (S, S))
    target_w = S * (width if len(text) > 1 else width * 0.75)
    fs = 10
    font = ImageFont.truetype(FONT, fs)
    while font.getlength(text) < target_w:
        fs += 4
        font = ImageFont.truetype(FONT, fs)
    l, t, r, b = font.getbbox(text)
    x, y = (S - (r - l)) / 2 - l, (S - (b - t)) / 2 - t
    fill, edge = (LIGHT, RED) if style == "light" else (RED, LIGHT)
    mask = Image.new("L", (S, S))
    ImageDraw.Draw(mask).text((x, y), text, font=font, fill=255)
    glow = mask.filter(ImageFilter.GaussianBlur(S * 0.035))
    out = Image.new("RGBA", (S, S), RED + (0,))
    out.putalpha(glow.point(lambda v: min(255, v * 2)))
    # thin edge: dilated mask in the edge colour, then the fill on top
    edge_mask = mask.filter(ImageFilter.MaxFilter(max(3, (S // 90) | 1)))
    out.alpha_composite(Image.composite(Image.new("RGBA", (S, S), edge + (255,)), Image.new("RGBA", (S, S)), edge_mask))
    out.alpha_composite(Image.composite(Image.new("RGBA", (S, S), fill + (255,)), Image.new("RGBA", (S, S)), mask))
    return out.resize((size, size), Image.LANCZOS)


def icon(art, size, style, width=0.70, dy=0.0):
    a = art.resize((size, size), Image.NEAREST if size >= art.width else Image.LANCZOS).convert("RGBA")
    # small sizes: just "K" plus a red dot, the full text blurs below 24 px
    text = "K78" if size >= 24 else "K"
    t = Image.new("RGBA", a.size)
    t.paste(text_layer(size, text, style, width), (0, round(dy * size)))
    a.alpha_composite(t)
    if size < 24:
        d = ImageDraw.Draw(a)
        r = max(1.5, size * 0.09)
        cx, cy = size * 0.80, size * 0.78
        d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=RED + (255,))
    return a


def frame(art, small, size, style, width):
    """Below 32 px the tentacles turn to noise: those frames use the plain sigil."""
    if size < 32:
        return icon(small, size, style, width)
    return icon(art, size, style, width * GROW.get(size, 1), -0.02)


def square(path):
    """Crop to the drawn emblem and centre it on a square with a small margin."""
    art = Image.open(path).convert("RGBA")
    art = art.crop(art.getchannel("A").point(lambda v: 255 if v > 40 else 0).getbbox())
    side = int(max(art.size) * 1.04)
    sq = Image.new("RGBA", (side, side))
    sq.paste(art, ((side - art.width) // 2, (side - art.height) // 2))
    return sq


def sheet(art, small, style, width):
    sizes = [256, 64, 48, 32, 24, 16]
    pad, W = 16, sum(sizes) + 16 * (len(sizes) + 1)
    H = 256 + 2 * pad
    out = Image.new("RGB", (W, H * 2 + 128 + 2 * pad), (40, 40, 44))
    for row, bg in enumerate([BG, (243, 243, 243)]):
        y0 = row * (H + pad)
        out.paste(bg, (0, y0, W, y0 + H))
        x = pad
        for s in sizes:
            out.paste(frame(art, small, s, style, width), (x, y0 + pad + (256 - s) // 2), frame(art, small, s, style, width))
            x += s + pad
    # 1:1 small sizes again, enlarged 4x nearest so the pixels can be judged on a phone
    x = pad
    for s in [32, 24, 16]:
        z = frame(art, small, s, style, width).resize((s * 4, s * 4), Image.NEAREST)
        bgz = Image.new("RGB", z.size, BG)
        bgz.paste(z, (0, 0), z)
        out.paste(bgz, (x, H * 2 + pad))
        x += s * 4 + pad
    return out


def write_ico(path, imgs):
    """32-bit BMP frames below 256 px, PNG for 256 (Pillow would write PNG for all)."""
    import io, struct
    blobs = []
    for im in imgs:
        s = im.width
        if s >= 256:
            b = io.BytesIO(); im.save(b, "PNG"); blobs.append(b.getvalue()); continue
        bgra = im.convert("RGBA").transpose(Image.FLIP_TOP_BOTTOM).tobytes("raw", "BGRA")
        mask_row = ((s + 31) // 32) * 4
        blobs.append(struct.pack("<IiiHHIIiiII", 40, s, s * 2, 1, 32, 0, len(bgra), 0, 0, 0, 0)
                     + bgra + b"\0" * (mask_row * s))
    off = 6 + 16 * len(imgs)
    out = struct.pack("<HHH", 0, 1, len(imgs))
    for im, b in zip(imgs, blobs):
        s = im.width % 256
        out += struct.pack("<BBBBHHII", s, s, 0, 0, 1, 32, len(b), off)
        off += len(b)
    with open(path, "wb") as f:
        f.write(out + b"".join(blobs))


if __name__ == "__main__":
    mode, src, dst = sys.argv[1:4]
    style = sys.argv[4] if len(sys.argv) > 4 else "light"
    width = float(sys.argv[5]) if len(sys.argv) > 5 else 0.70
    art = square(src)
    small = square(sys.argv[6]) if len(sys.argv) > 6 else art
    if mode == "sheet":
        sheet(art, small, style, width).save(dst)
    else:
        write_ico(dst, [frame(art, small, s, style, width) for s in ICO_SIZES])
