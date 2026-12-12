# Turn the camera so the hero's facing points along heading_deg (atan2(z,x) degrees), using Actor Forward from the log.
import glob, math, os, re, subprocess, sys
S = os.path.dirname(os.path.abspath(__file__)); logdir, target = sys.argv[1], math.radians(float(sys.argv[2]))
L = max(glob.glob(os.path.join(logdir, '*.log')), key=os.path.getmtime)
def fwd():
    with open(L, 'rb') as f:
        f.seek(max(0, os.path.getsize(L) - 300000)); m = re.findall(rb'Forward=\(([-\d.]+),([-\d.]+),([-\d.]+)\)', f.read())
    return [float(v) for v in m[-1]]
def kb(*a): subprocess.run(['bash', S.replace(chr(92), '/') + '/kb.sh', *a], capture_output=True)
for it in range(4):
    f = fwd(); err = math.atan2(math.sin(target - math.atan2(f[2], f[0])), math.cos(target - math.atan2(f[2], f[0])))
    print('facing_deg', round(math.degrees(math.atan2(f[2], f[0]))), 'err_deg', round(math.degrees(err)), flush=True)
    if abs(err) < math.radians(8): break
    n = int(round(abs(err) * (100 / math.radians(11.0)) / 10))
    kb('move:%d,0,%d' % (10 if err > 0 else -10, n), 'wait:300', 'down:W', 'wait:250', 'up:W', 'wait:900')
