# full disassembly of one function (with contiguous chunks): dis.py RVA [end]
import sys
src=open(__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'xr.py')).read().split("X={}")[0]
exec(src)
import capstone; md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_64)
def sect(r):
    for s in S:
        if s[1]<=r<s[1]+s[4]: return s
x=int(sys.argv[1],16); i=bisect.bisect_right(B,x)-1; f0,f1=F[i]
if len(sys.argv)>2: f0,f1=x,int(sys.argv[2],16)
else:
    j=i
    while j+1<len(F) and F[j+1][0]==F[j][1] and tx[F[j][1]-t[1]-1]!=0xCC and F[j+1][0]-f0<0x2000: j+=1; f1=F[j][1]
print('== %x-%x'%(f0,f1))
for k in md.disasm(tx[f0-t[1]:f1-t[1]],f0):
    l='%x %s %s'%(k.address,k.mnemonic,k.op_str); m=re.search(r'\[rip ([+-]) (0x[0-9a-f]+)\]',l)
    if m:
        g=k.address+k.size+(1 if m[1]=='+' else -1)*int(m[2],16); s=sect(g); l=re.sub(r'\[rip .*?\]','[%x]'%g,l)
        if s:
            raw=d[s[3]+g-s[1]:s[3]+g-s[1]+40]; z=raw.split(b'\0')[0]
            if len(raw)>=4: l+='  ; f=%.4g'%struct.unpack('<f',raw[:4])[0]
            if len(z)>4 and all(32<=c<127 for c in z): l+=' "%s"'%z.decode()
    print(l)
