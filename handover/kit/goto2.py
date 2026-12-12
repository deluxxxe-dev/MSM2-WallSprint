# Closed-loop walk to (x, z) on the street using the WS log position and camera mouse turns.
# usage: python goto.py LOGDIR X,Z [X,Z ...] [tol=M]
import glob, math, os, re, subprocess, sys, time
S = os.path.dirname(os.path.abspath(__file__)).replace(chr(92), '/')
logdir = sys.argv[1]; tol = 1.5
pts = []
for a in sys.argv[2:]:
    if a.startswith('tol='): tol = float(a[4:])
    else: x, z = a.split(','); pts.append((float(x), float(z)))
L = max(glob.glob(os.path.join(logdir, '*.log')), key=os.path.getmtime)
rx = re.compile(rb'position=\(([-\d.]+),([-\d.]+),([-\d.]+)\)')

def pos():
    with open(L, 'rb') as f:
        f.seek(max(0, os.path.getsize(L) - 200000)); m = rx.findall(f.read())
    return tuple(float(v) for v in m[-1]) if m else None

def kb(*a):
    subprocess.run(['bash', S.replace('\\', '/') + '/kb.sh', *a], capture_output=True)

def wrap(a):
    while a > math.pi: a -= 2 * math.pi
    while a < -math.pi: a += 2 * math.pi
    return a

MICKEYS_PER_RAD = 100 / math.radians(11.0)   # runtime: 100 mickeys (move:10,0,10) turned the facing +11 deg in atan2(z,x)
sign = 1
wp = 0; stuck = 0
def alive():
    if max(glob.glob(os.path.join(logdir, '*.log')), key=os.path.getmtime) != L or time.time() - os.path.getmtime(L) > 15:
        print('STOP: the game log changed or went quiet', flush=True); sys.exit(8)

for it in range(160):
    alive()
    tx, tz = pts[wp]
    p0 = pos(); dist = math.hypot(tx - p0[0], tz - p0[2])
    if dist < (tol if wp == len(pts) - 1 else 3.0):
        print('reached', wp, p0, flush=True); wp += 1
        if wp == len(pts): sys.exit(0)
        continue
    kb('down:W', 'wait:%d' % (2300 if dist > 16 else 1100 if dist > 6 else 450), 'up:W', 'wait:650')
    p1 = pos(); dx, dz = p1[0] - p0[0], p1[2] - p0[2]
    if math.hypot(dx, dz) < 0.3:
        stuck += 1; side = 'D' if stuck % 2 else 'A'; back = min(400 + 300 * stuck, 1600)
        kb('down:S', 'wait:%d' % back, 'up:S', 'wait:200', 'down:' + side, 'wait:%d' % (back + 300), 'up:' + side, 'wait:400')
        print('stuck', stuck, side, 'now', pos(), flush=True); continue
    err = wrap(math.atan2(tz - p1[2], tx - p1[0]) - math.atan2(dz, dx))
    if abs(err) < 0.15: continue
    if sign is None:   # calibrate: a +units turn changes the heading by sign*angle
        u = 10; kb('move:%d,0,10' % u, 'wait:300', 'down:W', 'wait:500', 'up:W', 'wait:350')
        p2 = pos(); h1 = math.atan2(dz, dx); h2 = math.atan2(p2[2] - p1[2], p2[0] - p1[0])
        sign = 1 if wrap(h2 - h1) > 0 else -1
        print('calibrated sign', sign, 'turn_deg', math.degrees(wrap(h2 - h1)), flush=True); continue
    u = int(round(max(-60, min(60, 0.8 * sign * err * MICKEYS_PER_RAD / 10))))   # steps of 10 mickeys
    print('it', it, 'wp', wp, 'p', tuple(round(v,1) for v in p1), 'err_deg', round(math.degrees(err)), 'u', u, flush=True)
    if u: kb('move:%d,0,%d' % (10 if u > 0 else -10, abs(u)), 'wait:250')
print('gave up', pos()); sys.exit(1)
