#!/usr/bin/env python3
"""Generate crisp HD UI assets for GT4 D-Spec 7 (4x supersampled RGBA PNGs):
  - packaging/dspec_ui/brand_central_icons.png (1024x256 RGBA atlas, 16x4 cells of 64x64)
    Row 0 (y=0..64):    16 circular country flags
    Row 1 (y=64..128):  16 rectangular mini flags
    Row 2 (y=128..192): UI icons:
      0=Helmet, 1=Cross, 2=Triangle, 3=Circle, 4=Square, 5=ChevronDown,
      6=Transmission, 7=Steering, 8=Tire, 9=Laps, 10=AI Gear, 11=Play Triangle
    Row 3 (y=192..256): OptionRoot / System Pit Wall icons (pure white for runtime tinting):
      0=CheckeredFlag, 1=Replay, 2=Screen, 3=PictureQuality, 4=Sound, 5=Split2P,
      6=LanNet, 7=CourseFolder, 8=Camera, 9=Gamepad, 10=WrenchGear, 11=UnitsGauge,
      12=AutosaveDisk, 13=OpeningFilm, 14=LanguageGlobe, 15=InfoData
  - packaging/dspec_ui/gt4_dspec_badge.png (256x128 RGBA slanted GT4 D-SPEC 7 motorsport lockup)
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


def make_opt_transmission() -> Image.Image:
    """Pure-white H-pattern shifter icon (col 6, row 2) for tinting via SDL_SetTextureColorMod."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    lw = 16
    xs = [64, 128, 192]
    y_top, y_mid, y_bot = 68, 128, 188
    # Horizontal neutral rail
    d.line([xs[0], y_mid, xs[2], y_mid], fill=fg, width=lw)
    # 3 vertical gates (left/center go top..bot, right goes top..mid like 5-speed+R)
    for x in (xs[0], xs[1]):
        d.line([x, y_top, x, y_bot], fill=fg, width=lw)
    d.line([xs[2], y_top, xs[2], y_mid], fill=fg, width=lw)
    # Crisp circular shift nodes at gear tips
    nr = 15
    for x, y in [(xs[0], y_top), (xs[1], y_top), (xs[2], y_top), (xs[0], y_bot), (xs[1], y_bot)]:
        d.ellipse([x - nr, y - nr, x + nr, y + nr], fill=fg)
    # Rounded cap on neutral right junction
    d.ellipse([xs[2] - lw * 0.5, y_mid - lw * 0.5, xs[2] + lw * 0.5, y_mid + lw * 0.5], fill=fg)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_opt_steering() -> Image.Image:
    """Pure-white 3-spoke racing steering wheel icon (col 7, row 2)."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    cx, cy = S * 0.5, S * 0.5
    r = 86
    d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=fg, width=18)
    # Center hub ring
    hr = 24
    d.ellipse([cx - hr, cy - hr, cx + hr, cy + hr], fill=fg)
    d.ellipse([cx - 9, cy - 9, cx + 9, cy + 9], fill=(0, 0, 0, 0))
    # 3 spokes (left, right, bottom)
    d.line([cx - r + 10, cy - 6, cx - hr + 4, cy - 2], fill=fg, width=17)
    d.line([cx + hr - 4, cy - 2, cx + r - 10, cy - 6], fill=fg, width=17)
    d.line([cx, cy + hr - 4, cx, cy + r - 10], fill=fg, width=18)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_opt_tire() -> Image.Image:
    """Pure-white motorsport tire & alloy rim icon (col 8, row 2)."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    cx, cy = S * 0.5, S * 0.5
    # Thick outer tire sidewall
    r_out = 88
    d.ellipse([cx - r_out, cy - r_out, cx + r_out, cy + r_out], outline=fg, width=26)
    # Inner rim ring
    r_rim = 50
    d.ellipse([cx - r_rim, cy - r_rim, cx + r_rim, cy + r_rim], outline=fg, width=10)
    # 5 alloy spokes
    for i in range(5):
        a = -math.pi / 2 + i * (2 * math.pi / 5)
        x1 = cx + math.cos(a) * (r_rim - 3)
        y1 = cy + math.sin(a) * (r_rim - 3)
        d.line([cx, cy, x1, y1], fill=fg, width=11)
    # Center hub
    d.ellipse([cx - 14, cy - 14, cx + 14, cy + 14], fill=fg)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_opt_laps() -> Image.Image:
    """Pure-white lap/repeat loop arrows icon (col 9, row 2)."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    lw = 16
    x0, y0, x1, y1 = 54, 72, 202, 184
    r = 28
    # Top track segment going right -> arrow at right
    d.arc([x0, y0, x0 + r * 2, y0 + r * 2], 180, 270, fill=fg, width=lw)
    d.line([x0 + r - 2, y0 + lw * 0.5 - 1, x1 - 24, y0 + lw * 0.5 - 1], fill=fg, width=lw)
    d.line([x0 + lw * 0.5 - 1, y0 + r - 2, x0 + lw * 0.5 - 1, y0 + 54], fill=fg, width=lw)
    # Top-right arrowhead
    ax, ay = x1 - 6, y0 + lw * 0.5 - 1
    d.polygon([(ax, ay), (ax - 32, ay - 22), (ax - 32, ay + 22)], fill=fg)

    # Bottom track segment going left -> arrow at left
    d.arc([x1 - r * 2, y1 - r * 2, x1, y1], 0, 90, fill=fg, width=lw)
    d.line([x0 + 24, y1 - lw * 0.5 + 1, x1 - r + 2, y1 - lw * 0.5 + 1], fill=fg, width=lw)
    d.line([x1 - lw * 0.5 + 1, y1 - 54, x1 - lw * 0.5 + 1, y1 - r + 2], fill=fg, width=lw)
    # Bottom-left arrowhead
    bx, by = x0 + 6, y1 - lw * 0.5 + 1
    d.polygon([(bx, by), (bx + 32, by - 22), (bx + 32, by + 22)], fill=fg)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_opt_ai() -> Image.Image:
    """Pure-white precision 8-tooth gear / AI difficulty icon (col 10, row 2)."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    cx, cy = S * 0.5, S * 0.5
    r_base = 64
    r_tip = 88
    teeth = 8
    pts = []
    for i in range(teeth):
        a0 = i * (2 * math.pi / teeth)
        step = (2 * math.pi / teeth)
        for frac, rad in [(0.0, r_base), (0.14, r_base), (0.24, r_tip), (0.50, r_tip), (0.60, r_base)]:
            a = a0 + frac * step
            pts.append((cx + math.cos(a) * rad, cy + math.sin(a) * rad))
    d.polygon(pts, fill=fg)
    # Punch crisp inner hole
    d.ellipse([cx - 34, cy - 34, cx + 34, cy + 34], fill=(0, 0, 0, 0))
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_opt_play() -> Image.Image:
    """Pure-white crisp right-pointing play triangle (col 11, row 2) for START RACE CTA."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    pts = [(78, 56), (204, 128), (78, 200)]
    d.polygon(pts, fill=fg)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_gt4_dspec_badge(out_path: Path) -> None:
    """Render an authentic, razor-sharp 4x-supersampled GT4 D-SPEC 7 motorsport header lockup.
    Matches the bold slanted white GT + tall crimson 4 + crisp italic D-SPEC 7 below.
    """
    from PIL import ImageFont

    W, H = 1024, 512  # 4x supersampled -> 256x128 final RGBA
    shear = 0.24      # Forward italic racing slant

    def shear_pt(x: float, y: float, y_ref: float = 220.0):
        return (x + (y_ref - y) * shear, y)

    def shear_poly(pts):
        return [shear_pt(x, y) for x, y in pts]

    # --- Layer 1: Authentic curved-C motorsport "GT" (matching preview Foto 1) ---
    # Draw un-sheared high-res mask first, then apply smooth affine italic shear!
    def build_gt_mask() -> Image.Image:
        m = Image.new("L", (W, H), 0)
        md = ImageDraw.Draw(m)
        # Smooth rounded-capsule "G" outer shell: x=[76..384], y=[52..292]
        md.rounded_rectangle([76, 52, 384, 292], radius=108, fill=255)
        # Flatten right top of G so it merges cleanly into T's continuous top bar
        md.rectangle([200, 52, 624, 110], fill=255)
        # Cut smooth inner cavity of G
        md.rounded_rectangle([146, 110, 326, 234], radius=56, fill=0)
        # Open the right-side mouth of G above the horizontal crossbar
        md.rectangle([250, 110, 396, 154], fill=0)
        # Crisp horizontal tongue of G + right vertical stem of G
        md.rectangle([226, 154, 368, 206], fill=255)
        md.rectangle([302, 154, 372, 292], fill=255)
        # Trim lower-right corner of G slightly to keep curve clean
        md.rectangle([372, 110, 412, 292], fill=0)
        # Vertical stem of T (crisp wide stem under continuous top bar)
        md.rectangle([422, 106, 502, 292], fill=255)
        # Shear forward by `shear` around y=220
        # PIL affine inverse matrix maps output (x',y') -> input (x,y): x = x' - (y_ref - y') * shear
        return m.transform((W, H), Image.Transform.AFFINE,
                           (1.0, shear, -220.0 * shear, 0.0, 1.0, 0.0),
                           resample=Image.Resampling.BICUBIC)

    gt_mask = build_gt_mask()

    # --- Layer 2: Tall aggressive crimson-red "4" tucked closely next to T ---
    def draw_four(draw: ImageDraw.ImageDraw, col, ox=0.0, oy=0.0):
        def sp(pts):
            return [(x + ox, y + oy) for x, y in shear_poly(pts)]

        # Vertical stem (full height, tucked right next to T)
        draw.polygon(sp([
            (748, 52), (828, 52), (828, 444), (740, 444),
        ]), fill=col)
        # Horizontal crossbar
        draw.polygon(sp([
            (544, 258), (892, 258), (880, 322), (544, 322),
        ]), fill=col)
        # Diagonal arm connecting top of stem to left end of crossbar
        draw.polygon(sp([
            (748, 52), (816, 52), (642, 264), (544, 264),
        ]), fill=col)

    four_mask = Image.new("L", (W, H), 0)
    draw_four(ImageDraw.Draw(four_mask), 255)

    # Compose soft drop shadow
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    shad = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    shad.paste((0, 0, 0, 145), (6, 10), gt_mask)
    shad.paste((0, 0, 0, 155), (6, 10), four_mask)
    shad = shad.filter(ImageFilter.GaussianBlur(radius=9))
    im = Image.alpha_composite(im, shad)

    # Paste crisp white GT
    white_layer = Image.new("RGBA", (W, H), (248, 250, 255, 255))
    im.paste(white_layer, (0, 0), gt_mask)

    # Paste metallic crimson-red "4" with subtle vertical highlight gradient
    four_grad = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    fgd = ImageDraw.Draw(four_grad)
    for y in range(48, 450):
        t = (y - 48) / 402.0
        r_c = int(round(244 - 38 * t))
        g_c = int(round(40 - 18 * t))
        b_c = int(round(48 - 14 * t))
        fgd.line([0, y, W, y], fill=(r_c, g_c, b_c, 255))
    im.paste(four_grad, (0, 0), four_mask)

    # --- Layer 3: Crisp slanted italic "D-SPEC 7" tucked cleanly under GT ---
    font_candidates = [
        "/usr/share/fonts/truetype/liberation/LiberationSans-BoldItalic.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSansBoldOblique.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
    ]
    font_path = next((p for p in font_candidates if Path(p).exists()), None)
    sub_font = ImageFont.truetype(font_path, 108) if font_path else ImageFont.load_default()
    sub_text = "D-SPEC 7"

    sub_layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sub_d = ImageDraw.Draw(sub_layer)
    sub_d.text((66, 330), sub_text, font=sub_font, fill=(0, 0, 0, 150))
    sub_layer = sub_layer.filter(ImageFilter.GaussianBlur(radius=4))
    im = Image.alpha_composite(im, sub_layer)

    d = ImageDraw.Draw(im)
    d.text((62, 324), sub_text, font=sub_font, fill=(240, 244, 252, 252))

    # Crop tight around content with minimal balanced padding so aspect ratio fits header cleanly
    final = im.resize((256, 128), Image.Resampling.LANCZOS)
    final.save(out_path, format="PNG", optimize=True)
    print(f"Wrote {out_path} ({out_path.stat().st_size} bytes)")


def make_sys_flag() -> Image.Image:
    """Row 3 col 0: Motorsport waving checkered flag on pole (RACE / GENERAL)."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    # Pole on left
    d.rounded_rectangle([54, 46, 70, 214], radius=6, fill=fg)
    # Waving 4x3 checkered cloth
    cols, rows = 4, 3
    cw, ch = 33, 33
    x0, y0 = 72, 54
    for r in range(rows):
        for c in range(cols):
            wave_l = int(round(math.sin((c / 4.0) * math.pi * 1.35) * 9))
            wave_r = int(round(math.sin(((c + 1) / 4.0) * math.pi * 1.35) * 9))
            xa, xb = x0 + c * cw, x0 + (c + 1) * cw
            ya0, ya1 = y0 + r * ch + wave_l, y0 + (r + 1) * ch + wave_l
            yb0, yb1 = y0 + r * ch + wave_r, y0 + (r + 1) * ch + wave_r
            poly = [(xa, ya0), (xb, yb0), (xb, yb1), (xa, ya1)]
            if (r + c) % 2 == 0:
                d.polygon(poly, fill=fg)
            else:
                d.polygon(poly, outline=fg, width=5)
    # Crisp outer top/bottom/right borders
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_sys_replay() -> Image.Image:
    """Row 3 col 1: Media replay frame with play triangle."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    # Stacked cinema shadow frame on back-left
    d.rounded_rectangle([40, 68, 198, 206], radius=22, outline=fg, width=13)
    # Main front media frame
    d.rounded_rectangle([62, 48, 218, 186], radius=22, fill=(0, 0, 0, 0), outline=fg, width=15)
    # Clean filled play triangle centered inside front frame
    d.polygon([(122, 86), (176, 117), (122, 148)], fill=fg)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_sys_screen() -> Image.Image:
    """Row 3 col 2: Widescreen monitor display + stand."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    d.rounded_rectangle([38, 52, 218, 174], radius=18, outline=fg, width=16)
    d.rectangle([118, 172, 138, 204], fill=fg)
    d.rounded_rectangle([82, 196, 174, 212], radius=8, fill=fg)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_sys_picture() -> Image.Image:
    """Row 3 col 3: Half-shaded contrast sun with 8 crisp rays."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    cx, cy = S * 0.5, S * 0.5
    r = 46
    d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=fg, width=14)
    d.pieslice([cx - r + 4, cy - r + 4, cx + r - 4, cy + r - 4], 90, 270, fill=fg)
    for i in range(8):
        a = i * (math.pi / 4.0)
        x0, y0 = cx + math.cos(a) * 64, cy + math.sin(a) * 64
        x1, y1 = cx + math.cos(a) * 90, cy + math.sin(a) * 90
        d.line([x0, y0, x1, y1], fill=fg, width=14)
        d.ellipse([x0 - 6, y0 - 6, x0 + 6, y0 + 6], fill=fg)
        d.ellipse([x1 - 6, y1 - 6, x1 + 6, y1 + 6], fill=fg)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_sys_sound() -> Image.Image:
    """Row 3 col 4: Speaker cone with 2 crisp curved sound waves."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    # Speaker box + flared cone
    d.rounded_rectangle([42, 98, 86, 158], radius=10, fill=fg)
    d.polygon([(78, 98), (138, 54), (146, 54), (146, 202), (138, 202), (78, 158)], fill=fg)
    # 2 sound wave arcs
    d.arc([124, 84, 184, 172], -55, 55, fill=fg, width=15)
    d.arc([136, 58, 214, 198], -58, 58, fill=fg, width=15)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_sys_2p() -> Image.Image:
    """Row 3 col 5: Split-screen 2-Player battle icon."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    d.rounded_rectangle([38, 58, 218, 198], radius=18, outline=fg, width=15)
    d.rectangle([121, 58, 135, 198], fill=fg)
    # Player silhouettes in left & right panes
    for px in (82, 174):
        d.ellipse([px - 17, 94, px + 17, 128], fill=fg)
        d.pieslice([px - 28, 134, px + 28, 186], 180, 360, fill=fg)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_sys_lan() -> Image.Image:
    """Row 3 col 6: 3-node LAN network hierarchy icon."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    d.rounded_rectangle([94, 42, 162, 94], radius=12, outline=fg, width=13)
    d.rounded_rectangle([42, 158, 110, 210], radius=12, outline=fg, width=13)
    d.rounded_rectangle([146, 158, 214, 210], radius=12, outline=fg, width=13)
    d.line([128, 94, 128, 128], fill=fg, width=13)
    d.line([76, 128, 180, 128], fill=fg, width=13)
    d.line([76, 128, 76, 158], fill=fg, width=13)
    d.line([180, 128, 180, 158], fill=fg, width=13)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_sys_course() -> Image.Image:
    """Row 3 col 7: Course registration folder with circuit trace."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    # Folder outline with tab
    pts = [(42, 62), (108, 62), (126, 84), (214, 84), (214, 198), (42, 198)]
    d.polygon(pts, outline=fg, width=14)
    # Mini stylized circuit path inside folder
    d.rounded_rectangle([74, 116, 182, 168], radius=24, outline=fg, width=13)
    d.ellipse([104, 108, 122, 126], fill=fg)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_sys_camera() -> Image.Image:
    """Row 3 col 8: Photo Lab DSLR camera icon."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    # Body + top prism hump
    d.rounded_rectangle([38, 78, 218, 198], radius=22, fill=fg)
    d.polygon([(84, 78), (98, 52), (158, 52), (172, 78)], fill=fg)
    # Cutout lens ring
    cx, cy = 128, 140
    d.ellipse([cx - 42, cy - 42, cx + 42, cy + 42], fill=(0, 0, 0, 0))
    d.ellipse([cx - 24, cy - 24, cx + 24, cy + 24], fill=fg)
    # Small flash dot
    d.ellipse([180, 96, 196, 112], fill=(0, 0, 0, 0))
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_sys_gamepad() -> Image.Image:
    """Row 3 col 9: Sleek dual-grip PlayStation-style gamepad icon."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    # Main controller body + dual grips
    d.rounded_rectangle([54, 74, 202, 152], radius=34, fill=fg)
    d.ellipse([36, 94, 110, 196], fill=fg)
    d.ellipse([146, 94, 220, 196], fill=fg)
    # Bridge cutout at bottom center
    d.ellipse([96, 134, 160, 202], fill=(0, 0, 0, 0))
    # D-pad cutout on left
    d.rectangle([76, 98, 90, 134], fill=(0, 0, 0, 0))
    d.rectangle([65, 109, 101, 123], fill=(0, 0, 0, 0))
    # 4 face button dots on right
    for dx, dy in [(0, -14), (0, 14), (-14, 0), (14, 0)]:
        d.ellipse([172 + dx - 6, 116 + dy - 6, 172 + dx + 6, 116 + dy + 6], fill=(0, 0, 0, 0))
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_sys_misc() -> Image.Image:
    """Row 3 col 10: Gear + wrench icon (MISCELLANEOUS / SPEC II)."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    cx, cy = S * 0.5, S * 0.5
    # Outer 8-tooth gear ring
    r_base, r_tip, teeth = 66, 88, 8
    pts = []
    for i in range(teeth):
        a0 = i * (2 * math.pi / teeth)
        step = (2 * math.pi / teeth)
        for frac, rad in [(0.0, r_base), (0.15, r_base), (0.25, r_tip), (0.50, r_tip), (0.60, r_base)]:
            a = a0 + frac * step
            pts.append((cx + math.cos(a) * rad, cy + math.sin(a) * rad))
    d.polygon(pts, fill=fg)
    d.ellipse([cx - 46, cy - 46, cx + 46, cy + 46], fill=(0, 0, 0, 0))
    # Diagonal wrench bar across center
    d.line([cx - 26, cy - 26, cx + 28, cy + 28], fill=fg, width=18)
    d.ellipse([cx - 38, cy - 38, cx - 8, cy - 8], fill=fg)
    d.ellipse([cx - 34, cy - 34, cx - 18, cy - 18], fill=(0, 0, 0, 0))
    d.ellipse([cx + 18, cy + 18, cx + 38, cy + 38], fill=fg)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_sys_units() -> Image.Image:
    """Row 3 col 11: Speedometer gauge icon (UNITS / SPEED)."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    cx, cy = S * 0.5, S * 0.54
    r = 84
    d.arc([cx - r, cy - r, cx + r, cy + r], 150, 390, fill=fg, width=16)
    # Needle pointing upper-right
    d.line([cx, cy, cx + 52, cy - 44], fill=fg, width=15)
    d.ellipse([cx - 16, cy - 16, cx + 16, cy + 16], fill=fg)
    # Bottom horizon ticks
    for deg in (180, 225, 270, 315, 0):
        a = math.radians(deg)
        d.line([cx + math.cos(a) * 58, cy + math.sin(a) * 58, cx + math.cos(a) * 72, cy + math.sin(a) * 72], fill=fg, width=10)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_sys_save() -> Image.Image:
    """Row 3 col 12: Floppy / Autosave icon (AUTOSAVE / MEMORY)."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    pts = [(48, 48), (178, 48), (208, 78), (208, 208), (48, 208)]
    d.polygon(pts, fill=fg)
    # Top shutter cutout + slider notch
    d.rounded_rectangle([80, 48, 166, 104], radius=8, fill=(0, 0, 0, 0))
    d.rectangle([136, 58, 152, 92], fill=fg)
    # Bottom label cutout
    d.rounded_rectangle([76, 134, 180, 198], radius=10, fill=(0, 0, 0, 0))
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_sys_movie() -> Image.Image:
    """Row 3 col 13: Cinema filmstrip icon (OPENING MOVIE / DEMO)."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    d.rounded_rectangle([40, 56, 216, 200], radius=18, outline=fg, width=14)
    # Perforation strips left & right
    d.line([74, 56, 74, 200], fill=fg, width=10)
    d.line([182, 56, 182, 200], fill=fg, width=10)
    for y in (84, 128, 172):
        d.rectangle([50, y - 8, 64, y + 8], fill=fg)
        d.rectangle([192, y - 8, 206, y + 8], fill=fg)
    # Play triangle in center
    d.polygon([(110, 96), (158, 128), (110, 160)], fill=fg)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_sys_globe() -> Image.Image:
    """Row 3 col 14: Language / Region globe icon."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    cx, cy = S * 0.5, S * 0.5
    r = 82
    d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=fg, width=14)
    d.ellipse([cx - r * 0.48, cy - r, cx + r * 0.48, cy + r], outline=fg, width=12)
    d.line([cx - r, cy, cx + r, cy], fill=fg, width=12)
    d.line([cx - r * 0.85, cy - 38, cx + r * 0.85, cy - 38], fill=fg, width=10)
    d.line([cx - r * 0.85, cy + 38, cx + r * 0.85, cy + 38], fill=fg, width=10)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_sys_data() -> Image.Image:
    """Row 3 col 15: Data utility / Info badge icon."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    # Memory card / storage cylinder stack
    d.ellipse([54, 48, 202, 92], outline=fg, width=14)
    d.line([54, 70, 54, 184], fill=fg, width=14)
    d.line([202, 70, 202, 184], fill=fg, width=14)
    d.arc([54, 102, 202, 146], 0, 180, fill=fg, width=14)
    d.arc([54, 160, 202, 204], 0, 180, fill=fg, width=14)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_icon_layers() -> Image.Image:
    """Row 2 col 12: 3-tier stacked diamond layers icon (MODS pill, pure white for tinting)."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    cx = S * 0.5
    # Top filled diamond
    top_pts = [(cx, 44), (212, 92), (cx, 140), (44, 92)]
    d.polygon(top_pts, fill=fg)
    # Middle chevron layer
    lw = 16
    mid_pts = [(48, 134), (cx, 178), (208, 134)]
    d.line(mid_pts, fill=fg, width=lw, joint="curve")
    for px, py in mid_pts:
        d.ellipse([px - lw * 0.45, py - lw * 0.45, px + lw * 0.45, py + lw * 0.45], fill=fg)
    # Bottom chevron layer
    bot_pts = [(48, 174), (cx, 218), (208, 174)]
    d.line(bot_pts, fill=fg, width=lw, joint="curve")
    for px, py in bot_pts:
        d.ellipse([px - lw * 0.45, py - lw * 0.45, px + lw * 0.45, py + lw * 0.45], fill=fg)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_icon_inspector() -> Image.Image:
    """Row 2 col 13: Document/Inspector card icon (CONTEXT INSPECTOR, pure white for tinting)."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    d.rounded_rectangle([42, 48, 214, 208], radius=24, outline=fg, width=16)
    # 3 crisp content lines inside
    d.rounded_rectangle([76, 86, 180, 102], radius=8, fill=fg)
    d.rounded_rectangle([76, 120, 180, 136], radius=8, fill=fg)
    d.rounded_rectangle([76, 154, 142, 170], radius=8, fill=fg)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_chevron_lr(left: bool) -> Image.Image:
    """Row 2 col 14/15: Crisp sleek left/right chevron (< / >) matching Opsi 2."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    fg = (255, 255, 255, 255)
    cx, cy = S * 0.5, S * 0.5
    dx = 34 if left else -34
    dy = 64
    lw = 15
    p0 = (cx + dx, cy - dy)
    p1 = (cx - dx, cy)
    p2 = (cx + dx, cy + dy)
    d.line([p0, p1, p2], fill=fg, width=lw, joint="curve")
    for px, py in (p0, p1, p2):
        d.ellipse([px - lw * 0.45, py - lw * 0.45, px + lw * 0.45, py + lw * 0.45], fill=fg)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_ps_ring_button(kind: str) -> Image.Image:
    """Row 4 col 0..3: Outlined dark-glass PlayStation button icon (Opsi 2 Photo 3 footer style)."""
    cell = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(cell)
    pad = 24
    col_map = {
        "cross":    (118, 166, 250, 255),  # crisp sky blue
        "square":   (216, 126, 198, 255),  # crisp rose pink
        "triangle": (82, 206, 158, 255),   # crisp mint green
        "circle":   (236, 108, 112, 255),  # crisp coral red
    }
    ring_col = col_map[kind]
    ring_soft = (ring_col[0], ring_col[1], ring_col[2], 195)
    # Dark glass interior + crisp colored ring
    d.ellipse([pad, pad, S - pad, S - pad], fill=(16, 20, 28, 195))
    d.ellipse([pad, pad, S - pad, S - pad], outline=ring_soft, width=11)

    cx, cy = S * 0.5, S * 0.5
    lw = 14
    if kind == "cross":
        r = 40
        d.line([cx - r, cy - r, cx + r, cy + r], fill=ring_col, width=lw)
        d.line([cx + r, cy - r, cx - r, cy + r], fill=ring_col, width=lw)
        for px, py in [(cx - r, cy - r), (cx + r, cy + r), (cx + r, cy - r), (cx - r, cy + r)]:
            d.ellipse([px - lw * 0.45, py - lw * 0.45, px + lw * 0.45, py + lw * 0.45], fill=ring_col)
    elif kind == "square":
        r = 39
        d.rounded_rectangle([cx - r, cy - r, cx + r, cy + r], radius=8, outline=ring_col, width=lw)
    elif kind == "triangle":
        r = 46
        pts = [
            (cx, cy - r * 0.94),
            (cx + r * 0.90, cy + r * 0.70),
            (cx - r * 0.90, cy + r * 0.70),
        ]
        for i in range(3):
            p0, p1 = pts[i], pts[(i + 1) % 3]
            d.line([p0[0], p0[1], p1[0], p1[1]], fill=ring_col, width=lw)
            d.ellipse([p0[0] - lw * 0.45, p0[1] - lw * 0.45, p0[0] + lw * 0.45, p0[1] + lw * 0.45], fill=ring_col)
    elif kind == "circle":
        r = 42
        d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=ring_col, width=lw)
    return cell.resize((CELL, CELL), Image.Resampling.LANCZOS)


