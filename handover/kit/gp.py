import struct,re,sys,bisect
import os
P=os.environ.get("MSM2_EXE") or sys.exit("set MSM2_EXE to the WSL path of Spider-Man2.exe")
d=open(P,'rb').read(); pe=struct.unpack_from('<I',d,0x3c)[0]; n=struct.unpack_from('<H',d,pe+6)[0]; o=pe+24+struct.unpack_from('<H',d,pe+20)[0]
S=[]
for i in range(n):
    nm=d[o+40*i:o+40*i+8].rstrip(b'\0').decode('latin1'); vs,va,rs,rp=struct.unpack_from('<4I',d,o+40*i+8); S.append((nm,va,vs,rp,rs))
print([(s[0],hex(s[1]),hex(s[4])) for s in S])
t=S[0]; tx=d[t[3]:t[3]+t[4]]
pd=[s for s in S if s[0]=='.pdata'][0]; F=sorted(struct.unpack_from('<2I',d,pd[3]+12*i) for i in range(pd[4]//12)); B=[f[0] for f in F]
def fn(rva):
    i=bisect.bisect_right(B,rva)-1; return F[i]
hits={}
# movss [reg+440h],xmm  and  mov [reg+45Ch], r32/imm ; lea/mov 1C0
for name,pat in [('440w',rb'\xf3(?:[\x40-\x4f])?\x0f\x11[\x80-\xbf]\x40\x04\x00\x00'),('45Cw',rb'(?:\x89|\xc7)[\x80-\xbf]\x5c\x04\x00\x00'),('1C0',rb'[\x80-\xbf]\xc0\x01\x00\x00'),('1CC',rb'[\x80-\xbf]\xcc\x01\x00\x00')]:
    for m in re.finditer(pat,tx,re.S):
        f=fn(t[1]+m.start())
        hits.setdefault(f,{}).setdefault(name,[]).append(hex(t[1]+m.start()))
for f,h in sorted(hits.items()):
    if '440w' in h and ('45Cw' in h or '1C0' in h or '1CC' in h): print(hex(f[0]),hex(f[1]),{k:v[:4] for k,v in h.items()})
print('---')
for f,h in sorted(hits.items()):
    k=set(h)
    if len(k)>=3 or ('1C0' in k and '1CC' in k and 0x3400000<f[0]<0x3600000) or ('440w' in k and 0x3400000<f[0]<0x3600000) : print(hex(f[0]),hex(f[1]),{k:v[:4] for k,v in h.items()})
