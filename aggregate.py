#!/usr/bin/env python3
"""
aggregate.py

Reads a results CSV produced by the benchmarks and prints a comparison table
sorted by p50 latency (fastest first). Also flags the ratio to the best row
so you can eyeball how many x slower each mechanism is.

Usage:
    python3 aggregate.py results.csv
"""

import csv
import sys


def fmt_ns(ns):
    ns = float(ns)
    if ns >= 1e6:
        return f"{ns/1e6:7.2f} ms"
    if ns >= 1e3:
        return f"{ns/1e3:7.2f} us"
    return f"{ns:7.1f} ns"


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "results.csv"
    rows = []
    with open(path) as f:
        for r in csv.DictReader(f):
            rows.append(r)
    if not rows:
        print(f"no rows in {path}")
        return

    rows.sort(key=lambda r: float(r["p50_ns"]))
    best_p50 = float(rows[0]["p50_ns"])

    print()
    header = (
        f"{'label':<24} "
        f"{'throughput':>14}  "
        f"{'p50':>10}  "
        f"{'p99':>10}  "
        f"{'p99.9':>10}  "
        f"{'max':>10}  "
        f"{'p50 ratio':>10}"
    )
    print(header)
    print("-" * len(header))
    for r in rows:
        p50 = float(r["p50_ns"])
        ratio = p50 / best_p50 if best_p50 > 0 else 0
        print(
            f"{r['label']:<24} "
            f"{float(r['throughput_mmsg_per_s']):8.3f} Mmsg/s  "
            f"{fmt_ns(r['p50_ns']):>10}  "
            f"{fmt_ns(r['p99_ns']):>10}  "
            f"{fmt_ns(r['p999_ns']):>10}  "
            f"{fmt_ns(r['max_ns']):>10}  "
            f"{ratio:8.2f}x"
        )
    print()


if __name__ == "__main__":
    main()
