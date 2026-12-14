#!/usr/bin/env python3
"""Генератор таблицы профиля для сборки прошивки OA_DATA_SOURCE=csv.

Превращает CSV-профиль (путь задаёт CMake-опция OA_PROFILE_CSV, по умолчанию
tests/data/scenario_30s.csv) в пару файлов C:
    oa_profile.h - тип строки и объявления;
    oa_profile.c - статическая таблица (строка на шаг 10 мс).

Зачем: в Renode модель CAN не проходит инициализацию,
поэтому сквозной сценарий там прогоняется по профилю, а не по шине. На железе
эта сборка не используется - там штатный путь через датчики.

Читаются первые четыре колонки: t_ms, steer_deg, yaw_rate_deg_s, speed_kmh.
Лишние колонки (справочные) игнорируются.

Запуск (вызывает CMake при -DOA_DATA_SOURCE=csv):
    python tools/gen_profile_c.py <csv> <out.c> <out.h>

Единицы в таблице - СИ: рад, рад/с, м/с.
"""

import math
import os
import sys


def parse_rows(path):
    rows = []
    with open(path, encoding="utf-8") as handle:
        for line in handle:
            line = line.strip()
            if not line or line.startswith("#") or line.startswith("t_ms"):
                continue
            parts = line.split(",")
            if len(parts) < 4:
                continue
            t_ms, steer_deg, yaw_deg_s, speed_kmh = parts[:4]
            rows.append((
                int(t_ms),
                math.radians(float(steer_deg)),
                math.radians(float(yaw_deg_s)),
                float(speed_kmh) / 3.6,
            ))
    return rows


def write_header(path):
    with open(path, "w", encoding="utf-8", newline="\n") as handle:
        handle.write(
            "/* Сгенерировано tools/gen_profile_c.py - не редактировать. */\n"
            "#ifndef OA_PROFILE_H\n"
            "#define OA_PROFILE_H\n"
            "\n"
            "#include <stdint.h>\n"
            "\n"
            "#ifdef __cplusplus\n"
            "extern \"C\" {\n"
            "#endif\n"
            "\n"
            "/* Одна строка профиля: t, рад, рад/с, м/с. */\n"
            "typedef struct\n"
            "{\n"
            "  uint32_t t_ms;\n"
            "  float    steer_rad;\n"
            "  float    yaw_rad_s;\n"
            "  float    speed_mps;\n"
            "} oa_profile_row_t;\n"
            "\n"
            "extern const oa_profile_row_t oa_profile_rows[];\n"
            "extern const uint32_t oa_profile_row_count;\n"
            "\n"
            "#ifdef __cplusplus\n"
            "}\n"
            "#endif\n"
            "\n"
            "#endif /* OA_PROFILE_H */\n"
        )


def write_source(path, rows):
    with open(path, "w", encoding="utf-8", newline="\n") as handle:
        handle.write(
            "/* Сгенерировано tools/gen_profile_c.py - не редактировать. */\n"
            "#include \"oa_profile.h\"\n"
            "\n"
            "/* Профиль сценария 30 с, шаг 10 мс: строка на шаг. */\n"
            "const oa_profile_row_t oa_profile_rows[] = {\n"
        )
        for t_ms, steer, yaw, speed in rows:
            handle.write("  {%uU, %.6ff, %.6ff, %.6ff},\n"
                         % (t_ms, steer, yaw, speed))
        handle.write("};\n\n")
        handle.write("const uint32_t oa_profile_row_count = %uU;\n" % len(rows))


def main():
    if len(sys.argv) != 4:
        print("usage: gen_profile_c.py <csv> <out.c> <out.h>", file=sys.stderr)
        return 2

    csv_path, c_path, h_path = sys.argv[1], sys.argv[2], sys.argv[3]

    rows = parse_rows(csv_path)
    if not rows:
        print("gen_profile_c: пустой профиль %s" % csv_path, file=sys.stderr)
        return 1

    out_dir = os.path.dirname(c_path)
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)

    write_header(h_path)
    write_source(c_path, rows)

    print("gen_profile_c: строк %u -> %s" % (len(rows), c_path))
    return 0


if __name__ == "__main__":
    sys.exit(main())
