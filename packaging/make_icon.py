#!/usr/bin/env python3
"""Makes the GT4 D-Spec 7 application icon from packaging/icon-source.png (official GT4 emblem) + Barlow typography.

Crops the official 3D GT4 emblem above the legacy 'R-SPEC' caption, typesets crisp tracked 'D-SPEC 7' underneath using
the bundled BarlowCondensed-SemiBold TrueType font on a deep obsidian squircle, and writes packaging/icon.png (512x512),
packaging/icon.ico (Windows) and Android launcher icons (android/app/src/main/res/mipmap-*/ic_launcher.png):

    python3 packaging/make_icon.py
"""
import os

from PIL import Image, ImageChops, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
FONT_PATH = os.path.join(REPO, "engine", "gt3r", "third_party", "fonts", "barlow", "BarlowCondensed-SemiBold.ttf")

S = 512                  # output icon size (4x supersampled internally at 2048x2048)
SS = 4                   # supersampling factor
INSET, RADIUS = 16, 104  # squircle geometry matching engine's rounded square


def gt4_emblem() -> Image.Image:
    """Extracts the official GT4 3D emblem (y < 368) without the legacy R-SPEC label below it."""
    img = Image.open(os.path.join(HERE, "icon-source.png")).convert("RGBA")
    img = Image.alpha_composite(Image.new("RGBA", img.size, (0, 0, 0, 255)), img).convert("RGB")
    img = img.crop((0, 0, img.width, 368))
    r, g, b = img.split()
    lit = ImageChops.lighter(ImageChops.lighter(r, g), b).point(lambda v: 255 if v > 22 else 0)
    bbox = lit.getbbox()
    cropped = img.crop(bbox)
    # Build smooth alpha from luminance on black so the emblem composites cleanly onto our obsidian gradient
    cr, cg, cb = cropped.split()
    lum = ImageChops.lighter(ImageChops.lighter(cr, cg), cb)
    alpha = lum.point(lambda v: 0 if v < 12 else (255 if v > 44 else int((v - 12) * 255 / 32)))
    rgba = cropped.convert("RGBA")
    rgba.putalpha(alpha)
    return rgba


def draw() -> Image.Image:
    H = S * SS
    # Deep obsidian vertical gradient background (#0D121C -> #05070B)
    bg = Image.new("RGBA", (H, H), (0, 0, 0, 0))
    bg_draw = ImageDraw.Draw(bg)
    for y in range(H):
        t = y / max(1, H - 1)
        r = int(13 * (1.0 - t) + 5 * t)
        g = int(18 * (1.0 - t) + 7 * t)
        b = int(28 * (1.0 - t) + 11 * t)
        bg_draw.line([(0, y), (H - 1, y)], fill=(r, g, b, 255))

    # Paste official GT4 emblem in upper-center
    emb = gt4_emblem()
    target_w = int(386 * SS)
    target_h = round(emb.height * target_w / emb.width)
    emb_hi = emb.resize((target_w, target_h), Image.LANCZOS)
    bg.alpha_composite(emb_hi, ((H - target_w) // 2, int(68 * SS)))

    # Crisp BarlowCondensed-SemiBold "D-SPEC 7" wordmark (GT Red 'D', pure white '-SPEC 7')
    font = ImageFont.truetype(FONT_PATH, int(74 * SS))
    label = "D-SPEC 7"
    tracking = 5.0 * SS
    advs = [font.getlength(ch) for ch in label]
    total_w = sum(advs) + tracking * (len(label) - 1)
    x = (H - total_w) * 0.5
    y = int(372 * SS)
    for idx, (ch, adv) in enumerate(zip(label, advs)):
        # Subtle shadow
        bg_draw.text((x, y + 2 * SS), ch, font=font, fill=(0, 0, 0, 190))
        color = (228, 38, 58, 255) if idx == 0 else (246, 248, 252, 255)
        bg_draw.text((x, y), ch, font=font, fill=color)
        x += adv + tracking

    # Rounded squircle mask + subtle specular inner border
    ins = INSET * SS
    rad = RADIUS * SS
    mask = Image.new("L", (H, H), 0)
    ImageDraw.Draw(mask).rounded_rectangle((ins, ins, H - ins - 1, H - ins - 1), radius=rad, fill=255)
    bg.putalpha(mask)

    rim = Image.new("RGBA", (H, H), (0, 0, 0, 0))
    ImageDraw.Draw(rim).rounded_rectangle(
        (ins + 2, ins + 2, H - ins - 3, H - ins - 3),
        radius=rad - 2,
        outline=(255, 255, 255, 38),
        width=max(2, SS),
    )
    out_hi = Image.alpha_composite(bg, rim)
    return out_hi.resize((S, S), Image.LANCZOS)


def main() -> None:
    icon = draw()
    icon.save(os.path.join(HERE, "icon.png"), optimize=True)
    icon.save(os.path.join(HERE, "icon.ico"), sizes=[(16, 16), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    res = os.path.join(REPO, "android", "app", "src", "main", "res")
    for name, px in {"mdpi": 48, "hdpi": 72, "xhdpi": 96, "xxhdpi": 144, "xxxhdpi": 192}.items():
        out = os.path.join(res, "mipmap-" + name)
        os.makedirs(out, exist_ok=True)
        icon.resize((px, px), Image.LANCZOS).save(os.path.join(out, "ic_launcher.png"), optimize=True)
    print(f"icons written ({os.path.getsize(os.path.join(HERE, 'icon.png')) // 1024} KB)")


if __name__ == "__main__":
    main()
