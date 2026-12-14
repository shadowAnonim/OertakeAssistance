#!/usr/bin/env python3
"""Генератор профилей сценария SimInTech для нашей прошивки (папка simintech-scenario).

Берёт data/simintech_30s.csv (реальные сигналы модели, см.
tools/collect_simintech_signals.py) и пишет два профиля нашего формата:

  data/scenario_simintech.csv
      ОСНОВНОЙ: входы алгоритма модели —
        steer_deg      = δ_f (ФНЧ 0,3 с сценарного руля) в градусах руля;
        yaw_rate_deg_s = r_изм (датчик SMI700 модели);
        speed_kmh      = v_meas (датчик DF11/ABS модели).
      Первые 4 колонки читаются тестами/прошивкой (sscanf "%u,%f,%f,%f"),
      остальные — справочные (сырые источники и графики модели).

  data/scenario_simintech_raw.csv
      ВАРИАНТ «как есть»: steer_deg и speed_kmh — сырые источники сценария
      модели (PolyStep ±10° без ФНЧ и Lom 20→25→20 м/с) — чтобы видеть
      влияние отсутствующих у нас фильтров 0,3 с.

Источники сценария в модели (главная страница):
  PolyStep_source_2: интервалы [5, 1.5, 1.5, 14, 1.5, 1.5, 5] с,
                     значения  [0, 10, -10, 0, -10, 10, 0]° (угол руля);
  Lom_source_0:      время [0, 9, 12, 18, 21] с,
                     значения [20, 20, 25, 25, 20] м/с.

Запуск: python simintech-scenario/tools/gen_scenario_simintech.py
"""

import math
import os
import sys

POLY_INTERVALS = [5.0, 1.5, 1.5, 14.0, 1.5, 1.5, 5.0]
POLY_VALUES_DEG = [0.0, 10.0, -10.0, 0.0, -10.0, 10.0, 0.0]

LOM_TIMES = [0.0, 9.0, 12.0, 18.0, 21.0]
LOM_VALUES_MPS = [20.0, 20.0, 25.0, 25.0, 20.0]

STEERING_RATIO = 15.0


def steer_source_deg(t):
    """PolyStep_source_2: кусочно-постоянное задание угла руля, градусы."""
    edge = 0.0
    for interval, value in zip(POLY_INTERVALS, POLY_VALUES_DEG):
        edge += interval
        if t < edge:
            return value
    return POLY_VALUES_DEG[-1]


def speed_source_mps(t):
    """Lom_source_0: кусочно-линейная скорость, м/с."""
    if t <= LOM_TIMES[0]:
        return LOM_VALUES_MPS[0]
    for i in range(1, len(LOM_TIMES)):
        if t <= LOM_TIMES[i]:
            t0, t1 = LOM_TIMES[i - 1], LOM_TIMES[i]
            v0, v1 = LOM_VALUES_MPS[i - 1], LOM_VALUES_MPS[i]
            if t1 == t0:
                return v1
            return v0 + (v1 - v0) * ((t - t0) / (t1 - t0))
    return LOM_VALUES_MPS[-1]


def load_model_signals(path):
    rows = []
    with open(path, encoding="utf-8") as handle:
        for line in handle:
            line = line.strip()
            if not line or line.startswith("#") or line.startswith("t_ms"):
                continue
            parts = line.split(",")
            if len(parts) < 9:
                continue
            rows.append({
                "t_ms": int(parts[0]),
                "delta_f_rad": float(parts[1]),
                "delta_meas_rad": float(parts[2]),
                "v_meas_mps": float(parts[3]),
                "v_des_mps": float(parts[4]),
                "r_ref_rad_s": float(parts[5]),
                "r_meas_rad_s": float(parts[6]),
                "e_rad_s": float(parts[7]),
                "u_rad": float(parts[8]),
            })
    return rows


def write_profile(path, rows, raw_sources):
    rad2deg = 180.0 / math.pi

    header = [
        "# Сценарий SimInTech (не синтетика), 30 с, шаг 10 мс.",
        "# Источник: data/simintech_30s.csv (прогон копии модели, блоки «В файл»).",
        "# Колонки 1-4 читаются тестами и прошивкой: t_ms, steer_deg, yaw_rate_deg_s, speed_kmh.",
        "# Доп. колонки: steer_src_deg, speed_src_kmh (источники модели), "
        "model_r_ref_deg_s, model_e_deg_s, model_u_deg (графики модели).",
    ]
    if raw_sources:
        header.append("# ВАРИАНТ RAW: steer_deg и speed_kmh — сырые источники модели без ФНЧ 0,3 с.")
    else:
        header.append("# ОСНОВНОЙ: входы алгоритма модели (δ_f после ФНЧ 0,3 с, v_meas, r_изм).")

    with open(path, "w", encoding="utf-8", newline="\n") as handle:
        for line in header:
            handle.write(line + "\n")
        handle.write("t_ms,steer_deg,yaw_rate_deg_s,speed_kmh,"
                     "steer_src_deg,speed_src_kmh,"
                     "model_r_ref_deg_s,model_e_deg_s,model_u_deg\n")
        for row in rows:
            t_s = row["t_ms"] / 1000.0
            src_deg = steer_source_deg(t_s)
            src_kmh = speed_source_mps(t_s) * 3.6

            if raw_sources:
                steer_deg = src_deg
                speed_kmh = src_kmh
            else:
                steer_deg = row["delta_f_rad"] * STEERING_RATIO * rad2deg
                speed_kmh = row["v_meas_mps"] * 3.6

            yaw_deg_s = row["r_meas_rad_s"] * rad2deg

            handle.write(
                "%u,%.4f,%.4f,%.3f,%.1f,%.2f,%.4f,%.4f,%.4f\n"
                % (row["t_ms"], steer_deg, yaw_deg_s, speed_kmh,
                   src_deg, src_kmh,
                   row["r_ref_rad_s"] * rad2deg,
                   row["e_rad_s"] * rad2deg,
                   row["u_rad"] * rad2deg))

    print("gen_scenario_simintech: %s (%u строк)" % (path, len(rows)))


def main():
    folder = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    src = os.path.join(folder, "data", "simintech_30s.csv")
    if not os.path.exists(src):
        print("FAIL: нет файла %s (запустите tools/collect_simintech_signals.py)"
              % src, file=sys.stderr)
        return 1

    rows = load_model_signals(src)
    if len(rows) != 3001:
        print("FAIL: строк %u, ожидалось 3001" % len(rows), file=sys.stderr)
        return 1

    data_dir = os.path.join(folder, "data")
    write_profile(os.path.join(data_dir, "scenario_simintech.csv"), rows, False)
    write_profile(os.path.join(data_dir, "scenario_simintech_raw.csv"), rows, True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
