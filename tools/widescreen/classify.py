"""classify.py OUT... : sort the frames capture.sh wrote into
field (widened), battle (blurred sides), 4:3 with black sides while the
picture is bright (worth a look: a field that failed to widen, or a screen
the policy does not know), and dark. Prints a few frame numbers of the third kind."""
import glob, os, sys
import numpy as np
from PIL import Image

for d in sys.argv[1:]:
    c = {'field': 0, 'battle': 0, 'black_bright': 0, 'dark': 0}; ex = []
    for p in sorted(glob.glob(os.path.join(d, 'ws-*.ppm')), key=lambda p: int(p.split('-')[-1][:-4])):
        n = int(p.split('-')[-1][:-4]); t = open(p[:-4] + '.txt').read().split()
        a = np.asarray(Image.open(p)).astype(int); s = (a.shape[1] - 256) // 2
        cen = a[:140, s:s + 256].mean(); side = a[:140, :s].mean() if s else 0
        if t[3] == '1': c['field'] += 1
        elif side > 2: c['battle'] += 1
        elif cen > 20: c['black_bright'] += 1; ex.append((n, t[4]))
        else: c['dark'] += 1
    print(os.path.basename(d.rstrip('/\\')), c, 'look at:', ex[:4])
