#!/usr/bin/env python3
"""Сборка сигналов SimInTech в один CSV (папка simintech-scenario).

Берёт файлы, записанные блоками «В файл» (ToFile_0..9, копия модели
model/emheisen_rec.prt) из каталога model/raw, и складывает в data/simintech_30s.csv:

    t_ms, delta_f_rad, delta_meas_rad, v_meas_mps, v_des_mps,
    r_ref_rad_s, r_meas_rad_s, e_rad_s, u_rad, x_m, y_m

Откуда что (главная страница модели):
    oa_delta_f.csv    - InerсZveno1_0 (ФНЧ 0,3 с сценарного руля, рад колёс);
    oa_delta_meas.csv - Macro_11 (датчик руля LWS: люфт/квантование/шум);
    oa_v_meas.csv     - Macro_15 (датчик DF11/ABS, скорость);
    oa_v_des.csv      - InerсZveno1_1 (ФНЧ 0,3 с сценария скорости);
    oa_r_ref.csv      - Macro_8 (линейная эталонная модель, r_эт);
    oa_r_meas.csv     - Macro_13 (датчик SMI700, r_изм);
    oa_e.csv          - Sub_oper_0 (e = r_эт − r_изм);
    oa_u.csv          - DiskrPID_0 (выход ПИД);
    oa_x.csv, oa_y.csv- Macro_4 (X, Y — то, что показывает PhaseGraphic_0).

Запуск (из корня репозитория или из любой папки):
    python simintech-scenario/tools/collect_simintech_signals.py
    python simintech-scenario/tools/collect_simintech_signals.py <каталог> <выходной csv>
"""

import os
import sys

FILES = [
    ("delta_f_rad", "oa_delta_f.csv"),
    ("delta_meas_rad", "oa_delta_meas.csv"),
    ("v_meas_mps", "oa_v_meas.csv"),
    ("v_des_mps", "oa_v_des.csv"),
    ("r_ref_rad_s", "oa_r_ref.csv"),
    ("r_meas_rad_s", "oa_r_meas.csv"),
    ("e_rad_s", "oa_e.csv"),
    ("u_rad", "oa_u.csv"),
    ("x_m", "oa_x.csv"),
    ("y_m", "oa_y.csv"),
]

EXPECTED_ROWS = 3001
EXPECTED_STEP = 0.01


def load_two_columns(path):
    rows = []
    with open(path, encoding="utf-8", errors="replace") as handle:
        for line in handle:
            parts = line.replace(",", " ").split()
            if len(parts) >= 2:
                try:
                    rows.append((float(parts[0]), float(parts[1])))
                except ValueError:
                    continue
    return rows


def main():
    folder = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

    if len(sys.argv) >= 3:
        src_dir, out_path = sys.argv[1], sys.argv[2]
    else:
        src_dir = os.path.join(folder, "model", "raw")
        out_path = os.path.join(folder, "data", "simintech_30s.csv")

    columns = []
    for name, fname in FILES:
        path = os.path.join(src_dir, fname)
        if not os.path.exists(path):
            print("FAIL: нет файла %s" % path, file=sys.stderr)
            return 1
        rows = load_two_columns(path)
        if len(rows) != EXPECTED_ROWS:
            print("FAIL: %s: строк %u, ожидалось %u"
                  % (fname, len(rows), EXPECTED_ROWS), file=sys.stderr)
            return 1
        columns.append((name, rows))

    # Проверка сетки времени по первому каналу.
    times = [t for t, _ in columns[0][1]]
    for i in range(1, len(times)):
        if abs((times[i] - times[i - 1]) - EXPECTED_STEP) > 1e-6:
            print("FAIL: шаг сетки %g с в строке %u" % (times[i] - times[i - 1], i),
                  file=sys.stderr)
            return 1
    if abs(times[-1] - 30.0) > 1e-6:
        print("FAIL: последнее время %g с, ожидалось 30" % times[-1],
              file=sys.stderr)
        return 1

    header = [
        "# СИГНАЛЫ МОДЕЛИ SimInTech (не синтетика): emheisen_pid_and_roll_with_sensors_final.prt",
        "# Получено: запуск копии модели emheisen_rec.prt, блоки «В файл» (ToFile_0..9), шаг 0.01 с, 30 с.",
        "# Сборка: tools/collect_simintech_signals.py из model/raw (каталог результатов SimInTech).",
        "# Колонки: t_ms, " + ", ".join(name for name, _ in columns),
        "# x_m, y_m — траектория из Macro_4 (то, что показывает блок PhaseGraphic_0), метры.",
    ]

    with open(out_path, "w", encoding="utf-8", newline="\n") as handle:
        for line in header:
            handle.write(line + "\n")
        handle.write("t_ms," + ",".join(name for name, _ in columns) + "\n")
        for i in range(len(times)):
            values = ["%.6f" % columns[0][1][i][1]]
            for _, rows in columns[1:]:
                values.append("%.6f" % rows[i][1])
            handle.write("%u," % int(round(times[i] * 1000.0)) + ",".join(values) + "\n")

    print("collect_simintech_signals: записано %u строк -> %s"
          % (len(times), out_path))
    return 0


if __name__ == "__main__":
    sys.exit(main())
