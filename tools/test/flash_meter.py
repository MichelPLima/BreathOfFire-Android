#!/usr/bin/env python3
"""flash_meter.py LOG... : count the flashes in BOF_FLASH_LOG files (src/bof_flash.c).

A flash is WCAG 2's general flash: a pair of opposing changes in relative luminance of 0.10 or more, the darker
side below 0.80. Per 16 x 16 cell, the turning points of its luminance that lie 0.10 apart are its transitions.
Saturated red is counted the same way on (R - G - B). A frame's area is the share of the 224 cells with more
than SIX transitions (three flashes) in the 60 frames up to it; WCAG allows that in up to a quarter of the
central field, so "over" lists the frames above 25%. Prints per log: frames, dimmed frames, frames over, the
largest area, and the most flashes a second seen in a quarter of the picture.
This is a development measure, not a certified test."""
import sys
import numpy as np

REC = 2 + 224 * 3


def transitions(v, step=0.10, dark=0.80):
    """v: frames x cells. Marks where a cell completes a change of `step` against its last turning point."""
    n, m = v.shape
    out = np.zeros((n, m), bool)
    lo, hi, way = v[0].copy(), v[0].copy(), np.zeros(m, int)
    for t in range(1, n):
        x = v[t]
        lo, hi = np.minimum(lo, x), np.maximum(hi, x)
        up = (x - lo >= step) & (lo < dark) & (way != 1)
        down = (hi - x >= step) & (x < dark) & (way != -1)
        out[t] = up | down
        way = np.where(up, 1, np.where(down, -1, way))
        lo = np.where(up | (way == -1) & (x <= lo) | down, x, lo)
        hi = np.where(down | (way == 1) & (x >= hi) | up, x, hi)
    return out


def load(path):
    a = np.fromfile(path, '<u2')
    a = a[:len(a) // REC * REC].reshape(-1, REC)
    return a[:, 0], a[:, 1], a[:, 2:].reshape(-1, 224, 3) / 65535.0


def measure(path):
    frame, dim, rgb = load(path)
    lum = rgb @ np.array([0.2126, 0.7152, 0.0722])
    red = np.maximum(rgb[..., 0] - rgb[..., 1] - rgb[..., 2], 0)
    best = None
    for v in (lum, red):
        c = np.cumsum(transitions(v), 0)
        w = c - np.vstack([np.zeros((min(60, len(c)), 224), int), c[:-60]])[:len(c)]
        area = (w > 6).mean(1)
        rate = np.sort(w, 1)[:, 224 - 56] / 2
        best = (area, rate) if best is None else (np.maximum(best[0], area), np.maximum(best[1], rate))
    return frame, dim, lum, best[0], best[1]


if __name__ == '__main__':
    for p in sys.argv[1:]:
        f, d, _, area, rate = measure(p)
        print(f'{p}: {len(f)} frames, {(d < 15).sum()} dimmed, {(area > .25).sum()} over, '
              f'area {area.max():.0%}, {rate.max():.1f} flashes/s')
