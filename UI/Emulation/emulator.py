#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Эмулятор экрана Nextion (S7) на Pillow + tkinter.

Источники данных:
  demo       - встроенный сценарий;
  renode-log - файл журнала USART1 Renode (строки "A t=...");
  csv        - simintech-scenario/data/our_simintech.csv;
  tcp        - живой поток USART1 Renode через TCP (127.0.0.1:3456).

Запуск (из корня репозитория):
  python UI/Emulation/emulator.py --source demo
  python UI/Emulation/emulator.py --source renode-log --input simintech-scenario/data/renode_simintech.log
  python UI/Emulation/emulator.py --source tcp --input 127.0.0.1:3456 --lang ru --scale 2
"""
from __future__ import annotations

import argparse
import collections
import queue
import socket
import sys
import threading
import time
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from nextion_proto import (  # noqa: E402
    DEFAULT_BACKGROUND,
    DEFAULT_MAPPING,
    FAULT_TEXT_RU,
    Sample,
    ScenarioEncoder,
    UiMapping,
    UiState,
    decimate_samples,
    demo_samples,
    encode_command,
    iter_renode_log_file,
    iter_scenario_csv,
    parse_renode_log_line,
)
from renderer import UiRenderer  # noqa: E402


@dataclass
class Event:
    """Команды Nextion, сформированные на момент t_ms (10 Гц)."""

    t_ms: int
    commands: list[str] = field(default_factory=list)
    sample: Sample | None = None


def default_fault_text(lang: str) -> str:
    return FAULT_TEXT_RU if lang == "ru" else "NO DATA"


def build_file_events(source: str, input_value: str | None, mapping: UiMapping,
                      lang: str, fault_text: str, period_ms: int) -> list[Event]:
    if source == "demo":
        samples = demo_samples()
    elif source == "renode-log":
        if not input_value:
            raise ValueError("для --source renode-log нужен --input <файл>")
        samples = iter_renode_log_file(input_value)
    elif source == "csv":
        if not input_value:
            raise ValueError("для --source csv нужен --input <файл>")
        samples = iter_scenario_csv(input_value)
    else:
        raise ValueError(f"неизвестный источник для файла: {source}")

    encoder = ScenarioEncoder(mapping, lang=lang, fault_text=fault_text)
    events: list[Event] = []
    for sample in decimate_samples(samples, period_ms):
        events.append(Event(sample.t_ms, encoder.commands_for(sample), sample))
    return events


def parse_host_port(value: str) -> tuple[str, int]:
    value = value.strip()
    if ":" in value:
        host, port = value.rsplit(":", 1)
        return host or "127.0.0.1", int(port)
    return "127.0.0.1", int(value)


class LiveRenodeSource:
    """Чтение журнала USART1 Renode из TCP-потока в реальном времени."""

    def __init__(self, host: str, port: int, mapping: UiMapping, lang: str,
                 fault_text: str, period_ms: int = 100,
                 connect_timeout: float = 60.0):
        self.host = host
        self.port = port
        self.mapping = mapping
        self.lang = lang
        self.fault_text = fault_text
        self.period_ms = max(1, int(period_ms))
        self.connect_timeout = max(1.0, float(connect_timeout))
        self.events: queue.Queue = queue.Queue()
        self.stop_event = threading.Event()
        self.connected = threading.Event()
        self.thread = threading.Thread(target=self._run, name="renode-live",
                                       daemon=True)
        self.error: str | None = None
        self.sample_count = 0
        self.bytes_received = 0
        self._encoder = ScenarioEncoder(mapping, lang=lang, fault_text=fault_text)
        self._last_bucket: int | None = None

    def start(self) -> None:
        self.thread.start()

    def stop(self) -> None:
        self.stop_event.set()

    def _emit_line(self, line: str) -> None:
        sample = parse_renode_log_line(line)
        if sample is None:
            return
        bucket = sample.t_ms // self.period_ms
        if bucket == self._last_bucket:
            return
        self._last_bucket = bucket
        cmds = self._encoder.commands_for(sample)
        self.sample_count += 1
        self.events.put(Event(sample.t_ms, cmds, sample))

    def _run(self) -> None:
        sock: socket.socket | None = None
        deadline = time.monotonic() + self.connect_timeout
        while not self.stop_event.is_set() and time.monotonic() < deadline:
            try:
                sock = socket.create_connection((self.host, self.port), timeout=0.5)
                break
            except OSError:
                time.sleep(0.2)
        if sock is None:
            if not self.stop_event.is_set():
                self.error = (f"не удалось подключиться к {self.host}:{self.port} "
                              f"за {self.connect_timeout:.0f} с")
            self.events.put(None)
            return

        self.connected.set()
        buf = b""
        try:
            with sock:
                sock.settimeout(0.5)
                while not self.stop_event.is_set():
                    try:
                        chunk = sock.recv(4096)
                    except socket.timeout:
                        continue
                    except OSError as exc:
                        self.error = f"ошибка сокета: {exc}"
                        break
                    if not chunk:
                        break
                    self.bytes_received += len(chunk)
                    buf += chunk
                    while b"\n" in buf:
                        raw, buf = buf.split(b"\n", 1)
                        line = raw.decode("utf-8", errors="replace").strip()
                        if line:
                            self._emit_line(line)
                if buf.strip():
                    self._emit_line(buf.decode("utf-8", errors="replace").strip())
        finally:
            self.events.put(None)


class Playback:
    """Проигрывание событий в темпе реального времени и отрисовка состояния."""

    def __init__(self, mapping: UiMapping, lang: str, renderer: UiRenderer,
                 file_events: list[Event] | None = None,
                 live_source: LiveRenodeSource | None = None,
                 loop: bool = False, speed: float = 1.0,
                 log_path: str | None = None,
                 snapshot_dir: str | None = None,
                 snapshot_every_ms: int = 1000,
                 rec_initial_visible: bool = False):
        self.mapping = mapping
        self.lang = lang
        self.renderer = renderer
        self.file_events = file_events
        self.live_source = live_source
        self.loop = bool(loop and file_events)
        self.speed = max(0.05, float(speed))
        self.rec_initial_visible = rec_initial_visible
        self.pending: collections.deque[Event] = collections.deque(file_events or [])
        self.live_done = live_source is None
        self.base_t_ms: int | None = None
        self.clock_ms = 0.0
        self._last_wall: float | None = None
        self.playing = True
        self.finished = False
        self.error: str | None = None
        self.last_sample: Sample | None = None
        self.last_commands: list[str] = []
        self.t_ms_now = 0
        self.dirty = True
        self.total_commands = 0
        self.total_bytes = 0
        self.max_update_bytes = 0
        self.events_applied = 0
        self.snapshots: list[Path] = []
        self._next_snapshot_ms = 0
        self._loop_reset_at: float | None = None
        self.snapshot_dir = Path(snapshot_dir) if snapshot_dir else None
        self.snapshot_every_ms = max(1, int(snapshot_every_ms))
        self.state = UiState(mapping, lang=lang,
                             rec_initial_visible=rec_initial_visible)
        if self.snapshot_dir is not None:
            self.snapshot_dir.mkdir(parents=True, exist_ok=True)
        self._log_fh = None
        if log_path:
            lp = Path(log_path)
            lp.parent.mkdir(parents=True, exist_ok=True)
            self._log_fh = open(lp, "w", encoding="utf-8")
            self._log_fh.write("# t_ms | Nextion command (terminator FF FF FF added)\n")
        if self.live_source is not None:
            self.live_source.start()

    def close(self) -> None:
        if self._log_fh is not None:
            self._log_fh.close()
            self._log_fh = None
        if self.live_source is not None:
            self.live_source.stop()

    def restart(self) -> bool:
        if self.live_source is not None or not self.file_events:
            return False
        self.state = UiState(self.mapping, lang=self.lang,
                             rec_initial_visible=self.rec_initial_visible)
        self.pending = collections.deque(self.file_events)
        self.base_t_ms = None
        self.clock_ms = 0.0
        self._last_wall = None
        self.finished = False
        self._loop_reset_at = None
        self.events_applied = 0
        self.t_ms_now = 0
        self.last_sample = None
        self.last_commands = []
        self.dirty = True
        self._next_snapshot_ms = 0
        if self._log_fh is not None:
            self._log_fh.write("# restart\n")
        return True

    def _drain_live(self) -> None:
        if self.live_source is None:
            return
        while True:
            try:
                item = self.live_source.events.get_nowait()
            except queue.Empty:
                break
            if item is None:
                self.live_done = True
                if self.live_source.error and self.error is None:
                    self.error = self.live_source.error
            else:
                self.pending.append(item)

    def tick(self, now: float | None = None) -> bool:
        now = time.monotonic() if now is None else now
        self._drain_live()
        started_now = False
        if self.base_t_ms is None and self.pending:
            self.base_t_ms = self.pending[0].t_ms
            self.clock_ms = 0.0
            self._last_wall = now
            started_now = True
        if self._last_wall is None:
            self._last_wall = now
        dt = 0.0 if started_now else max(0.0, now - self._last_wall)
        self._last_wall = now
        if self.playing and self.base_t_ms is not None and not self.finished:
            self.clock_ms += dt * 1000.0 * self.speed
        self._apply_due()
        self._check_finished()
        return self.finished

    def _apply_due(self) -> None:
        if self.base_t_ms is None:
            return
        while self.pending:
            event = self.pending[0]
            rel_ms = event.t_ms - self.base_t_ms
            if rel_ms > self.clock_ms + 1e-6:
                break
            self.pending.popleft()
            self._apply_event(event)

    def _apply_event(self, event: Event) -> None:
        self.events_applied += 1
        self.t_ms_now = event.t_ms
        self.last_sample = event.sample
        self.last_commands = list(event.commands)
        if event.commands:
            batch_bytes = 0
            for cmd in event.commands:
                self.state.apply_command(cmd)
                batch_bytes += len(encode_command(cmd))
                if self._log_fh is not None:
                    self._log_fh.write(f"{event.t_ms:7d} | {cmd}\n")
            self.total_commands += len(event.commands)
            self.total_bytes += batch_bytes
            if batch_bytes > self.max_update_bytes:
                self.max_update_bytes = batch_bytes
        self.dirty = True
        self._maybe_snapshot()

    def snapshot_now(self, path: Path | str | None = None) -> Path:
        if path is None:
            if self.snapshot_dir is None:
                raise ValueError("не задан путь снапшота")
            path = self.snapshot_dir / f"snapshot_{self.t_ms_now:06d}ms.png"
        out = Path(path)
        out.parent.mkdir(parents=True, exist_ok=True)
        image = self.renderer.render(self.state)
        image.save(out)
        if out not in self.snapshots:
            self.snapshots.append(out)
        return out

    def _maybe_snapshot(self) -> None:
        if self.snapshot_dir is None:
            return
        if self.events_applied == 1 or self.t_ms_now >= self._next_snapshot_ms:
            self.snapshot_now(self.snapshot_dir / f"frame_{self.t_ms_now:06d}ms.png")
            self._next_snapshot_ms = self.t_ms_now + self.snapshot_every_ms

    def _check_finished(self) -> None:
        if self.pending:
            self._loop_reset_at = None
            return
        if self.live_source is not None:
            if self.live_done:
                self.finished = True
            return
        if self.loop and self.file_events:
            if self._loop_reset_at is None:
                self._loop_reset_at = self.clock_ms + 500.0
            elif self.clock_ms >= self._loop_reset_at:
                self.pending = collections.deque(self.file_events)
                self.base_t_ms = self.pending[0].t_ms if self.pending else None
                self.clock_ms = 0.0
                self._last_wall = None
                self._loop_reset_at = None
                self._next_snapshot_ms = 0
            return
        self.finished = True


def resolve_fault_text(args: argparse.Namespace) -> str:
    if args.fault_text is not None:
        return args.fault_text
    return default_fault_text(args.lang)


def build_playback(args: argparse.Namespace, mapping: UiMapping) -> Playback:
    renderer = UiRenderer(mapping)
    fault_text = resolve_fault_text(args)
    live_source: LiveRenodeSource | None = None
    file_events: list[Event] | None = None
    if args.source == "tcp":
        if not args.input:
            raise ValueError("для --source tcp нужен --input host:port")
        host, port = parse_host_port(args.input)
        live_source = LiveRenodeSource(
            host, port, mapping, args.lang, fault_text,
            period_ms=args.period_ms, connect_timeout=args.connect_timeout)
    else:
        file_events = build_file_events(
            args.source, args.input, mapping, args.lang, fault_text,
            args.period_ms)
    return Playback(
        mapping, args.lang, renderer,
        file_events=file_events, live_source=live_source,
        loop=args.loop, speed=args.speed, log_path=args.log,
        snapshot_dir=args.snapshot_dir,
        snapshot_every_ms=args.snapshot_every_ms,
        rec_initial_visible=args.rec_initial_visible)


def status_text(playback: Playback) -> str:
    parts: list[str] = [f"t={playback.t_ms_now} ms"]
    if (playback.live_source is not None and not playback.live_done
            and not playback.live_source.connected.is_set()):
        parts.append("waiting for Renode TCP...")
    sample = playback.last_sample
    if sample is not None:
        parts.extend([
            f"st={sample.state}",
            f"lv={sample.level}",
            f"d={sample.delta_deg:.1f}",
            f"u={sample.u_deg:.1f}",
        ])
    parts.extend([
        f"p0.pic={playback.state.pics.get(0)}",
        f"p1.pic={playback.state.pics.get(1)}",
        f"p1={'visible' if playback.state.is_visible('p', 1) else 'hidden'}",
        f"cmds={playback.total_commands}",
        f"bytes={playback.total_bytes}",
        f"max_batch={playback.max_update_bytes}",
    ])
    if playback.finished:
        parts.append("DONE" + (" (ERROR)" if playback.error else ""))
    elif playback.playing:
        parts.append("PLAY")
    else:
        parts.append("PAUSE")
    return " | ".join(parts)


def render_at(args: argparse.Namespace, mapping: UiMapping) -> Path:
    if args.source == "tcp":
        raise ValueError("--snapshot/--at-ms не поддерживается для --source tcp")
    events = build_file_events(
        args.source, args.input, mapping, args.lang, resolve_fault_text(args),
        args.period_ms)
    state = UiState(mapping, lang=args.lang,
                    rec_initial_visible=args.rec_initial_visible)
    applied = 0
    for event in events:
        if event.t_ms > args.at_ms:
            break
        for cmd in event.commands:
            state.apply_command(cmd)
        applied += 1
    out = Path(args.snapshot)
    out.parent.mkdir(parents=True, exist_ok=True)
    UiRenderer(mapping).render(state).save(out)
    print(f"snapshot: {out} t={args.at_ms} ms events={applied}")
    return out


def run_headless(args: argparse.Namespace, mapping: UiMapping) -> int:
    playback = build_playback(args, mapping)
    try:
        while not playback.finished:
            playback.tick(time.monotonic())
            if playback.finished:
                break
            time.sleep(0.02)
    except KeyboardInterrupt:
        pass
    finally:
        if args.snapshot:
            out = playback.snapshot_now(args.snapshot)
            print(f"snapshot: {out}")
        playback.close()
    print(f"headless done: source={args.source} events={playback.events_applied} "
          f"commands={playback.total_commands} bytes={playback.total_bytes} "
          f"max_update_bytes={playback.max_update_bytes} "
          f"t={playback.t_ms_now} ms snapshots={len(playback.snapshots)}")
    if playback.error:
        print(f"ERROR: {playback.error}", file=sys.stderr)
        return 1
    return 0


def run_gui(args: argparse.Namespace, mapping: UiMapping) -> int:
    try:
        import tkinter as tk
    except Exception as exc:  # pragma: no cover
        print(f"tkinter недоступен: {exc}", file=sys.stderr)
        return 2
    try:
        from PIL import Image, ImageTk
    except Exception as exc:  # pragma: no cover
        print(f"PIL.ImageTk недоступен: {exc}", file=sys.stderr)
        return 2

    playback = build_playback(args, mapping)
    root = tk.Tk()
    root.title("Nextion UI emulator (S7)")
    root.resizable(False, False)

    default_out = Path(args.snapshot_dir) if args.snapshot_dir else (
        Path(__file__).resolve().parent / "out")
    status_var = tk.StringVar(value="")
    info_var = tk.StringVar(
        value=f"source={args.source} input={args.input or '-'} lang={args.lang}")

    image_label = tk.Label(root, bd=1, relief="solid")
    image_label.pack(padx=8, pady=(8, 4))
    status_label = tk.Label(root, textvariable=status_var, anchor="w",
                            justify="left", font=("Consolas", 9))
    status_label.pack(fill="x", padx=8)
    info_label = tk.Label(root, textvariable=info_var, anchor="w",
                          justify="left", font=("Consolas", 9), fg="#555555")
    info_label.pack(fill="x", padx=8, pady=(0, 4))

    controls = tk.Frame(root)
    controls.pack(fill="x", padx=8, pady=(0, 8))

    photo: ImageTk.PhotoImage | None = None
    finish_handled = False

    def draw(force: bool = False) -> None:
        nonlocal photo
        if not force and not playback.dirty:
            return
        image = playback.renderer.render(playback.state)
        if args.scale != 1:
            w, h = playback.renderer.size
            image = image.resize((int(w * args.scale), int(h * args.scale)),
                                 Image.Resampling.NEAREST)
        photo = ImageTk.PhotoImage(image)
        image_label.configure(image=photo)
        image_label.image = photo
        playback.dirty = False

    def toggle_play() -> None:
        playback.playing = not playback.playing
        play_button.configure(text="Play" if not playback.playing else "Pause")

    def restart() -> None:
        if playback.restart():
            draw(force=True)
            status_var.set(status_text(playback))

    def set_speed(value: str) -> None:
        try:
            playback.speed = max(0.05, float(value))
        except ValueError:
            pass

    def save_snapshot() -> None:
        path = playback.snapshot_now(
            default_out / f"snapshot_{playback.t_ms_now:06d}ms.png")
        info_var.set(f"saved: {path}")

    def close_window() -> None:
        playback.close()
        root.destroy()

    play_button = tk.Button(controls, text="Pause", width=8, command=toggle_play)
    play_button.pack(side="left")
    restart_button = tk.Button(controls, text="Restart", width=8, command=restart)
    restart_button.pack(side="left", padx=(4, 0))
    if playback.live_source is not None:
        restart_button.configure(state="disabled")

    tk.Label(controls, text="Speed:").pack(side="left", padx=(12, 2))
    speed_values = ["0.5", "1", "2", "4"]
    if str(args.speed) not in speed_values:
        speed_values.append(str(args.speed))
    speed_var = tk.StringVar(value=str(args.speed))
    speed_menu = tk.OptionMenu(controls, speed_var, *speed_values,
                               command=set_speed)
    speed_menu.pack(side="left")

    snap_button = tk.Button(controls, text="Snapshot", width=10,
                            command=save_snapshot)
    snap_button.pack(side="right")

    def tick() -> None:
        nonlocal finish_handled
        playback.tick(time.monotonic())
        draw()
        status_var.set(status_text(playback))
        if playback.finished and not finish_handled:
            finish_handled = True
            if args.snapshot:
                playback.snapshot_now(args.snapshot)
            if args.quit_at_end:
                root.after(400, close_window)
        root.after(20, tick)

    root.protocol("WM_DELETE_WINDOW", close_window)
    draw(force=True)
    status_var.set(status_text(playback))
    root.after(20, tick)
    try:
        root.mainloop()
    finally:
        playback.close()
    if playback.error:
        print(f"ERROR: {playback.error}", file=sys.stderr)
        return 1
    return 0


def build_arg_parser() -> argparse.ArgumentParser:
    ap = argparse.ArgumentParser(
        description="Эмулятор интерфейса Nextion (S7): фон, стрелки, тексты")
    ap.add_argument("--source", choices=["demo", "renode-log", "csv", "tcp"],
                    default="demo", help="источник данных")
    ap.add_argument("--input", default=None,
                    help="файл для renode-log/csv или host:port для tcp")
    ap.add_argument("--mapping", default=str(DEFAULT_MAPPING),
                    help="путь к UI/mapping.csv")
    ap.add_argument("--lang", choices=["ru", "en"], default="ru",
                    help="язык текстов t0/t1/t2")
    ap.add_argument("--fault-text", dest="fault_text", default=None,
                    help="текст причины при FAULT (по умолчанию НЕТ ДАННЫХ)")
    ap.add_argument("--period-ms", type=int, default=100,
                    help="период обновления UI, мс (по умолчанию 100 = 10 Гц)")
    ap.add_argument("--speed", type=float, default=1.0,
                    help="скорость воспроизведения (1 = реальное время)")
    ap.add_argument("--loop", action="store_true",
                    help="повторять файловый источник")
    ap.add_argument("--scale", type=int, default=2,
                    help="масштаб окна (1 = 480x272, по умолчанию 2)")
    ap.add_argument("--headless", action="store_true",
                    help="без окна: прогон и снапшоты")
    ap.add_argument("--snapshot", default=None,
                    help="PNG одного кадра (с --at-ms) или финальный кадр")
    ap.add_argument("--at-ms", dest="at_ms", type=int, default=None,
                    help="момент времени для одиночного --snapshot, мс")
    ap.add_argument("--snapshot-dir", default=None,
                    help="каталог автоснапшотов во время прогона")
    ap.add_argument("--snapshot-every-ms", type=int, default=1000,
                    help="интервал автоснапшотов, мс")
    ap.add_argument("--log", default=None,
                    help="файл журнала сформированных Nextion-команд")
    ap.add_argument("--quit-at-end", action="store_true",
                    help="закрыть окно после завершения источника")
    ap.add_argument("--connect-timeout", type=float, default=60.0,
                    help="ожидание TCP Renode, с")
    ap.add_argument("--rec-initial-visible", action="store_true",
                    help="показывать p1 до первой команды vis")
    return ap


def main(argv: list[str] | None = None) -> int:
    args = build_arg_parser().parse_args(argv)
    try:
        mapping = UiMapping(args.mapping)
    except Exception as exc:
        print(f"ERROR mapping: {exc}", file=sys.stderr)
        return 2
    if args.snapshot and args.at_ms is not None:
        try:
            render_at(args, mapping)
        except Exception as exc:
            print(f"ERROR: {exc}", file=sys.stderr)
            return 2
        return 0
    try:
        if args.headless:
            return run_headless(args, mapping)
        return run_gui(args, mapping)
    except KeyboardInterrupt:
        return 130
    except Exception as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
