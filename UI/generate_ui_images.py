#!/usr/bin/env python3
"""Генератор картинок для экрана Nextion (этап S7).

Рисует фон со шкалой и кадры двух стрелок — «факт» (δ) и «рекомендация» (u) —
для диапазона ±50° с шагом 5° (21 кадр на стрелку). Формат команд и id
компонентов экрана - в UI/mapping.csv и прошивке.

Запуск (из корня репозитория):
    python UI/generate_ui_images.py
    python UI/generate_ui_images.py --width 320 --height 240 --out UI_320x240

Зависимость: Pillow (pip install pillow).
"""
from __future__ import annotations

import argparse
import csv
import io
import math
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

# --- Палитра ---------------------------------------------------------------
BG = (11, 17, 24)          # фон страницы
BAND = (34, 49, 63)        # полоса шкалы
BAND_EDGE = (51, 80, 106)  # контур шкалы / ступицы
TICK_MINOR = (93, 124, 151)
TICK_MAJOR = (169, 196, 219)
LABEL = (199, 214, 228)
HUB_FILL = (22, 34, 46)
FACT_COLOR = (60, 200, 245)   # стрелка «факт» — голубая
REC_COLOR = (255, 179, 0)     # стрелка «рекомендация» — янтарная

BACKGROUND_NAME = "background_{w}x{h}.png"
PREVIEW_NAME = "preview_{w}x{h}.png"
MAPPING_NAME = "mapping.csv"


class Layout:
    """Геометрия шкалы; все размеры привязаны к высоте 240 px."""

    def __init__(self, w: int, h: int, value_range: int):
        self.w, self.h = w, h
        self.value_range = value_range
        self.k = h / 240.0
        self.cx = w / 2.0
        self.cy = h - 44.0 * self.k
        self.r_ring_in = 100.0 * self.k
        self.r_ring_out = 112.0 * self.k
        self.r_label = 129.0 * self.k
        self.r_hub = 15.0 * self.k
        self.len_fact = 82.0 * self.k
        self.len_rec = 96.0 * self.k
        self.r0_fact = 20.0 * self.k
        self.r0_rec = 22.0 * self.k
        self.w_fact = 4.5 * self.k
        self.w_rec = 9.0 * self.k

    def alpha_deg(self, value: float) -> float:
        """Угол направления стрелки от вертикали (0 — вверх, + — вправо).

        Положительное значение — поворот влево (ISO 8855), поэтому +50°
        направлен влево (−90° в screen-координатах), −50° — вправо (+90°).
        """
        return -90.0 * value / self.value_range

    def point(self, value: float, radius: float, side: float = 0.0):
        """Точка в экранных координатах: радиус + боковое смещение."""
        a = math.radians(self.alpha_deg(value))
        dx, dy = math.sin(a), -math.cos(a)
        px, py = math.cos(a), math.sin(a)
        return (self.cx + radius * dx + side * px,
                self.cy + radius * dy + side * py)


def load_font(size: int):
    candidates = (
        Path(r"C:\Windows\Fonts") / "arialbd.ttf",
        Path(r"C:\Windows\Fonts") / "arial.ttf",
        Path("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"),
        Path("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"),
    )
    for path in candidates:
        if path.exists():
            try:
                return ImageFont.truetype(str(path), size)
            except OSError:
                pass
    return ImageFont.load_default()


def _sc(pt, s: float):
    return (pt[0] * s, pt[1] * s)


