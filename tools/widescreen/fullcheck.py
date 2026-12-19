"""fullcheck.py DIR : tile check keyed by map + 4:3 stretches, for a whole-playtest replay.
DIR holds ws-N.txt (cam_x cam_y side active map bright), ws-N.tiles and log (BOF_WS_LOG=2)."""
import bisect, glob, os, re, struct, sys
from collections import defaultdict

d = sys.argv[1]
mapof = {}
for p in glob.glob(os.path.join(d, 'ws-*.txt')):
    n = int(os.path.basename(p)[3:-4])
    parts = open(p).read().split()
    if len(parts) >= 5: mapof[n] = parts[4]

nat = defaultdict(list); mar = defaultdict(list)
for p in glob.glob(os.path.join(d, 'ws-*.tiles')):
    n = int(os.path.basename(p)[3:-6]); m = mapof.get(n, '?')
    for tx, ty, e, fl in struct.iter_unpack('<hhHB', open(p, 'rb').read()):
        (nat if fl & 2 else mar)[(m, fl & 1, tx, ty)].append((n, e))
for v in nat.values(): v.sort()
seen = {k: {e for _, e in v} for k, v in nat.items()}
checked = wrong = 0; bad = defaultdict(int); ex = {}
for k, ms in mar.items():
    ns = nat.get(k)
    if not ns: continue
    fr = [f for f, _ in ns]
    for f, e in ms:
        i = bisect.bisect(fr, f)
        c = [ns[j][1] for j in (i - 1, i) if 0 <= j < len(ns)]
        checked += 1
        if all(x != e for x in c) and e not in seen[k]:
            wrong += 1; bad[k] += 1; ex.setdefault(k, (f, e, c))
print(f'TILES checked {checked} side sightings, wrong {wrong}, cells {len(bad)}, maps {len({k[0] for k in nat})}')
for k in sorted(bad, key=lambda k: -bad[k])[:10]:
    f, e, c = ex[k]; print(f'  map {k[0]} L{k[1]} ({k[2]},{k[3]}) x{bad[k]} first frame {f} side {e:04X} native {[hex(x) for x in c]}')

rx = re.compile(r'f=(\d+) map=(\w+) world=(\d) cam=(-?\d+),(-?\d+) miss=(\d+)/(\d+).*active=(\d).*ini=(\w+)')
rows = [rx.search(l) for l in open(os.path.join(d, 'log'), errors='replace') if '[bof_ws]' in l]
rows = [r.groups() for r in rows if r]
runs = []; cur = None
for f, m, w, cx, cy, miss, tot, act, ini in rows:
    stuck = act == '0' and ini == '0F'
    key = (m, cx + ',' + cy, miss) if stuck else None
    if stuck and cur and cur[0] == m:
        cur[2] += 1; cur[3].add(key[1]); cur[4].add(int(miss))
    else:
        if cur: runs.append(cur)
        cur = [m, int(f), 1, {key[1]}, {int(miss)}] if stuck else None
if cur: runs.append(cur)
runs = [r for r in runs if r[2] > 10]
kinds = defaultdict(lambda: [0, 0])
for m, f, n, cams, misses in runs:
    kind = 'battle' if '3840,12032' in cams else ('menu/other (miss 40)' if min(misses) >= 40 else 'FIELD AT 4:3?')
    kinds[kind][0] += 1; kinds[kind][1] += n
print('4:3 STRETCHES >10 frames at full brightness:', {k: f'{v[0]} stretches, {v[1]} frames' for k, v in kinds.items()})
for m, f, n, cams, misses in runs:
    if '3840,12032' not in cams and min(misses) < 40:
        print(f'  map {m} from f={f} for {n} frames, cams {sorted(cams)[:3]}, misses {sorted(misses)[:6]}')
