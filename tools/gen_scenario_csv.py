#!/usr/bin/env python3
"""Генератор синтетического профиля сценария РСОА (30 с, шаг 10 мс).

Профиль приблизительно повторяет сценарий ТЗ §4.2:
  0-5 с   ожидание (руль в нуле);
  5-8 с   перестроение: угол плавно растёт до 0,045 рад (порог 0,037 пройден);
  8-13 с  расчёт r_эт, ошибки и ПИД (угол 0,045 -> 0,040 рад);
  13-26 с движение по соседней полосе (0,040 -> 0,032 рад);
  26-27,5 с возврат: угол спадает до нуля (порог 0,030 пройден);
  27,5-30 с затухание.

Данные SYNTHETIC: это не запись с автомобиля. Скорость колонки steer_deg
квантуется до 0,1° - так, как её отдаёт LWS (разрешение датчика).

Запуск:  python tools/gen_scenario_csv.py
Результат: tests/data/scenario_30s.csv
"""

import math
import os

STEP_MS = 10
TOTAL_MS = 30000
V_MS = 20.0                 # 72 км/ч
WHEELBASE = 2.7
MASS = 1500.0
A = 1.1
B = 1.6
C_F = 80000.0
C_R = 70000.0
STEER_RATIO = 15.0
RIPPLE_DEG_S = 0.01         # небольшое «дрожание» рыскания, °/с


def smoothstep(u):
    """Плавный переход 0..1 без разрывов производной."""
    u = max(0.0, min(1.0, u))
    return u * u * (3.0 - 2.0 * u)


def steer_rad(t):
    """Угол руля по времени, рад (профиль сценария)."""
    if t < 5.0:
        return 0.0
    if t < 8.0:
        return 0.045 * smoothstep((t - 5.0) / 3.0)
    if t < 9.0:
        u = (t - 8.0) / 1.0
        return 0.045 + (0.040 - 0.045) * u
    if t < 13.0:
        u = (t - 9.0) / 4.0
        return 0.040 + (0.038 - 0.040) * u
    if t < 26.0:
        u = (t - 13.0) / 13.0
        return 0.038 + (0.032 - 0.038) * u
    if t < 27.5:
        return 0.032 * (1.0 - smoothstep((t - 26.0) / 1.5))
    return 0.0


def yaw_rate_deg_s(t, delta_rad):
    """Стационарная реакция эталонной модели: r_эт в °/с."""
    k = (MASS / (WHEELBASE ** 2)) * (B / C_F - A / C_R)
    delta_road = delta_rad / STEER_RATIO
    r_rad_s = V_MS * delta_road / (WHEELBASE * (1.0 + k * V_MS ** 2))
    ripple = RIPPLE_DEG_S * math.sin(2.0 * math.pi * 0.7 * t)
    return math.degrees(r_rad_s) + ripple


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out_dir = os.path.join(root, "tests", "data")
    os.makedirs(out_dir, exist_ok=True)
    path = os.path.join(out_dir, "scenario_30s.csv")

    speed_kmh = V_MS * 3.6
    rows = []

    for index in range(TOTAL_MS // STEP_MS + 1):
        t_ms = index * STEP_MS
        t = t_ms / 1000.0
        delta = steer_rad(t)
        steer_deg = round(math.degrees(delta), 1)
        yaw = yaw_rate_deg_s(t, delta)
        rows.append("{:d},{:.1f},{:.3f},{:.2f}".format(t_ms, steer_deg, yaw,
                                                       speed_kmh))

    header = [
        "# SYNTHETIC: профиль сценария РСОА, 30 с, шаг 10 мс.",
        "# Источник: tools/gen_scenario_csv.py; НЕ запись с автомобиля.",
        "# Профиль: 0-5 ожидание, 5-8 перестроение, 8-13 расчёт,",
        "#          13-26 движение, 26-27,5 возврат, далее затухание.",
        "# Колонки: t_ms, steer_deg (как отдаёт LWS), yaw_rate_deg_s, speed_kmh.",
        "t_ms,steer_deg,yaw_rate_deg_s,speed_kmh",
    ]

    with open(path, "w", encoding="utf-8", newline="\n") as handle:
        handle.write("\n".join(header + rows) + "\n")

    print("записано {} строк в {}".format(len(rows), path))


if __name__ == "__main__":
    main()
