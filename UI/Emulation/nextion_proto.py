#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Протокол Nextion и преобразование данных сценария в команды UI (S7).

Модуль используется эмулятором UI/Emulation/emulator.py:
  * загрузка UI/mapping.csv (id картинок <-> кадр/угол);
  * формирование команд Nextion по контракту docs/firmware/s7-nextion-ui.md;
  * разбор потока команд (терминатор FF FF FF) в состояние экрана;
  * чтение данных из лога Renode (строки A ...) и CSV сценария SimInTech.
"""
from __future__ import annotations

import csv
import math
import re
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable, Iterator

UI_DIR = Path(__file__).resolve().parent.parent
DEFAULT_MAPPING = UI_DIR / "mapping.csv"
DEFAULT_BACKGROUND = UI_DIR / "background_480x272.png"
TERMINATOR = b"\xff\xff\xff"

STATE_TEXT = {
    "ru": {
        "INIT": "ОЖИДАНИЕ",
        "MONITOR": "ОЖИДАНИЕ",
        "TRACK": "СОПРОВОЖДЕНИЕ",
        "SETTLE": "ЗАТУХАНИЕ",
        "FAULT": "ОТКАЗ",
    },
    "en": {
        "INIT": "WAIT",
        "MONITOR": "WAIT",
        "TRACK": "TRACK",
        "SETTLE": "SETTLE",
        "FAULT": "FAULT",
    },
}

LEVEL_TEXT = {
    "ru": {"NONE": "НОРМА", "WARN": "ВНИМАНИЕ", "DANGER": "ОПАСНОСТЬ"},
    "en": {"NONE": "NORM", "WARN": "WARN", "DANGER": "DANGER"},
}

FAULT_TEXT_RU = "НЕТ ДАННЫХ"

DEFAULT_TEXT_RGB = (199, 214, 228)
RGB565_RED = 0xF800      # #FF0000
RGB565_YELLOW = 0xFFE0   # #FFFF00


def rgb888_to_rgb565(rgb: tuple[int, int, int]) -> int:
    r, g, b = rgb
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def rgb565_to_rgb888(value: int) -> tuple[int, int, int]:
    r = (value >> 11) & 0x1F
    g = (value >> 5) & 0x3F
    b = value & 0x1F
    return (r * 255 // 31, g * 255 // 63, b * 255 // 31)


LEVEL_PCO_565 = {
    "NONE": rgb888_to_rgb565(DEFAULT_TEXT_RGB),
    "WARN": RGB565_YELLOW,
    "DANGER": RGB565_RED,
}


def round_half_away(value: float) -> int:
    """Округление к ближайшему, половины — от нуля (как C round/lround)."""
    if value >= 0.0:
        return int(math.floor(value + 0.5))
    return int(math.ceil(value - 0.5))


def clamp(value: float, low: float, high: float) -> float:
    return low if value < low else high if value > high else value


def sanitize_text(text: str) -> str:
    """Убрать символы, запрещённые контрактом внутри строки .txt."""
    return text.replace('"', "").replace("\r", " ").replace("\n", " ")


def encode_command(command: str) -> bytes:
    return command.encode("utf-8") + TERMINATOR


@dataclass(frozen=True)
class FrameRow:
    frame: int
    angle_deg: int
    fact_file: str
    rec_file: str
    fact_id: int
    rec_id: int


class UiMapping:
    """Таблица UI/mapping.csv: кадры, файлы и предлагаемые id картинок."""

    def __init__(self, mapping_path: Path | str = DEFAULT_MAPPING):
        self.path = Path(mapping_path)
        self.ui_dir = self.path.parent
        rows: list[FrameRow] = []
        with open(self.path, newline="", encoding="utf-8-sig") as fh:
            for row in csv.DictReader(fh):
                rows.append(FrameRow(
                    frame=int(row["frame"]),
                    angle_deg=int(row["angle_deg"]),
                    fact_file=row["fact_file"],
                    rec_file=row["rec_file"],
                    fact_id=int(row["suggested_fact_pic_id"]),
                    rec_id=int(row["suggested_rec_pic_id"]),
                ))
        if not rows:
            raise ValueError(f"пустой mapping: {self.path}")
        self.rows = sorted(rows, key=lambda r: r.frame)
        self.by_angle = sorted(rows, key=lambda r: r.angle_deg)
        self.by_fact_id = {r.fact_id: r for r in rows}
        self.by_rec_id = {r.rec_id: r for r in rows}
        self.angle_min = self.by_angle[0].angle_deg
        self.angle_max = self.by_angle[-1].angle_deg
        self.step = (self.by_angle[1].angle_deg - self.by_angle[0].angle_deg) if len(self.by_angle) >= 2 else 5
        self.value_range = max(abs(self.angle_min), abs(self.angle_max))

    def frame_for_angle(self, angle_deg: float, kind: str) -> FrameRow:
        if kind not in ("fact", "rec"):
            raise ValueError(f"неизвестный вид стрелки: {kind}")
        angle = clamp(angle_deg, self.angle_min, self.angle_max)
        idx = round_half_away((angle - self.angle_min) / self.step)
        idx = max(0, min(len(self.by_angle) - 1, idx))
        return self.by_angle[idx]

    def pic_id_for_angle(self, angle_deg: float, kind: str) -> int:
        row = self.frame_for_angle(angle_deg, kind)
        return row.fact_id if kind == "fact" else row.rec_id

    def file_for_pic(self, pic_id: int, kind: str) -> Path | None:
        table = self.by_fact_id if kind == "fact" else self.by_rec_id
        row = table.get(pic_id)
        if row is None:
            return None
        rel = row.fact_file if kind == "fact" else row.rec_file
        return self.ui_dir / rel


@dataclass(frozen=True)
class Sample:
    """Один отсчёт данных для экрана (10 Гц после decimate_samples)."""

    t_ms: int
    delta_deg: float
    u_deg: float
    state: str
    level: str
    fault_text: str | None = None


class ScenarioEncoder:
    """Преобразование Sample -> команды Nextion (только изменившиеся поля)."""

    def __init__(self, mapping: UiMapping, lang: str = "ru",
                 fault_text: str = "НЕТ ДАННЫХ"):
        if lang not in STATE_TEXT:
            raise ValueError(f"язык: ru или en, получено {lang!r}")
        self.mapping = mapping
        self.lang = lang
        self.fault_text = fault_text
        self.value_range = mapping.value_range
        self._sent: dict[str, object] = {}
        self._first = True

    def commands_for(self, sample: Sample) -> list[str]:
        cmds: list[str] = []
        first = self._first
        self._first = False

        def emit(key: str, value: object, cmd: str) -> None:
            if first or self._sent.get(key) != value:
                self._sent[key] = value
                cmds.append(cmd)

        state = sample.state.strip().upper() or "MONITOR"
        level = sample.level.strip().upper() or "NONE"
        if level not in LEVEL_TEXT[self.lang]:
            level = "NONE"
        valid = (state == "TRACK")

        t0 = LEVEL_TEXT[self.lang].get(level, LEVEL_TEXT[self.lang]["NONE"])
        t1 = STATE_TEXT[self.lang].get(state, STATE_TEXT[self.lang]["MONITOR"])
        if state == "FAULT":
            t2 = sample.fault_text if sample.fault_text is not None else self.fault_text
        else:
            t2 = ""

        emit("t0", t0, f't0.txt="{sanitize_text(t0)}"')
        pco = LEVEL_PCO_565.get(level, LEVEL_PCO_565["NONE"])
        emit("t0_pco", pco, f"t0.pco={pco}")
        emit("t1", t1, f't1.txt="{sanitize_text(t1)}"')
        emit("t2", t2, f't2.txt="{sanitize_text(t2)}"')

        n0 = int(clamp(round_half_away(sample.delta_deg),
                       -self.value_range, self.value_range))
        emit("n0", n0, f"n0.val={n0}")
        p0 = self.mapping.pic_id_for_angle(sample.delta_deg, "fact")
        emit("p0", p0, f"p0.pic={p0}")

        if valid:
            n1 = int(clamp(round_half_away(sample.u_deg),
                           -self.value_range, self.value_range))
            p1 = self.mapping.pic_id_for_angle(sample.u_deg, "rec")
            emit("p1", p1, f"p1.pic={p1}")
            emit("n1", n1, f"n1.val={n1}")
            emit("vis_p1", True, "vis p1,1")
        else:
            emit("vis_p1", False, "vis p1,0")

        return cmds


class UiState:
    """Состояние компонентов page0, изменяемое командами Nextion."""

    def __init__(self, mapping: UiMapping, lang: str = "ru",
                 rec_initial_visible: bool = False):
        if lang not in STATE_TEXT:
            raise ValueError(f"язык: ru или en, получено {lang!r}")
        self.mapping = mapping
        self.lang = lang
        self.texts: dict[int, str] = {
            0: LEVEL_TEXT[lang]["NONE"],
            1: STATE_TEXT[lang]["MONITOR"],
            2: "",
        }
        self.numbers: dict[int, int] = {0: 0, 1: 0}
        self.pics: dict[int, int] = {
            0: mapping.pic_id_for_angle(0.0, "fact"),
            1: mapping.pic_id_for_angle(0.0, "rec"),
        }
        self.visible: dict[tuple[str, int], bool] = {
            ("t", 0): True, ("t", 1): True, ("t", 2): True,
            ("n", 0): True, ("n", 1): True,
            ("p", 0): True, ("p", 1): rec_initial_visible,
        }
        self.pco: dict[tuple[str, int], int] = {}

    def is_visible(self, kind: str, idx: int) -> bool:
        return self.visible.get((kind, idx), False)

    def color_rgb(self, kind: str, idx: int,
                  default_rgb: tuple[int, int, int]) -> tuple[int, int, int]:
        value = self.pco.get((kind, idx))
        if value is None:
            return tuple(default_rgb)
        return rgb565_to_rgb888(value)

    def apply_command(self, command: str) -> bool:
        """Применить одну команду Nextion (без терминатора). True — применена."""
        cmd = command.rstrip("\r\n")
        if not cmd:
            return False

        m = re.fullmatch(r't(\d+)\.txt="(.*)"', cmd)
        if m:
            idx = int(m.group(1))
            if idx not in self.texts:
                return False
            self.texts[idx] = m.group(2)
            return True

        m = re.fullmatch(r'n(\d+)\.val=([+-]?\d+)', cmd)
        if m:
            idx = int(m.group(1))
            if idx not in self.numbers:
                return False
            self.numbers[idx] = int(m.group(2))
            return True

        m = re.fullmatch(r'p(\d+)\.pic=(\d+)', cmd)
        if m:
            idx = int(m.group(1))
            if idx not in self.pics:
                return False
            self.pics[idx] = int(m.group(2))
            return True

        m = re.fullmatch(r'([tn])(\d+)\.pco=(\d+)', cmd)
        if m:
            kind, idx, value = m.group(1), int(m.group(2)), int(m.group(3))
            table = self.texts if kind == "t" else self.numbers
            if idx not in table:
                return False
            self.pco[(kind, idx)] = value
            return True

        m = re.fullmatch(r'vis\s+([tnp])(\d+),([01])', cmd)
        if m:
            kind, idx = m.group(1), int(m.group(2))
            if (kind, idx) not in self.visible:
                return False
            self.visible[(kind, idx)] = (m.group(3) == "1")
            return True

        return False


class CommandFramer:
    """Сборка команд из байтового потока Nextion по терминатору FF FF FF."""

    def __init__(self) -> None:
        self._buf = bytearray()

    def feed(self, data: bytes) -> list[str]:
        self._buf.extend(data)
        out: list[str] = []
        while True:
            idx = self._buf.find(TERMINATOR)
            if idx < 0:
                break
            raw = bytes(self._buf[:idx])
            del self._buf[:idx + len(TERMINATOR)]
            if raw:
                out.append(raw.decode("utf-8", errors="replace"))
        return out


def parse_renode_log_line(line: str) -> Sample | None:
    """Строка USART1 Renode: 'A t=... d=... ... u=... st=... lv=...'."""
    text = line.strip()
    if not text.startswith("A "):
        return None
    fields: dict[str, str] = {}
    for token in text[2:].split():
        if "=" in token:
            key, value = token.split("=", 1)
            fields[key] = value
    try:
        sample = Sample(
            t_ms=int(float(fields["t"])),
            delta_deg=float(fields["d"]),
            u_deg=float(fields["u"]),
            state=fields["st"].upper(),
            level=fields["lv"].upper(),
        )
    except (KeyError, ValueError):
        return None
    if not (math.isfinite(sample.delta_deg) and math.isfinite(sample.u_deg)):
        return None
    return sample


def iter_renode_log(lines: Iterable[str]) -> Iterator[Sample]:
    for line in lines:
        sample = parse_renode_log_line(line)
        if sample is not None:
            yield sample


def iter_renode_log_file(path: Path | str) -> Iterator[Sample]:
    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        yield from iter_renode_log(fh)


def iter_scenario_csv(path: Path | str) -> Iterator[Sample]:
    """CSV simintech-scenario/data/our_simintech.csv (или совместимый)."""
    with open(path, "r", encoding="utf-8-sig", errors="replace", newline="") as fh:
        lines = (ln for ln in fh if ln.strip() and not ln.lstrip().startswith("#"))
        reader = csv.DictReader(lines)
        for row in reader:
            try:
                t_ms = int(round(float(row["t_ms"])))
                delta = float(row["delta_deg"])
                u = float(row["u_deg"]) if row.get("u_deg") not in (None, "") else 0.0
                state = (row.get("state") or "MONITOR").strip().upper()
                level = (row.get("level") or "NONE").strip().upper()
            except (KeyError, ValueError, TypeError):
                continue
            if not (math.isfinite(delta) and math.isfinite(u)):
                continue
            yield Sample(t_ms, delta, u, state, level)


def decimate_samples(samples: Iterable[Sample], period_ms: int = 100) -> Iterator[Sample]:
    """Оставить первый отсчёт каждого окна period_ms (обновление UI 10 Гц)."""
    period = max(1, int(period_ms))
    last_bucket: int | None = None
    for sample in samples:
        bucket = sample.t_ms // period
        if bucket != last_bucket:
            last_bucket = bucket
            yield sample


def demo_samples() -> Iterator[Sample]:
    """Демо-сценарий для проверки всех состояний, уровней и vis p1."""
    segments = [
        (0, 2000, 0.0, 0.0, "MONITOR", "NONE", None),
        (2000, 4000, 10.0, 30.0, "TRACK", "WARN", None),
        (4000, 6000, -10.0, 45.0, "TRACK", "DANGER", None),
        (6000, 8000, 0.0, 0.0, "SETTLE", "NONE", None),
        (8000, 10000, 0.0, 0.0, "FAULT", "NONE", "НЕТ ДАННЫХ"),
    ]
    for start, end, delta, u, state, level, fault in segments:
        t = start
        while t < end:
            yield Sample(t, delta, u, state, level, fault)
            t += 100
