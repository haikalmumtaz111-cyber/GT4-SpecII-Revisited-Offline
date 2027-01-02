#!/usr/bin/env python3
"""Generate crisp HD Brand Central UI assets for GT4 D-Spec 7:
  - packaging/dspec_ui/brand_central_icons.png (1024x192 RGBA atlas, 4x supersampled)
    Row 0 (y=0..64):    16 circular country flags (64x64 each)
    Row 1 (y=64..128):  16 rectangular mini flags (56x38 centered in 64x64 each)
    Row 2 (y=128..192): UI icons (0=Helmet, 1=Cross, 2=Triangle, 3=Circle, 4=Square, 5=ChevronDown)
"""

import math
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter

CELL = 64
SS = 4  # 4x supersampling (256x256 -> 64x64)
S = CELL * SS

FLAGS = [
    "ALL", "USA", "JPN", "ITA", "GER", "GBR", "FRA", "AUS",
    "KOR", "SWE", "ESP", "NED", "BEL", "CHE", "AUT", "CAN",
]


def draw_star(draw: ImageDraw.ImageDraw, cx: float, cy: float, r_out: float, r_in: float, fill, points: int = 5):
    pts = []
    for i in range(points * 2):
        ang = -math.pi / 2 + i * math.pi / points
        r = r_out if i % 2 == 0 else r_in
        pts.append((cx + r * math.cos(ang), cy + r * math.sin(ang)))
    draw.polygon(pts, fill=fill)


