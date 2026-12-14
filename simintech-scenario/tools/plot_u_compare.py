#!/usr/bin/env python3
"""График рекомендуемого угла: SimInTech против прошивки в эмуляторе Renode.

Читает:
  - data/simintech_30s.csv        — сигналы модели (u модели — выход DiskrPID_0);
  - data/our_renode_simintech.csv — журнал прошивки из Renode (разбор
                                    tools/parse_renode_log.py); u — наша рекомендация;
  - data/our_simintech.csv (если есть) — хостовый dump_profile для контроля.

Строит graphs/simintech_u_emu.png и печатает расхождения.

Запуск: python simintech-scenario/tools/plot_u_compare.py
"""

import math
import os
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

RAD2DEG = 180.0 / math.pi


def load_model(path):
    rows = []
    with open(path, encoding="utf-8") as handle:
        for line in handle:
            line = line.strip()
            if not line or line.startswith("#") or line.startswith("t_ms"):
                continue
            p = line.split(",")
            if len(p) < 9:
                continue
            rows.append([float(x) for x in p])
    return rows


def load_csv(path):
    rows = []
    with open(path, encoding="utf-8") as handle:
        for line in handle:
            line = line.strip()
            if not line or line.startswith("#") or line.startswith("t_ms"):
                continue
            p = line.split(",")
            if len(p) < 8:
                continue
            rows.append({
                "t": int(p[0]),
                "r_ref": float(p[2]),
                "r_meas": float(p[3]),
                "e": float(p[4]),
                "u": float(p[5]),
                "state": p[6],
                "level": p[7],
            })
    return rows


def rms(values):
    return math.sqrt(sum(v * v for v in values) / len(values)) if values else 0.0


def main():
    folder = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    model_path = os.path.join(folder, "data", "simintech_30s.csv")
    renode_path = os.path.join(folder, "data", "our_renode_simintech.csv")
    host_path = os.path.join(folder, "data", "our_simintech.csv")
    out_png = os.path.join(folder, "graphs", "simintech_u_emu.png")

    if len(sys.argv) >= 2:
        renode_path = sys.argv[1]

    model = load_model(model_path)
    emu = load_csv(renode_path)
    if len(model) != len(emu):
        print("WARN: строк модели %u, эмулятора %u" % (len(model), len(emu)))

    t = [r["t"] / 1000.0 for r in emu]
    u_model = [m[8] * RAD2DEG for m in model]
    u_emu = [r["u"] for r in emu]
    e_model = [m[7] * RAD2DEG for m in model]
    e_emu = [r["e"] for r in emu]

    du = [a - b for a, b in zip(u_emu, u_model)]
    print("Рекомендуемый угол u: SimInTech против Renode")
    print("  max|Δu| = %.2f°, rms = %.2f°" %
          (max(abs(v) for v in du), rms(du)))
    print("  max|e_emu| = %.3f °/с, max|e_model| = %.3f °/с" %
          (max(abs(v) for v in e_emu), max(abs(v) for v in e_model)))

    for lo, hi in ((6000, 6500), (7500, 8000), (23000, 23500), (24500, 25000)):
        idx = [i for i, r in enumerate(emu) if lo <= r["t"] <= hi]
        if idx:
            print("  полка %.1f-%.1f с: max|Δu| = %.2f°"
                  % (lo / 1000.0, hi / 1000.0,
                     max(abs(du[i]) for i in idx)))

    if os.path.exists(host_path):
        host = load_csv(host_path)
        if len(host) == len(emu):
            dh = [abs(emu[i]["u"] - host[i]["u"]) for i in range(len(emu))]
            print("  контроль: max|u_Renode - u_хост| = %.4f°" % max(dh))

    fig, axes = plt.subplots(2, 1, figsize=(13, 9), sharex=True)
    fig.suptitle("Рекомендуемый угол u: SimInTech (модель) и прошивка в Renode\n"
                 "допущение: водитель идеально отрабатывает рекомендацию "
                 "(в модели ПИД управляет рулём)", fontsize=11)

    axes[0].plot(t, u_model, lw=1.6, label="SimInTech: u (DiskrPID_0), °")
    axes[0].plot(t, u_emu, "--", lw=1.1, label="Renode: u (прошивка), °")
    axes[0].set_ylabel("u, °")
    axes[0].legend(loc="upper right", fontsize=8)
    axes[0].grid(True, alpha=0.3)

    axes[1].plot(t, du, lw=1.0, color="tab:red",
                 label="Δu = эмулятор − модель, °")
    axes[1].axhline(0.0, lw=0.8, color="k")
    axes[1].set_ylabel("Δu, °")
    axes[1].set_xlabel("время профиля, с")
    axes[1].legend(loc="upper right", fontsize=8)
    axes[1].grid(True, alpha=0.3)

    fig.tight_layout(rect=[0, 0, 1, 0.93])
    os.makedirs(os.path.dirname(out_png), exist_ok=True)
    fig.savefig(out_png, dpi=110)
    print("  график сохранён: %s" % out_png)
    return 0


if __name__ == "__main__":
    sys.exit(main())
