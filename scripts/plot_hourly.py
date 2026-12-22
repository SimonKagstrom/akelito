#!/usr/bin/env python3
"""
Plot one of the watch's hourly histograms (the QR code text) as bars on a log scale.

The 24 counts, from 00:00 to 23:00, as arguments or on stdin (whitespace separated):

    plot_hourly.py 21 21 21 ... 22
    plot_hourly.py -o day.png < qr.txt
    plot_hourly.py -k seconds -t "Seconds armed per hour" < qr.txt
"""

import argparse
import math
import sys

import matplotlib.pyplot as plt
from matplotlib.ticker import FuncFormatter, LogLocator, NullLocator

SERIES = "#257de0"
TEXT_PRIMARY = "#191919"
TEXT_SECONDARY = "#666666"
GRID = "#e5e5e5"

# The default title, the y axis label, and reference lines (highest first) for reading the bars
KINDS = {
    "wakeups": (
        "Wakeups per hour",
        "Wakeups",
        # Measured on the watch (2026-12)
        [
            (38500, "advertising, 1285 ms"),
            (14400, "connected, idle"),
            (21, "night mode"),
        ],
    ),
    "seconds": ("Seconds per hour", "Seconds", [(3600, "the whole hour")]),
}


def Short(count):
    """E.g. 21, 950, 3.3k and 39k"""
    if count < 1000:
        return str(count)
    if count < 10000:
        return f"{count / 1000:.1f}k"

    return f"{count / 1000:.0f}k"


def main():
    parser = argparse.ArgumentParser(description=__doc__.strip().splitlines()[0])
    parser.add_argument("counts", nargs="*", type=int, help="24 counts, 00:00 first")
    parser.add_argument("-o", "--output", help="save to this file instead of showing it")
    parser.add_argument("-k", "--kind", choices=KINDS, default="wakeups",
                        help="what is counted (default: %(default)s)")
    parser.add_argument("-t", "--title", help="default: from the kind")
    args = parser.parse_args()

    title, unit, references = KINDS[args.kind]
    counts = args.counts or [int(word) for word in sys.stdin.read().split()]
    if len(counts) != 24:
        parser.error(f"expected 24 counts, got {len(counts)}")

    fig, ax = plt.subplots(figsize=(9, 4.5), dpi=150)
    fig.patch.set_facecolor("white")

    # A log scale can't show 0, so empty hours (not collected yet) are left out
    hours = [hour for hour, count in enumerate(counts) if count > 0]
    ax.bar(hours, [counts[hour] for hour in hours], width=0.8, color=SERIES, zorder=2)

    # The count above each bar, short enough to fit its width
    for hour in hours:
        # On white, so that the reference lines pass behind it
        ax.text(hour, counts[hour] * 1.08, Short(counts[hour]), color=TEXT_PRIMARY, fontsize=7,
                ha="center", va="bottom", zorder=5,
                bbox={"facecolor": "white", "edgecolor": "none", "pad": 0.5})

    ax.set_yscale("log")
    # From the decade of the lowest bar, to just above the highest bar and reference line, so the
    # top has its numbers
    lowest = min((count for count in counts if count > 0), default=10)
    ax.set_ylim(10 ** math.floor(math.log10(min(lowest, 10))),
                max(max(counts), references[0][0]) * 1.6)
    # 1, 2 and 5 in each decade, e.g. 10,000, 20,000 and 50,000
    ax.yaxis.set_major_locator(LogLocator(base=10, subs=(1.0, 2.0, 5.0)))
    ax.yaxis.set_major_formatter(FuncFormatter(lambda value, _: f"{value:,.0f}"))
    ax.yaxis.set_minor_locator(NullLocator())

    for value, label in references:
        ax.axhline(value, color=TEXT_SECONDARY, linewidth=1, linestyle=(0, (4, 3)), zorder=3)
        # In the right margin, clear of the bars and their counts
        ax.text(23.9, value, label, color=TEXT_SECONDARY, fontsize=8, ha="left", va="center",
                clip_on=False)

    ax.set_xlim(-0.6, 23.6)
    ax.set_xticks(range(0, 24, 2))
    ax.set_xticklabels([f"{hour:02d}" for hour in range(0, 24, 2)])
    ax.set_xlabel("Hour (local time)", color=TEXT_SECONDARY)
    ax.set_ylabel(f"{unit} (log scale)", color=TEXT_SECONDARY)
    ax.set_title(args.title or title, color=TEXT_PRIMARY, loc="left", fontsize=12)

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
