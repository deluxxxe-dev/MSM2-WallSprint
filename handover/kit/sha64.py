import sys,hashlib
src=open(__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'xr.py')).read().split("X={}")[0]
exec(src)
for a in sys.argv[1:]:
    r=int(a,16); i=bisect.bisect_right(B,r)-1; b=tx[r-t[1]:r-t[1]+64]; print(a,'func start',hex(F[i][0]),hashlib.sha256(b).hexdigest())
