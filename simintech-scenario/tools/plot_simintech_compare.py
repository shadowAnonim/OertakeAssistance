#!/usr/bin/env python3
"""Сравнение наших сигналов с сигналами модели SimInTech (папка simintech-scenario).

Читает:
  - data/simintech_30s.csv  — сигналы модели (эталон);
  - CSV, который печатает dump_profile.exe (наши сигналы).

Строит PNG с панелями: угол руля, r_эт, r_изм, e, u и полоса состояний
нашего автомата; печатает числовые расхождения; дополнительно строит
фазовый портрет X–Y (тот же график, что в блоке PhaseGraphic_0 модели).

Запуск (из корня репозитория):
  build\\host\\dump_profile.exe simintech-scenario\\data\\scenario_simintech.csv > build\\our_simintech.csv
  python simintech-scenario\\tools\\plot_simintech_compare.py build\\our_simintech.csv
  python simintech-scenario\\tools\\plot_simintech_compare.py build\\our_simintech_raw.csv graphs\\simintech_compare_raw.png
"""

import math
import os
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt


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


def load_our(path):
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
                "delta": float(p[1]),
                "r_ref": float(p[2]),
                "r_meas": float(p[3]),
                "e": float(p[4]),
                "u": float(p[5]),
                "state": p[6],
                "level": p[7],
            })
    return rows


def rms(values):
    if not values:
        return 0.0
    return math.sqrt(sum(v * v for v in values) / len(values))


def main():
    folder = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    model_path = os.path.join(folder, "data", "simintech_30s.csv")

    if len(sys.argv) < 2:
        print("usage: plot_simintech_compare.py <our_dump.csv> [out.png]")
        return 1

    our_path = sys.argv[1]
    out_png = sys.argv[2] if len(sys.argv) >= 3 else os.path.join(
        folder, "graphs", "simintech_compare.png")

    model = load_model(model_path)
    ours = load_our(our_path)
    if len(model) != len(ours):
        print("WARN: строк модели %u, наших %u" % (len(model), len(ours)))

    rad2deg = 180.0 / math.pi
    t = [r["t"] / 1000.0 for r in ours]

    # Модель: [t_ms, delta_f, delta_meas, v_meas, v_des, r_ref, r_meas, e, u, x, y]
    model_delta_deg = [m[1] * 15.0 * rad2deg for m in model]
    model_rref = [m[5] * rad2deg for m in model]
    model_rmeas = [m[6] * rad2deg for m in model]
    model_e = [m[7] * rad2deg for m in model]
    model_u = [m[8] * rad2deg for m in model]

    our_delta = [r["delta"] for r in ours]
    our_rref = [r["r_ref"] for r in ours]
    our_rmeas = [r["r_meas"] for r in ours]
    our_e = [r["e"] for r in ours]
    our_u = [r["u"] for r in ours]

    def diff_stats(a, b):
        diffs = [x - y for x, y in zip(a, b)]
        return max(abs(d) for d in diffs), rms(diffs)

    windows = [(5.5, 6.5), (7.6, 8.0), (22.5, 23.5), (24.1, 25.0)]

    print("Сравнение: %s" % our_path)
    for name, a, b in (("r_эт, °/с", our_rref, model_rref),
                       ("r_изм, °/с", our_rmeas, model_rmeas),
                       ("e, °/с", our_e, model_e),
                       ("u, °", our_u, model_u)):
        mx, r = diff_stats(a, b)
        print("  %-10s max|Δ|=%8.4f  rms=%8.4f" % (name, mx, r))

    for w in windows:
        idx = [i for i, x in enumerate(t) if w[0] <= x <= w[1]]
        if not idx:
            continue
        dr = max(abs(our_rref[i] - model_rref[i]) for i in idx)
        du = max(abs(our_u[i] - model_u[i]) for i in idx)
        print("  полка %.1f-%.1f с: max|Δr_эт|=%.4f °/с, max|Δu|=%.4f °"
              % (w[0], w[1], dr, du))

    prev = None
    transitions = []
    for r in ours:
        if r["state"] != prev:
            prev = r["state"]
            transitions.append((r["t"], r["state"], r["level"]))
    print("  переходы (t_ms, state, level):")
    for tt, st, lv in transitions:
        print("    %6u  %-7s %s" % (tt, st, lv))

    levels = {}
    for r in ours:
        if r["level"] != "NONE":
            levels[r["level"]] = levels.get(r["level"], 0) + 1
    print("  шагов с уровнем:", levels if levels else "нет")

    if model and len(model[0]) >= 11:
        phase_png = os.path.join(os.path.dirname(os.path.abspath(out_png)),
                                 "simintech_phase.png")
        plot_phase(model, t, phase_png)

    return plot(t, our_delta, our_rref, our_rmeas, our_e, our_u, ours,
                model_delta_deg, model_rref, model_rmeas, model_e, model_u,
                out_png)