def render_flag_canvas(code: str, w: int, h: int) -> Image.Image:
    im = Image.new("RGBA", (w, h), (20, 26, 36, 255))
    d = ImageDraw.Draw(im)

    if code == "ALL":
        # Clean slate-blue dark globe with crisp latitude/longitude arcs
        d.rectangle([0, 0, w, h], fill=(32, 42, 58, 255))
        cx, cy = w * 0.5, h * 0.5
        r = min(w, h) * 0.34
        lw = max(2, int(round(min(w, h) * 0.038)))
        col = (224, 232, 245, 255)
        d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=col, width=lw)
        d.ellipse([cx - r * 0.52, cy - r, cx + r * 0.52, cy + r], outline=col, width=lw)
        d.line([cx - r, cy, cx + r, cy], fill=col, width=lw)
        d.line([cx, cy - r, cx, cy + r], fill=col, width=lw)
        d.arc([cx - r * 0.92, cy - r * 0.95, cx + r * 0.92, cy - r * 0.15], 20, 160, fill=col, width=lw)
        d.arc([cx - r * 0.92, cy + r * 0.15, cx + r * 0.92, cy + r * 0.95], 200, 340, fill=col, width=lw)

    elif code == "USA":
        sh = h / 13.0
        for i in range(13):
            col = (186, 34, 48, 255) if i % 2 == 0 else (246, 247, 250, 255)
            d.rectangle([0, int(round(i * sh)), w, int(round((i + 1) * sh))], fill=col)
        cw, ch = int(round(w * 0.48)), int(round(sh * 7))
        d.rectangle([0, 0, cw, ch], fill=(24, 52, 114, 255))
        rows = 5
        for r_i in range(rows):
            cols = 4 if r_i % 2 == 0 else 3
            for c_i in range(cols):
                sx = cw * (c_i + (0.65 if r_i % 2 == 0 else 1.15)) / 4.3
                sy = ch * (r_i + 0.7) / 5.4
                sr = min(w, h) * 0.028
                draw_star(d, sx, sy, sr, sr * 0.45, (250, 251, 255, 255))

    elif code == "JPN":
        d.rectangle([0, 0, w, h], fill=(248, 249, 252, 255))
        cx, cy = w * 0.5, h * 0.5
        r = min(w, h) * 0.27
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(196, 18, 48, 255))

    elif code == "ITA":
        d.rectangle([0, 0, w // 3, h], fill=(0, 146, 70, 255))
        d.rectangle([w // 3, 0, (2 * w) // 3, h], fill=(247, 248, 250, 255))
        d.rectangle([(2 * w) // 3, 0, w, h], fill=(206, 43, 55, 255))

    elif code == "GER":
        d.rectangle([0, 0, w, h // 3], fill=(18, 20, 24, 255))
        d.rectangle([0, h // 3, w, (2 * h) // 3], fill=(214, 24, 32, 255))
        d.rectangle([0, (2 * h) // 3, w, h], fill=(246, 204, 26, 255))

    elif code == "GBR":
        d.rectangle([0, 0, w, h], fill=(12, 42, 118, 255))
        # White saltire
        bw_diag = int(round(min(w, h) * 0.20))
        br_diag = int(round(min(w, h) * 0.09))
        d.line([0, 0, w, h], fill=(248, 249, 252, 255), width=bw_diag)
        d.line([w, 0, 0, h], fill=(248, 249, 252, 255), width=bw_diag)
        # Red saltire
        d.line([0, 0, w, h], fill=(206, 24, 46, 255), width=br_diag)
        d.line([w, 0, 0, h], fill=(206, 24, 46, 255), width=br_diag)
        # White cross
        cw_bar = int(round(min(w, h) * 0.28))
        cr_bar = int(round(min(w, h) * 0.16))
        d.rectangle([w // 2 - cw_bar // 2, 0, w // 2 + cw_bar // 2, h], fill=(248, 249, 252, 255))
        d.rectangle([0, h // 2 - cw_bar // 2, w, h // 2 + cw_bar // 2], fill=(248, 249, 252, 255))
        # Red St George cross
        d.rectangle([w // 2 - cr_bar // 2, 0, w // 2 + cr_bar // 2, h], fill=(206, 24, 46, 255))
        d.rectangle([0, h // 2 - cr_bar // 2, w, h // 2 + cr_bar // 2], fill=(206, 24, 46, 255))

    elif code == "FRA":
        d.rectangle([0, 0, w // 3, h], fill=(14, 52, 152, 255))
        d.rectangle([w // 3, 0, (2 * w) // 3, h], fill=(248, 249, 252, 255))
        d.rectangle([(2 * w) // 3, 0, w, h], fill=(224, 42, 56, 255))

    elif code == "AUS":
        d.rectangle([0, 0, w, h], fill=(12, 36, 114, 255))
        # Mini Union Jack in canton
        uw, uh = int(w * 0.50), int(h * 0.50)
        uj = render_flag_canvas("GBR", uw, uh)
        im.paste(uj, (0, 0))
        # Commonwealth star & Southern Cross
        draw_star(d, w * 0.26, h * 0.74, min(w, h) * 0.085, min(w, h) * 0.038, (250, 251, 255, 255), 7)
        for sx, sy, sr in [(0.74, 0.26, 0.055), (0.64, 0.48, 0.052), (0.84, 0.44, 0.052), (0.74, 0.76, 0.058), (0.79, 0.59, 0.032)]:
            draw_star(d, w * sx, h * sy, min(w, h) * sr, min(w, h) * sr * 0.45, (250, 251, 255, 255), 5)

    elif code == "KOR":
        d.rectangle([0, 0, w, h], fill=(248, 249, 252, 255))
        cx, cy = w * 0.5, h * 0.5
        r = min(w, h) * 0.22
        d.pieslice([cx - r, cy - r, cx + r, cy + r], 180, 360, fill=(205, 36, 56, 255))
        d.pieslice([cx - r, cy - r, cx + r, cy + r], 0, 180, fill=(22, 68, 156, 255))
        hr = r * 0.5
        d.ellipse([cx - r, cy - hr, cx, cy + hr], fill=(205, 36, 56, 255))
        d.ellipse([cx, cy - hr, cx + r, cy + hr], fill=(22, 68, 156, 255))
        # Subtle corner trigrams
        bar_col = (24, 28, 36, 255)
        for dx, dy in [(-1, -1), (1, -1), (-1, 1), (1, 1)]:
            bx = cx + dx * r * 1.45
            by = cy + dy * r * 1.05
            ang = math.atan2(dy, dx)
            px, py = -math.sin(ang), math.cos(ang)
            nx, ny = math.cos(ang), math.sin(ang)
            bw = r * 0.52
            for k in (-1, 0, 1):
                ox, oy = bx + nx * k * r * 0.16, by + ny * k * r * 0.16
                d.line([ox - px * bw * 0.5, oy - py * bw * 0.5, ox + px * bw * 0.5, oy + py * bw * 0.5],
                       fill=bar_col, width=max(2, int(r * 0.10)))

    elif code == "SWE":
        d.rectangle([0, 0, w, h], fill=(16, 108, 174, 255))
        cw = int(round(min(w, h) * 0.19))
        cx = int(round(w * 0.37))
        d.rectangle([cx - cw // 2, 0, cx + cw // 2, h], fill=(250, 206, 24, 255))
        d.rectangle([0, h // 2 - cw // 2, w, h // 2 + cw // 2], fill=(250, 206, 24, 255))

    elif code == "ESP":
        d.rectangle([0, 0, w, h // 4], fill=(186, 24, 34, 255))
        d.rectangle([0, h // 4, w, (3 * h) // 4], fill=(244, 194, 24, 255))
        d.rectangle([0, (3 * h) // 4, w, h], fill=(186, 24, 34, 255))
        # Minimalist crest emblem
        rx, ry = w * 0.34, h * 0.50
        rw, rh = w * 0.08, h * 0.16
        d.rounded_rectangle([rx - rw, ry - rh, rx + rw, ry + rh], radius=rw * 0.4, fill=(176, 30, 38, 255), outline=(120, 84, 18, 255), width=max(1, int(w * 0.015)))

    elif code == "NED":
        d.rectangle([0, 0, w, h // 3], fill=(184, 30, 44, 255))
        d.rectangle([0, h // 3, w, (2 * h) // 3], fill=(248, 249, 252, 255))
        d.rectangle([0, (2 * h) // 3, w, h], fill=(28, 72, 146, 255))

    elif code == "BEL":
        d.rectangle([0, 0, w // 3, h], fill=(18, 20, 24, 255))
        d.rectangle([w // 3, 0, (2 * w) // 3, h], fill=(250, 214, 36, 255))
        d.rectangle([(2 * w) // 3, 0, w, h], fill=(224, 44, 54, 255))

    elif code == "CHE":
        d.rectangle([0, 0, w, h], fill=(214, 34, 34, 255))
        arm = int(round(min(w, h) * 0.27))
        thick = int(round(min(w, h) * 0.16))
        d.rectangle([w // 2 - thick // 2, h // 2 - arm, w // 2 + thick // 2, h // 2 + arm], fill=(250, 251, 255, 255))
        d.rectangle([w // 2 - arm, h // 2 - thick // 2, w // 2 + arm, h // 2 + thick // 2], fill=(250, 251, 255, 255))

    elif code == "AUT":
        d.rectangle([0, 0, w, h // 3], fill=(220, 38, 52, 255))
        d.rectangle([0, h // 3, w, (2 * h) // 3], fill=(248, 249, 252, 255))
        d.rectangle([0, (2 * h) // 3, w, h], fill=(220, 38, 52, 255))

    elif code == "CAN":
        d.rectangle([0, 0, w // 4, h], fill=(214, 28, 40, 255))
        d.rectangle([w // 4, 0, (3 * w) // 4, h], fill=(248, 249, 252, 255))
        d.rectangle([(3 * w) // 4, 0, w, h], fill=(214, 28, 40, 255))
        cx, cy = w * 0.5, h * 0.52
        r = min(w, h) * 0.20
        leaf = [
            (cx, cy - r * 1.05), (cx + r * 0.22, cy - r * 0.45), (cx + r * 0.72, cy - r * 0.58),
            (cx + r * 0.52, cy - r * 0.10), (cx + r * 0.85, cy + r * 0.12), (cx + r * 0.35, cy + r * 0.35),
            (cx + r * 0.10, cy + r * 0.30), (cx + r * 0.08, cy + r * 0.78), (cx - r * 0.08, cy + r * 0.78),
            (cx - r * 0.10, cy + r * 0.30), (cx - r * 0.35, cy + r * 0.35), (cx - r * 0.85, cy + r * 0.12),
            (cx - r * 0.52, cy - r * 0.10), (cx - r * 0.72, cy - r * 0.58), (cx - r * 0.22, cy - r * 0.45),
        ]
        d.polygon(leaf, fill=(214, 28, 40, 255))

    return im


def make_circular_flag(code: str) -> Image.Image:
    pad = 16
    dia = S - pad * 2
    # Render flag onto square canvas slightly wider for balanced proportions
    flag_src = render_flag_canvas(code, dia, dia)

    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    mask = Image.new("L", (dia, dia), 0)
    md = ImageDraw.Draw(mask)
    md.ellipse([0, 0, dia - 1, dia - 1], fill=255)

    # Subtle top-down sheen & bottom shade inside circular badge
    overlay = Image.new("RGBA", (dia, dia), (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    for y in range(dia):
        t = y / float(dia)
        if t < 0.42:
            a = int(34 * (1.0 - t / 0.42))
            od.line([0, y, dia, y], fill=(255, 255, 255, a))
        elif t > 0.70:
            a = int(42 * ((t - 0.70) / 0.30))
            od.line([0, y, dia, y], fill=(0, 0, 0, a))
    comp = Image.alpha_composite(flag_src, overlay)
    cell.paste(comp, (pad, pad), mask)

    # Crisp subtle glass rim around the circular flag
    cd = ImageDraw.Draw(cell)
    cd.ellipse([pad, pad, pad + dia - 1, pad + dia - 1], outline=(255, 255, 255, 72), width=4)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_rect_flag(code: str) -> Image.Image:
    rw, rh = 208, 140
    ox, oy = (S - rw) // 2, (S - rh) // 2
    flag_src = render_flag_canvas(code, rw, rh)
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    mask = Image.new("L", (rw, rh), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, rw - 1, rh - 1], radius=18, fill=255)
    cell.paste(flag_src, (ox, oy), mask)
    ImageDraw.Draw(cell).rounded_rectangle([ox, oy, ox + rw - 1, oy + rh - 1], radius=18, outline=(255, 255, 255, 68), width=4)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_helmet_icon() -> Image.Image:
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    # Circular avatar backing
    pad = 14
    d.ellipse([pad, pad, S - pad, S - pad], fill=(38, 46, 60, 230), outline=(255, 255, 255, 76), width=5)
    # Motorsport full-face racing helmet silhouette (facing slightly front-right like Foto 1)
    cx, cy = S * 0.5, S * 0.52
    # Outer white helmet shell
    d.ellipse([cx - 64, cy - 68, cx + 64, cy + 54], fill=(238, 242, 250, 255))
    # Chin guard / jaw base
    d.rounded_rectangle([cx - 56, cy + 8, cx + 56, cy + 62], radius=24, fill=(224, 230, 242, 255))
    # Dark smoked visor slit
    d.rounded_rectangle([cx - 46, cy - 26, cx + 52, cy + 16], radius=16, fill=(20, 26, 36, 255))
    # Subtle visor specular highlight
    d.rounded_rectangle([cx - 34, cy - 18, cx + 16, cy - 6], radius=5, fill=(132, 162, 204, 150))
    # Subtle mouth vent detail
    d.rounded_rectangle([cx - 18, cy + 32, cx + 22, cy + 44], radius=5, fill=(56, 66, 82, 220))
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_ps_button(kind: str) -> Image.Image:
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    pad = 22
    bg_map = {
        "cross": (78, 134, 245, 255),
        "triangle": (46, 198, 136, 255),
        "circle": (235, 88, 92, 255),
        "square": (218, 114, 198, 255),
    }
    bg = bg_map[kind]
    d.ellipse([pad, pad, S - pad, S - pad], fill=bg)
    # Subtle rim highlight
    d.ellipse([pad, pad, S - pad, S - pad], outline=(255, 255, 255, 85), width=5)

    cx, cy = S * 0.5, S * 0.5
    fg = (250, 252, 255, 255)
    lw = 16
    if kind == "cross":
        r = 46
        d.line([cx - r, cy - r, cx + r, cy + r], fill=fg, width=lw)
        d.line([cx + r, cy - r, cx - r, cy + r], fill=fg, width=lw)
        for px, py in [(cx - r, cy - r), (cx + r, cy + r), (cx + r, cy - r), (cx - r, cy + r)]:
            d.ellipse([px - lw * 0.45, py - lw * 0.45, px + lw * 0.45, py + lw * 0.45], fill=fg)
    elif kind == "triangle":
        r = 52
        pts = [
            (cx, cy - r * 0.96),
            (cx + r * 0.92, cy + r * 0.72),
            (cx - r * 0.92, cy + r * 0.72),
        ]
        for i in range(3):
            p0, p1 = pts[i], pts[(i + 1) % 3]
            d.line([p0[0], p0[1], p1[0], p1[1]], fill=fg, width=lw)
            d.ellipse([p0[0] - lw * 0.45, p0[1] - lw * 0.45, p0[0] + lw * 0.45, p0[1] + lw * 0.45], fill=fg)
    elif kind == "circle":
        r = 48
        d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=fg, width=lw)
    elif kind == "square":
        r = 44
        d.rounded_rectangle([cx - r, cy - r, cx + r, cy + r], radius=8, outline=fg, width=lw)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_chevron_down() -> Image.Image:
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    cx, cy = S * 0.5, S * 0.52
    r = 44
    lw = 16
    fg = (220, 228, 242, 230)
    d.line([cx - r, cy - r * 0.45, cx, cy + r * 0.55], fill=fg, width=lw)
    d.line([cx, cy + r * 0.55, cx + r, cy - r * 0.45], fill=fg, width=lw)
    for px, py in [(cx - r, cy - r * 0.45), (cx, cy + r * 0.55), (cx + r, cy - r * 0.45)]:
        d.ellipse([px - lw * 0.45, py - lw * 0.45, px + lw * 0.45, py + lw * 0.45], fill=fg)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def main():
    out_dir = Path(__file__).resolve().parent / "dspec_ui"
    out_dir.mkdir(parents=True, exist_ok=True)

    atlas = Image.new("RGBA", (CELL * 16, CELL * 3), (0, 0, 0, 0))
    for i, code in enumerate(FLAGS):
        atlas.paste(make_circular_flag(code), (i * CELL, 0))
        atlas.paste(make_rect_flag(code), (i * CELL, CELL))

    atlas.paste(make_helmet_icon(), (0 * CELL, 2 * CELL))
    atlas.paste(make_ps_button("cross"), (1 * CELL, 2 * CELL))
    atlas.paste(make_ps_button("triangle"), (2 * CELL, 2 * CELL))
    atlas.paste(make_ps_button("circle"), (3 * CELL, 2 * CELL))
    atlas.paste(make_ps_button("square"), (4 * CELL, 2 * CELL))
    atlas.paste(make_chevron_down(), (5 * CELL, 2 * CELL))

    out_path = out_dir / "brand_central_icons.png"
    atlas.save(out_path, format="PNG", optimize=True)
    print(f"Wrote {out_path} ({out_path.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
