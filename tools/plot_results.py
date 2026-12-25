"""Будує SVG-графіки з results/measurements.csv. Сторонні бібліотеки не потрібні.

Запуск із кореня проєкту:  python tools/plot_results.py
"""
import csv
from pathlib import Path

RESULTS = Path(__file__).resolve().parent.parent / "results"
W, H = 860, 460
LEFT, RIGHT, TOP, BOTTOM = 80, 40, 100, 70
INK, MUTED, GRID, AXIS = "#191919", "#666666", "#e7e7e7", "#c2c2c2"
BLUE, ORANGE = "#257de0", "#f47230"
RAW_TICKS = [0, 512, 1024, 1536, 2048, 2560, 3072, 3584, 4095]


def fmt(v):
    return f"{v:g}".replace("-", "−")


def chart(name, title, subtitle, series, y_ticks, y_unit, labels=()):
    """series: [(назва, колір, [(raw, y), ...])]; labels: [(raw, y, текст, dx, dy, anchor)]."""
    y0, y1 = y_ticks[0], y_ticks[-1]

    def px(raw):
        return LEFT + raw / 4095 * (W - LEFT - RIGHT)

    def py(y):
        return TOP + (y1 - y) / (y1 - y0) * (H - TOP - BOTTOM)

    def text(x, y, s, size=13, color=MUTED, anchor="start", weight=400):
        return (f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" fill="{color}" '
                f'text-anchor="{anchor}" font-weight="{weight}">{s}</text>')

    out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" '
           f'font-family="system-ui, Segoe UI, Arial, sans-serif" role="img" aria-label="{title}">',
           f'<rect width="{W}" height="{H}" fill="#ffffff"/>',
           text(LEFT, 32, title, 18, INK, weight=600), text(LEFT, 54, subtitle)]

    for t in y_ticks:
        color = AXIS if t == 0 else GRID
        out.append(f'<path d="M{LEFT} {py(t):.1f}H{W - RIGHT}" stroke="{color}" fill="none"/>')
        out.append(text(LEFT - 10, py(t) + 4, fmt(t), 12, anchor="end"))
    for t in RAW_TICKS:
        out.append(text(px(t), H - BOTTOM + 22, str(t), 12, anchor="middle"))
    out.append(text((LEFT + W - RIGHT) / 2, H - 16, "RAW", anchor="middle"))
    out.append(text(LEFT - 10, TOP - 14, y_unit, 12, anchor="end"))

    if len(series) > 1:
        x = LEFT
        for label, color, _ in series:
            out.append(f'<path d="M{x} 74H{x + 22}" stroke="{color}" stroke-width="2"/>')
            out.append(text(x + 30, 78, label, color=INK))
            x += 230

    for _, color, pts in series:
        d = "M" + "L".join(f"{px(r):.1f} {py(y):.1f}" for r, y in pts)
        out.append(f'<path d="{d}" fill="none" stroke="{color}" stroke-width="2" '
                   'stroke-linejoin="round" stroke-linecap="round"/>')
    for raw, y, s, dx, dy, anchor in labels:
        out.append(f'<circle cx="{px(raw):.1f}" cy="{py(y):.1f}" r="4.5" fill="{INK}" '
                   'stroke="#ffffff" stroke-width="2"/>')
        out.append(text(px(raw) + dx, py(y) + dy, s, 13, INK, anchor, 600))
    out.append("</svg>")
    (RESULTS / name).write_text("\n".join(out), encoding="utf-8")


def main():
    with open(RESULTS / "measurements.csv", encoding="utf-8") as f:
        rows = [(int(r["raw"]), float(r["u_manual_mv"]), int(r["u_cali_mv"]),
                 float(r["error_pct"]) if r["error_pct"] else None) for r in csv.DictReader(f)]

    # Перевірка, що дані в CSV узгоджені з формулами прошивки.
    for raw, manual, cali, err in rows:
        assert abs(raw * 3300 / 4095 - manual) < 0.06, raw
        if err is not None:
            assert abs(abs(raw * 3300 / 4095 - cali) / cali * 100 - err) < 0.006, raw

    last = rows[-1]
    chart("voltage.svg", "Напруга за формулою і за калібруванням", "Залежність від RAW",
          [("U_manual (формула)", BLUE, [(r[0], r[1]) for r in rows]),
           ("U_cali (калібрована)", ORANGE, [(r[0], r[2]) for r in rows])],
          [0, 500, 1000, 1500, 2000, 2500, 3000, 3500], "мВ",
          [(last[0], last[1], f"{last[1]:.0f} мВ", -10, -8, "end"),
           (last[0], last[2], f"{last[2]} мВ", 0, 26, "end")])

    diff = [(r[0], r[2] - r[1]) for r in rows]
    top = max(diff, key=lambda p: p[1])
    chart("difference.svg", "Нелінійність АЦП: U_cali − U_manual",
          "Якби АЦП був лінійним, це була б пряма",
          [("Різниця", BLUE, diff)], [-200, -150, -100, -50, 0, 50], "мВ",
          [(*top, f"+{top[1]:.0f} мВ", 0, -12, "middle"),
           (*diff[-1], f"−{abs(diff[-1][1]):.0f} мВ", -12, 4, "end")])

    # Нижче 100 мВ відносна похибка стрибає через ділення на майже нуль.
    err = [(r[0], r[3]) for r in rows if r[2] >= 100]
    low = min(err, key=lambda p: p[1])
    chart("error.svg", "Похибка між U_manual і U_cali", "Лише точки, де U_cali не менша за 100 мВ",
          [("Error", BLUE, err)], [0, 2, 4, 6, 8], "%",
          [(*low, f"{low[1]:.2f} %", 0, -34, "middle"),
           (*err[-1], f"{err[-1][1]:.2f} %", -12, 4, "end")])

    print(f"rows={len(rows)}  max diff={top}  end diff={diff[-1]}  min error={low}")
    for r, d in diff:
        if r in (156, 531, 1039, 1433, 2030, 2480, 3145, 3175, 3410, 3668, 3910):
            print(r, round(d, 1))


if __name__ == "__main__":
    main()
