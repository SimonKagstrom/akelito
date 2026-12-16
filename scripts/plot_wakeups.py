#!/usr/bin/env python3
"""
Plot the watch's wakeups per hour (the QR code text) as bars on a log scale.

The 24 counts, from 00:00 to 23:00, as arguments or on stdin (whitespace separated):

    plot_wakeups.py 21 21 21 ... 22
    plot_wakeups.py -o day.png < qr.txt
"""

import argparse
import sys

import matplotlib.pyplot as plt
from matplotlib.ticker import FuncFormatter, LogLocator, NullLocator

SERIES = "#257de0"
TEXT_PRIMARY = "#191919"
TEXT_SECONDARY = "#666666"
GRID = "#e5e5e5"

# Measured on the watch (2026-12), for reading the bars
REFERENCES = [
    (38500, "advertising, 1285 ms"),
    (14400, "connected, idle"),
    (21, "night mode"),
]


def main():
    parser = argparse.ArgumentParser(description=__doc__.strip().splitlines()[0])
    parser.add_argument("counts", nargs="*", type=int, help="24 counts, 00:00 first")
    parser.add_argument("-o", "--output", help="save to this file instead of showing it")
    parser.add_argument("-t", "--title", default="Wakeups per hour")
    args = parser.parse_args()

    counts = args.counts or [int(word) for word in sys.stdin.read().split()]
    if len(counts) != 24:
        parser.error(f"expected 24 counts, got {len(counts)}")

    fig, ax = plt.subplots(figsize=(9, 4.5), dpi=150)
    fig.patch.set_facecolor("white")

    # A log scale can't show 0, so empty hours (not collected yet) are left out
    hours = [hour for hour, count in enumerate(counts) if count > 0]
    ax.bar(hours, [counts[hour] for hour in hours], width=0.8, color=SERIES, zorder=2)

    ax.set_yscale("log")
    # Just above the highest bar, and the highest reference line, so the top has its numbers
    ax.set_ylim(10, max(max(counts), REFERENCES[0][0]) * 1.6)
    # 1, 2 and 5 in each decade, e.g. 10,000, 20,000 and 50,000
    ax.yaxis.set_major_locator(LogLocator(base=10, subs=(1.0, 2.0, 5.0)))
    ax.yaxis.set_major_formatter(FuncFormatter(lambda value, _: f"{value:,.0f}"))
    ax.yaxis.set_minor_locator(NullLocator())

    for value, label in REFERENCES:
        ax.axhline(value, color=TEXT_SECONDARY, linewidth=1, linestyle=(0, (4, 3)), zorder=3)
        ax.text(23.6, value * 1.15, label, color=TEXT_SECONDARY, fontsize=8, ha="right",
                va="bottom", zorder=4)

    ax.set_xlim(-0.6, 23.6)
    ax.set_xticks(range(0, 24, 2))
    ax.set_xticklabels([f"{hour:02d}" for hour in range(0, 24, 2)])
    ax.set_xlabel("Hour (local time)", color=TEXT_SECONDARY)
    ax.set_ylabel("Wakeups (log scale)", color=TEXT_SECONDARY)
    ax.set_title(args.title, color=TEXT_PRIMARY, loc="left", fontsize=12)

    ax.grid(axis="y", which="major", color=GRID, linewidth=0.8, zorder=0)
    ax.tick_params(colors=TEXT_SECONDARY, labelsize=9)
    for side in ("top", "right", "left"):
        ax.spines[side].set_visible(False)
    ax.spines["bottom"].set_color(TEXT_SECONDARY)

    fig.tight_layout()
    if args.output:
        fig.savefig(args.output)
    else:
        plt.show()


if __name__ == "__main__":
    main()