def make_background(lay: Layout, step: int, supersample: int = 2) -> Image.Image:
    """Фон 320×240: тёмная подложка, шкала-полукольцо, деления, подписи, ступица."""
    S = float(supersample)
    size = (int(round(lay.w * S)), int(round(lay.h * S)))
    img = Image.new("RGBA", size, BG + (255,))
    gauge = Image.new("RGBA", size, (0, 0, 0, 0))
    gd = ImageDraw.Draw(gauge)

    cx, cy = lay.cx * S, lay.cy * S
    r_out, r_in = lay.r_ring_out * S, lay.r_ring_in * S
    gd.ellipse([cx - r_out, cy - r_out, cx + r_out, cy + r_out], fill=BAND + (255,))
    gd.ellipse([cx - r_in, cy - r_in, cx + r_in, cy + r_in], fill=(0, 0, 0, 0))
    edge_w = max(1, int(round(1.4 * lay.k * S)))
    gd.ellipse([cx - r_out, cy - r_out, cx + r_out, cy + r_out],
               outline=BAND_EDGE + (255,), width=edge_w)
    gd.ellipse([cx - r_in, cy - r_in, cx + r_in, cy + r_in],
               outline=BAND_EDGE + (255,), width=edge_w)

    vr = lay.value_range
    for value in range(-vr, vr + 1, step):
        is_major = (value == 0) or (value % (vr // 2) == 0)
        width = max(1, int(round((2.2 if is_major else 1.1) * lay.k * S)))
        color = TICK_MAJOR if is_major else TICK_MINOR
        p1 = _sc(lay.point(value, lay.r_ring_in + 2.0 * lay.k), S)
        p2 = _sc(lay.point(value, lay.r_ring_out - 2.0 * lay.k), S)
        gd.line([p1, p2], fill=color + (255,), width=width)

    # Обрезаем нижнюю половину шкалы (оставляем верхнюю дугу).
    gd.rectangle([0, cy, size[0], size[1]], fill=(0, 0, 0, 0))
    img = Image.alpha_composite(img, gauge)

    d = ImageDraw.Draw(img)
    font = load_font(max(8, int(round(13 * lay.k * S))))
    label_step = vr // 2 if vr % 2 == 0 else vr
    for value in range(-vr, vr + 1, label_step):
        pos = _sc(lay.point(value, lay.r_label), S)
        text = "0" if value == 0 else (f"+{value}" if value > 0 else f"-{abs(value)}")
        d.text(pos, text, font=font, fill=LABEL + (255,), anchor="mm")

    hub = lay.r_hub * S
    d.ellipse([cx - hub, cy - hub, cx + hub, cy + hub],
              fill=HUB_FILL + (255,), outline=BAND_EDGE + (255,), width=edge_w)
    inner = 5.5 * lay.k * S
    d.ellipse([cx - inner, cy - inner, cx + inner, cy + inner], fill=BG + (255,))

    return img.resize((lay.w, lay.h), Image.LANCZOS).convert("RGB")


def make_arrow(lay: Layout, value: float, kind: str, supersample: int = 4) -> Image.Image:
    """Кадр стрелки (RGBA, прозрачный фон) для одного положения шкалы.

    kind = 'fact' — сплошная голубая стрелка (короче и тоньше);
    kind = 'rec'  — контурная янтарная стрелка (длиннее и шире): если обе
    стрелки совпали по углу, голубая остаётся видна внутри контура.
    """
    S = float(supersample)
    size = (int(round(lay.w * S)), int(round(lay.h * S)))
    canvas = Image.new("RGBA", size, (0, 0, 0, 0))
    d = ImageDraw.Draw(canvas)

    if kind == "fact":
        tip = _sc(lay.point(value, lay.len_fact), S)
        b1 = _sc(lay.point(value, lay.r0_fact, +lay.w_fact), S)
        b2 = _sc(lay.point(value, lay.r0_fact, -lay.w_fact), S)
        d.polygon([tip, b1, b2], fill=FACT_COLOR + (255,))
    else:
        tip = _sc(lay.point(value, lay.len_rec), S)
        b1 = _sc(lay.point(value, lay.r0_rec, +lay.w_rec), S)
        b2 = _sc(lay.point(value, lay.r0_rec, -lay.w_rec), S)
        width = max(1, int(round(2.8 * lay.k * S)))
        d.line([tip, b1, b2, tip], fill=REC_COLOR + (255,), width=width, joint="curve")

    return canvas.resize((lay.w, lay.h), Image.LANCZOS)


def frame_index(value: int, value_range: int, step: int) -> int:
    return int(round((value + value_range) / step))


def make_preview(lay: Layout, bg_path: Path, fact_path: Path, rec_path: Path) -> Image.Image:
    img = Image.open(bg_path).convert("RGBA")
    img = Image.alpha_composite(img, Image.open(rec_path).convert("RGBA"))
    img = Image.alpha_composite(img, Image.open(fact_path).convert("RGBA"))
    return img.convert("RGB")


def main() -> None:
    ap = argparse.ArgumentParser(description="Картинки UI Nextion (S7)")
    ap.add_argument("--width", type=int, default=480, help="ширина экрана, px (по умолчанию 480)")
    ap.add_argument("--height", type=int, default=272, help="высота экрана, px (по умолчанию 272)")
    ap.add_argument("--range", dest="value_range", type=int, default=50,
                    help="диапазон шкалы ±значение (по умолчанию 50)")
    ap.add_argument("--step", type=int, default=5, help="шаг шкалы, ° (по умолчанию 5)")
    ap.add_argument("--out", type=Path, default=Path(__file__).resolve().parent,
                    help="каталог вывода (по умолчанию рядом со скриптом)")
    args = ap.parse_args()

    if args.value_range % args.step != 0:
        ap.error("range должен делиться на step нацело")

    out: Path = args.out
    out.mkdir(parents=True, exist_ok=True)
    (out / "arrows_fact").mkdir(exist_ok=True)
    (out / "arrows_rec").mkdir(exist_ok=True)

    lay = Layout(args.width, args.height, args.value_range)
    bg_name = BACKGROUND_NAME.format(w=args.width, h=args.height)
    bg_path = out / bg_name
    make_background(lay, args.step).save(bg_path)

    count = args.value_range // args.step
    rows = []
    for idx in range(2 * count + 1):
        value = -args.value_range + idx * args.step
        name = f"arrow_{{kind}}_{idx:02d}.png"
        fact_path = out / "arrows_fact" / name.format(kind="fact")
        rec_path = out / "arrows_rec" / name.format(kind="rec")
        make_arrow(lay, value, "fact").save(fact_path)
        make_arrow(lay, value, "rec").save(rec_path)
        rows.append({
            "frame": idx,
            "angle_deg": value,
            "fact_file": f"arrows_fact/{fact_path.name}",
            "rec_file": f"arrows_rec/{rec_path.name}",
            # Подсказка: фон импортируется как image id 0, затем кадры по порядку.
            "suggested_fact_pic_id": 1 + idx,
            "suggested_rec_pic_id": 1 + (2 * count + 1) + idx,
        })

    buf = io.StringIO(newline="")
    writer = csv.DictWriter(buf, fieldnames=list(rows[0].keys()))
    writer.writeheader()
    writer.writerows(rows)
    mapping_text = buf.getvalue()
    mapping_path = out / MAPPING_NAME
    unchanged = False
    if mapping_path.exists():
        try:
            with open(mapping_path, newline="", encoding="utf-8") as fh:
                unchanged = (fh.read() == mapping_text)
        except OSError:
            unchanged = False
    if not unchanged:
        # Если mapping.csv открыт в другой программе, его содержимое совпадает —
        # не трогаем файл; иначе запись не удастся (PermissionError).
        with open(mapping_path, "w", newline="", encoding="utf-8") as fh:
            fh.write(mapping_text)

    # Превью: обе стрелки в разных положениях (шаг сетки соблюдён).
    fact_val = args.step * max(1, count // 5)      # +10° при 50/5
    rec_val = args.step * max(1, count * 3 // 5)   # +30° при 50/5
    fi = frame_index(fact_val, args.value_range, args.step)
    ri = frame_index(rec_val, args.value_range, args.step)
    preview = make_preview(
        lay,
        bg_path,
        out / "arrows_fact" / f"arrow_fact_{fi:02d}.png",
        out / "arrows_rec" / f"arrow_rec_{ri:02d}.png",
    )
    preview.save(out / PREVIEW_NAME.format(w=args.width, h=args.height))

    print(f"OK: {out}")
    print(f"  {bg_name}")
    print(f"  arrows_fact/  x{2 * count + 1}")
    print(f"  arrows_rec/   x{2 * count + 1}")
    print(f"  {MAPPING_NAME}")
    print(f"  {PREVIEW_NAME.format(w=args.width, h=args.height)}"
          f"  (факт {fact_val:+d}°, рекомендация {rec_val:+d}°)")


if __name__ == "__main__":
    main()