def make_gt4_dspec_settings_badge(out_path: Path) -> None:
    """Render horizontal 4x-supersampled GT4 D-SPEC 7 header lockup matching Opsi 2 Photo 2:
    Bold metallic italic 'GT4 D-SPEC' + tall aggressive crimson italic '7' + 3 red swooshes + 'SPEC II REVISITED'.
    """
    from PIL import ImageFont

    W, H = 1440, 320  # 4x supersampled -> 360x80 final RGBA
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))

    bold_candidates = [
        "/usr/share/fonts/truetype/liberation/LiberationSans-BoldItalic.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSansBoldOblique.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-BoldOblique.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
    ]
    reg_candidates = [
        "/usr/share/fonts/truetype/liberation/LiberationSans-Italic.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSansOblique.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Oblique.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    ]
    bold_path = next((p for p in bold_candidates if Path(p).exists()), None)
    reg_path = next((p for p in reg_candidates if Path(p).exists()), bold_path)

    main_font = ImageFont.truetype(bold_path, 158) if bold_path else ImageFont.load_default()
    seven_font = ImageFont.truetype(bold_path, 258) if bold_path else ImageFont.load_default()
    sub_font = ImageFont.truetype(bold_path, 66) if bold_path else ImageFont.load_default()

    # 1. Measure text masks for clean metallic gradients
    main_text = "GT4 D-SPEC"
    main_x, main_y = 36, 18
    m_mask = Image.new("L", (W, H), 0)
    ImageDraw.Draw(m_mask).text((main_x, main_y), main_text, font=main_font, fill=255)
    mb = m_mask.getbbox() or (main_x, main_y, 950, 180)

    # Tall crimson italic "7" closely tucked to the right of GT4 D-SPEC
    seven_x = mb[2] + 8
    seven_y = 4
    s_mask = Image.new("L", (W, H), 0)
    ImageDraw.Draw(s_mask).text((seven_x, seven_y), "7", font=seven_font, fill=255)
    sb = s_mask.getbbox() or (seven_x, seven_y, seven_x + 170, 275)

    # 2. Sleek 3-stripe red motorsport speed swooshes under "GT4" (exact Photo 2 flow)
    swoosh_mask = Image.new("L", (W, H), 0)
    sd = ImageDraw.Draw(swoosh_mask)
    # 3 flowing slanted crimson strokes with aerodynamic taper
    sd.polygon([(52, 222), (178, 196), (332, 200), (304, 216), (174, 214), (34, 238)], fill=255)
    sd.polygon([(46, 246), (188, 221), (314, 225), (284, 241), (180, 239), (30, 262)], fill=255)
    sd.polygon([(42, 270), (170, 248), (272, 251), (244, 266), (164, 264), (26, 285)], fill=255)

    # 3. Crisp bold-italic silver-white subtitle right of swooshes ("SPEC II REVISITED")
    sub_text = "SPEC II REVISITED"
    sub_x = 346
    sub_y = 200
    sub_mask = Image.new("L", (W, H), 0)
    ImageDraw.Draw(sub_mask).text((sub_x, sub_y), sub_text, font=sub_font, fill=255)

    # Soft dark drop shadow behind everything for contrast over frosted glass
    shad = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    shad.paste((0, 0, 0, 165), (6, 9), m_mask)
    shad.paste((0, 0, 0, 185), (7, 10), s_mask)
    shad.paste((0, 0, 0, 135), (4, 6), swoosh_mask)
    shad.paste((0, 0, 0, 145), (4, 6), sub_mask)
    shad = shad.filter(ImageFilter.GaussianBlur(radius=8))
    im = Image.alpha_composite(im, shad)

    # Metallic silver-white vertical gradient for GT4 D-SPEC
    silver_grad = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sgd = ImageDraw.Draw(silver_grad)
    y0, y1 = mb[1], max(mb[1] + 1, mb[3])
    for y in range(0, H):
        t = max(0.0, min(1.0, (y - y0) / float(y1 - y0)))
        c = int(round(252 - 54 * t))
        sgd.line([0, y, W, y], fill=(c, min(255, c + 2), min(255, c + 6), 255))
    im.paste(silver_grad, (0, 0), m_mask)

    # Metallic crimson red gradient covering both tall "7" and all 3 swooshes
    red_grad = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    rgd = ImageDraw.Draw(red_grad)
    ry0, ry1 = min(sb[1], 195), max(sb[3], 290)
    for y in range(0, H):
        t = max(0.0, min(1.0, (y - ry0) / float(max(1, ry1 - ry0))))
        rc = int(round(240 - 52 * t))
        gc = int(round(44 - 22 * t))
        bc = int(round(56 - 24 * t))
        rgd.line([0, y, W, y], fill=(rc, gc, bc, 255))
    im.paste(red_grad, (0, 0), s_mask)
    im.paste(red_grad, (0, 0), swoosh_mask)

    # Crisp cool-white subtitle
    sub_col = Image.new("RGBA", (W, H), (232, 238, 248, 242))
    im.paste(sub_col, (0, 0), sub_mask)

    # Tight horizontal crop with clean balanced margin -> 360x80 RGBA
    bb = im.getbbox()
    if bb:
        pad_x = 16
        crop_w = min(W, bb[2] + pad_x)
        cropped = im.crop((max(0, bb[0] - pad_x), 0, crop_w, H))
        target_w = max(240, int(round(cropped.width * (80.0 / float(H)))))
        final = cropped.resize((target_w, 80), Image.Resampling.LANCZOS)
    else:
        final = im.resize((360, 80), Image.Resampling.LANCZOS)
    final.save(out_path, format="PNG", optimize=True)
    print(f"Wrote {out_path} ({final.width}x{final.height}, {out_path.stat().st_size} bytes)")


def main():
    out_dir = Path(__file__).resolve().parent / "dspec_ui"
    out_dir.mkdir(parents=True, exist_ok=True)

    atlas = Image.new("RGBA", (CELL * 16, CELL * 5), (0, 0, 0, 0))
    for i, code in enumerate(FLAGS):
        atlas.paste(make_circular_flag(code), (i * CELL, 0))
        atlas.paste(make_rect_flag(code), (i * CELL, CELL))

    atlas.paste(make_helmet_icon(), (0 * CELL, 2 * CELL))
    atlas.paste(make_ps_button("cross"), (1 * CELL, 2 * CELL))
    atlas.paste(make_ps_button("triangle"), (2 * CELL, 2 * CELL))
    atlas.paste(make_ps_button("circle"), (3 * CELL, 2 * CELL))
    atlas.paste(make_ps_button("square"), (4 * CELL, 2 * CELL))
    atlas.paste(make_chevron_down(), (5 * CELL, 2 * CELL))
    atlas.paste(make_opt_transmission(), (6 * CELL, 2 * CELL))
    atlas.paste(make_opt_steering(), (7 * CELL, 2 * CELL))
    atlas.paste(make_opt_tire(), (8 * CELL, 2 * CELL))
    atlas.paste(make_opt_laps(), (9 * CELL, 2 * CELL))
    atlas.paste(make_opt_ai(), (10 * CELL, 2 * CELL))
    atlas.paste(make_opt_play(), (11 * CELL, 2 * CELL))
    atlas.paste(make_icon_layers(), (12 * CELL, 2 * CELL))
    atlas.paste(make_icon_inspector(), (13 * CELL, 2 * CELL))
    atlas.paste(make_chevron_lr(True), (14 * CELL, 2 * CELL))
    atlas.paste(make_chevron_lr(False), (15 * CELL, 2 * CELL))

    # Row 3: 4x supersampled pure-white system/option icons
    row3 = [
        make_sys_flag(), make_sys_replay(), make_sys_screen(), make_sys_picture(),
        make_sys_sound(), make_sys_2p(), make_sys_lan(), make_sys_course(),
        make_sys_camera(), make_sys_gamepad(), make_sys_misc(), make_sys_units(),
        make_sys_save(), make_sys_movie(), make_sys_globe(), make_sys_data(),
    ]
    for c, icon in enumerate(row3):
        atlas.paste(icon, (c * CELL, 3 * CELL))

    # Row 4: Outlined dark-glass PlayStation button rings (Opsi 2 footer dock)
    atlas.paste(make_ps_ring_button("cross"), (0 * CELL, 4 * CELL))
    atlas.paste(make_ps_ring_button("square"), (1 * CELL, 4 * CELL))
    atlas.paste(make_ps_ring_button("triangle"), (2 * CELL, 4 * CELL))
    atlas.paste(make_ps_ring_button("circle"), (3 * CELL, 4 * CELL))

    out_path = out_dir / "brand_central_icons.png"
    atlas.save(out_path, format="PNG", optimize=True)
    print(f"Wrote {out_path} ({atlas.width}x{atlas.height}, {out_path.stat().st_size} bytes)")

    make_gt4_dspec_badge(out_dir / "gt4_dspec_badge.png")
    make_gt4_dspec_settings_badge(out_dir / "gt4_dspec_settings_badge.png")


if __name__ == "__main__":
    main()


