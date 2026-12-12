import sys,io,contextlib
src=open(__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'gp.py')).read().split("hits={}")[0]
with contextlib.redirect_stdout(io.StringIO()): exec(src)
def rva(off):
    for s in S:
        if s[3]<=off<s[3]+s[4]: return off-s[3]+s[1]
X={}
for m in re.finditer(rb'[\x48\x4c]\x8d[\x05\x0d\x15\x1d\x25\x2d\x35\x3d]',tx,re.S):
    p=m.end()
    if p+4<=len(tx): X.setdefault(t[1]+p+4+struct.unpack_from('<i',tx,p)[0],[]).append(t[1]+m.start())
fn0=lambda v:F[bisect.bisect_right(B,v)-1][0]
for q in sys.argv[1:]:
    if q.startswith('call:'):   # direct callers of a function
        T=int(q[5:],16); c=[]
        for m in re.finditer(b'\xe8',tx):
            p=m.end()
            if p+4<=len(tx) and t[1]+p+4+struct.unpack_from('<i',tx,p)[0]==T: c.append(t[1]+m.start())
        print(q,len(c),[(hex(v),'fn',hex(fn0(v))) for v in c[:24]]); continue
    for m in re.finditer(re.escape(q.encode()),d):
        st=d.rfind(b'\0',0,m.start())+1; en=d.find(b'\0',st); R=rva(st)
        if R is None: continue
        print(hex(R),d[st:en].decode('latin1')[:420]); print('   xrefs',[(hex(v),'fn',hex(fn0(v))) for v in X.get(R,[])[:6]])
