# faceon.py LOGDIR X Y Z : turn the camera so the hero's forward points along (X,Y,Z) in the plane of his up (works on walls)
import glob, math, os, re, subprocess, sys
S=os.path.dirname(os.path.abspath(__file__)).replace(chr(92), '/'); logdir=sys.argv[1]; T=[float(x) for x in sys.argv[2:5]]
L=max(glob.glob(os.path.join(logdir,'*.log')),key=os.path.getmtime)
import ctypes,struct
from ctypes import wintypes as w
k32=ctypes.WinDLL('kernel32',use_last_error=True); k32.OpenProcess.restype=w.HANDLE
tail=open(L,'rb').read(); tr=int([x for x in re.findall(rb'transform=0x([0-9a-f]+)',tail) if x!=b'0'][-1],16)
pid=int(subprocess.run(['powershell','-NoProfile','-Command','(Get-Process Spider-Man2).Id'],capture_output=True,text=True).stdout.split()[0]); H=k32.OpenProcess(0x10,False,pid)
def rd(k):
    b=ctypes.create_string_buffer(12); n=ctypes.c_size_t(); off=0x10 if k==b'Up' else 0x20
    k32.ReadProcessMemory(w.HANDLE(H),ctypes.c_void_p(tr+off),b,12,ctypes.byref(n)); return list(struct.unpack('3f',b.raw))
dot=lambda a,b:sum(x*y for x,y in zip(a,b)); cr=lambda a,b:[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]]
def kb(*a): subprocess.run(['bash',S+'/kb.sh',*a],capture_output=True)
for it in range(5):
    kb('down:W','wait:220','up:W','wait:800')
    f,u=rd(rb'Forward'),rd(rb'Up'); c=dot(T,u); t=[T[i]-c*u[i] for i in range(3)]; err=-math.atan2(dot(u,cr(f,t)),dot(f,t))
    print('up',u,'fwd',f,'err_deg',round(math.degrees(err),1),flush=True)
    if abs(err)<math.radians(5): break
    n=max(1,int(round(abs(err)*(100/math.radians(11.0))/10))); kb('move:%d,0,%d'%(10 if err>0 else -10,n),'wait:400')
