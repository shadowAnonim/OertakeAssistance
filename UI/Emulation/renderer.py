#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Отрисовка экрана page0 (480×272) по состоянию UiState (Pillow)."""
from __future__ import annotations

from pathlib import Path
from typing import Any

from PIL import Image, ImageDraw, ImageFont

from nextion_proto import DEFAULT_BACKGROUND, UiMapping, UiState

# Поля текста/чисел по контракту docs/firmware/s7-nextion-ui.md §5.6.
FIELDS: dict[str, dict[str, Any]] = {
    "t0": {"kind": "t", "id": 0, "x": 12, "y": 10, "w": 200, "h": 34,
           "size": 24, "color": (199, 214, 228)},
    "t1": {"kind": "t", "id": 1, "x": 12, "y": 50, "w": 210, "h": 26,
           "size": 16, "color": (199, 214, 228)},
    "t2": {"kind": "t", "id": 2, "x": 104, "y": 244, "w": 272, "h": 24,
           "size": 14, "color": (199, 214, 228)},
    "n0": {"kind": "n", "id": 0, "x": 12, "y": 244, "w": 84, "h": 24,
           "size": 18, "color": (60, 200, 245)},
    "n1": {"kind": "n", "id": 1, "x": 384, "y": 244, "w": 84, "h": 24,
           "size": 18, "color": (255, 179, 0)},
}


class UiRenderer:
    """Рендерер: фон -> стрелки (rec, затем fact) -> тексты и числа."""

    def __init__(self, mapping: UiMapping,
                 background_path: Path | str | None = None):
        self.mapping = mapping
        self.background_path = Path(background_path) if background_path else (
            mapping.ui_dir / DEFAULT_BACKGROUND.name)
        self._background = Image.open(self.background_path).convert("RGBA")
        self.size = self._background.size
        self._arrows: dict[tuple[str, int], Image.Image | None] = {}
        self._fonts: dict[int, ImageFont.ImageFont] = {}

    def _font(self, size: int) -> ImageFont.ImageFont:
        font = self._fonts.get(size)
        if font is not None:
            return font
        candidates = (
            Path(r"C:\Windows\Fonts") / "arial.ttf",
            Path(r"C:\Windows\Fonts") / "arialbd.ttf",
            Path("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"),
            Path("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"),
        )
        for path in candidates:
            if path.exists():
                try:
                    font = ImageFont.truetype(str(path), size)
                    break
                except OSError:
                    pass
        if font is None:
            font = ImageFont.load_default()
        self._fonts[size] = font
        return font

    def _arrow(self, kind: str, pic_id: int) -> Image.Image | None:
        key = (kind, pic_id)
        if key in self._arrows:
            return self._arrows[key]
        path = self.mapping.file_for_pic(pic_id, kind)
        image: Image.Image | None = None
        if path is not None and path.exists():
            try:
                image = Image.open(path).convert("RGBA")
                if image.size != self.size:
                    image = image.resize(self.size, Image.Resampling.NEAREST)
            except OSError:
                image = None
        self._arrows[key] = image
        return image

    def render(self, state: UiState) -> Image.Image:
        image = self._background.copy()

        # Порядок слоёв: фон страницы, рекомендация, факт, затем тексты/числа.
        for kind, comp in (("rec", 1), ("fact", 0)):
            if not state.is_visible("p", comp):
                continue
            arrow = self._arrow(kind, state.pics.get(comp, -1))
            if arrow is not None:
                image = Image.alpha_composite(image, arrow)

        for field in FIELDS.values():
            kind = field["kind"]
            idx = field["id"]
            if not state.is_visible(kind, idx):
                continue
            if kind == "t":
                text = state.texts.get(idx, "")
            else:
                text = str(state.numbers.get(idx, 0))
            if not text:
                continue
            layer = Image.new("RGBA", (field["w"], field["h"]), (0, 0, 0, 0))
            draw = ImageDraw.Draw(layer)
            color = state.color_rgb(kind, idx, field["color"])
            draw.text((0, 0), text, font=self._font(field["size"]),
                      fill=color + (255,), anchor="lt")
            image.alpha_composite(layer, (field["x"], field["y"]))

        return image.convert("RGB")


__all__ = ["FIELDS", "UiRenderer"]