def plot_phase(model, t, out_png):
    """Фазовый портрет X–Y, как в блоке PhaseGraphic_0 модели.

    Точная кривая модели — колонки x_m, y_m (выход Macro_4).
    Пунктиром — траектория, восстановленная по сигналам, которые видит
    прошивка: psi = ∫ r_изм dt, X = ∫ v_изм cos psi dt, Y = ∫ v_изм sin psi dt.
    """
    mx = [m[9] for m in model]
    my = [m[10] for m in model]

    psi = 0.0
    rx = 0.0
    ry = 0.0
    xs = [0.0]
    ys = [0.0]
    for i in range(1, len(model)):
        dt = (model[i][0] - model[i - 1][0]) / 1000.0
        r_mid = 0.5 * (model[i][6] + model[i - 1][6])
        v_mid = 0.5 * (model[i][3] + model[i - 1][3])
        psi_mid = psi + 0.5 * r_mid * dt
        psi += r_mid * dt
        rx += v_mid * math.cos(psi_mid) * dt
        ry += v_mid * math.sin(psi_mid) * dt
        xs.append(rx)
        ys.append(ry)

    max_dy = max(abs(a - b) for a, b in zip(ys, my))
    print("Фазовый портрет (PhaseGraphic_0):")
    print("  модель Macro_4:  X(30) = %.2f м, Y(30) = %.3f м, Ymax = %.3f м"
          % (mx[-1], my[-1], max(my)))
    print("  по датчикам:     X(30) = %.2f м, Y(30) = %.3f м, max|ΔY| = %.3f м"
          % (xs[-1], ys[-1], max_dy))
    print("  X по v_meas длиннее в %.3f раза (датчик DF11 модели завышает v)"
          % (xs[-1] / mx[-1] if mx[-1] else 0.0))

    fig, axes = plt.subplots(2, 1, figsize=(13, 10))
    fig.suptitle("Фазовый портрет X–Y, как в блоке PhaseGraphic_0", fontsize=12)

    axes[0].plot(mx, my, lw=1.6, label="модель: Macro_4 X–Y (PhaseGraphic_0)")
    axes[0].plot(xs, ys, "--", lw=1.2,
                 label="по датчикам: ∫v_meas, r_изм")
    axes[0].plot([mx[0]], [my[0]], "go", ms=6, label="старт")
    axes[0].plot([mx[-1]], [my[-1]], "ro", ms=6, label="финиш (30 с)")
    axes[0].set_xlabel("X, м")
    axes[0].set_ylabel("Y, м")
    axes[0].legend(loc="upper left", fontsize=8)
    axes[0].grid(True, alpha=0.3)

    axes[1].plot(t, my, lw=1.6, label="модель Y(t)")
    axes[1].plot(t, ys, "--", lw=1.2, label="по датчикам Y(t)")
    axes[1].set_xlabel("время, с")
    axes[1].set_ylabel("Y, м")
    axes[1].legend(loc="upper left", fontsize=8)
    axes[1].grid(True, alpha=0.3)

    fig.tight_layout(rect=[0, 0, 1, 0.97])
    os.makedirs(os.path.dirname(out_png), exist_ok=True)
    fig.savefig(out_png, dpi=110)
    print("  график сохранён: %s" % out_png)
    return 0


def plot(t, our_delta, our_rref, our_rmeas, our_e, our_u, ours,
         model_delta_deg, model_rref, model_rmeas, model_e, model_u, out_png):
    fig, axes = plt.subplots(6, 1, figsize=(13, 16), sharex=True)
    fig.suptitle("Сверка с SimInTech: %s" % os.path.basename(out_png), fontsize=12)

    axes[0].plot(t, model_delta_deg, label="модель δ_f (руль, °)", lw=1.5)
    axes[0].plot(t, our_delta, "--", label="наша δ (вход)", lw=1.0)
    axes[0].set_ylabel("δ, °")
    axes[0].legend(loc="upper right", fontsize=8)
    axes[0].grid(True, alpha=0.3)

    axes[1].plot(t, model_rref, label="модель r_эт", lw=1.5)
    axes[1].plot(t, our_rref, "--", label="наш r_эт", lw=1.0)
    axes[1].set_ylabel("r_эт, °/с")
    axes[1].legend(loc="upper right", fontsize=8)
    axes[1].grid(True, alpha=0.3)

    axes[2].plot(t, model_rmeas, label="модель r_изм (SMI700)", lw=1.5)
    axes[2].plot(t, our_rmeas, "--", label="наш r_изм (вход)", lw=1.0)
    axes[2].set_ylabel("r_изм, °/с")
    axes[2].legend(loc="upper right", fontsize=8)
    axes[2].grid(True, alpha=0.3)

    axes[3].plot(t, model_e, label="модель e", lw=1.5)
    axes[3].plot(t, our_e, "--", label="наш e", lw=1.0)
    axes[3].axhline(0.698, color="r", lw=0.7, ls=":")
    axes[3].axhline(-0.698, color="r", lw=0.7, ls=":")
    axes[3].set_ylabel("e, °/с")
    axes[3].legend(loc="upper right", fontsize=8)
    axes[3].grid(True, alpha=0.3)

    axes[4].plot(t, model_u, label="модель u (ПИД)", lw=1.5)
    axes[4].plot(t, our_u, "--", label="наш u", lw=1.0)
    axes[4].set_ylabel("u, °")
    axes[4].legend(loc="upper right", fontsize=8)
    axes[4].grid(True, alpha=0.3)

    state_codes = {"INIT": 0, "MONITOR": 1, "TRACK": 2, "SETTLE": 3, "FAULT": 4}
    axes[5].step(t, [state_codes.get(r["state"], 0) for r in ours],
                 where="post", label="состояние автомата")
    axes[5].set_yticks(list(state_codes.values()))
    axes[5].set_yticklabels(list(state_codes.keys()), fontsize=8)
    axes[5].set_ylabel("состояние")
    axes[5].set_xlabel("время, с")
    axes[5].grid(True, alpha=0.3)

    fig.tight_layout(rect=[0, 0, 1, 0.98])
    os.makedirs(os.path.dirname(out_png), exist_ok=True)
    fig.savefig(out_png, dpi=110)
    print("  график сохранён: %s" % out_png)
    return 0


if __name__ == "__main__":
    sys.exit(main())
