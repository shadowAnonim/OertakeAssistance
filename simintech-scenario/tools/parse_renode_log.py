#!/usr/bin/env python3
"""Разбор UART-лога прошивки из Renode → CSV (папка simintech-scenario).

Берёт лог, снятый с USART1 эмулятора (tools/capture_renode_uart.ps1), находит
строки журнала алгоритма

    A t=7230 d=2.100 rref=0.760 rmeas=0.740 e=0.020 u=1.769 st=TRACK lv=NONE

и пишет CSV в формате dump_profile (градусы, °/с):

    t_ms,delta_deg,r_ref_deg_s,r_meas_deg_s,e_deg_s,u_deg,state,level,log_t_ms

Результирующая кривая — те же данные в градусах, что печатает dump_profile.
Строка INIT (печатается в app_init до первого шага) пропускается. Каждой
оставшейся строке присваивается время профиля: шаг k профиля = 10k мс; время
из лога сохраняется в колонке log_t_ms (в Renode SysTick отстаёт от модельного,
поэтому сетку берём от профиля).
"""

import os
import re
import sys

LINE_RE = re.compile(
    r"^A t=(\d+) d=(-?[\d.]+) rref=(-?[\d.]+) rmeas=(-?[\d.]+) "
    r"e=(-?[\d.]+) u=(-?[\d.]+) st=(\w+) lv=(\w+)")

MAX_ROWS = 3001


def main():
    if len(sys.argv) < 3:
        print("usage: parse_renode_log.py <uart.log> <out.csv>")
        return 1

    src, dst = sys.argv[1], sys.argv[2]
    if not os.path.exists(src):
        print("FAIL: нет файла %s" % src, file=sys.stderr)
        return 1

    rows = []
    with open(src, encoding="utf-8", errors="replace") as handle:
        for line in handle:
            line = line.strip()
            m = LINE_RE.match(line)
            if not m:
                continue
            if m.group(7) == "INIT":
                continue
            rows.append(m.groups())

    if len(rows) < MAX_ROWS:
        print("FAIL: строк журнала %u, нужно минимум %u"
              % (len(rows), MAX_ROWS), file=sys.stderr)
        return 1

    rows = rows[:MAX_ROWS]

    os.makedirs(os.path.dirname(os.path.abspath(dst)), exist_ok=True)
    with open(dst, "w", encoding="utf-8", newline="\n") as handle:
        handle.write("t_ms,delta_deg,r_ref_deg_s,r_meas_deg_s,e_deg_s,u_deg,"
                     "state,level,log_t_ms\n")
        for k, r in enumerate(rows):
            log_t, d, rref, rmeas, e, u, st, lv = r
            handle.write("%u,%s,%s,%s,%s,%s,%s,%s,%s\n"
                         % (k * 10, d, rref, rmeas, e, u, st, lv, log_t))

    print("parse_renode_log: строк %u -> %s" % (len(rows), dst))
    return 0


if __name__ == "__main__":
    sys.exit(main())
