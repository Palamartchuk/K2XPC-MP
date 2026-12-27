# reads the guest memory of a running test game: Mem(run name)
import ctypes as C,struct,re,subprocess
from ctypes import wintypes as W
k=C.WinDLL('kernel32',use_last_error=True);k.OpenProcess.restype=W.HANDLE
k.ReadProcessMemory.argtypes=k.WriteProcessMemory.argtypes=[W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)]
class Mem:
    def __init__(s,run):
        log=open('build/runs/%s/log.txt'%run,errors='ignore').read();s.b=int(re.search(r'guest memory at (\w+)',log).group(1),16)
        out=subprocess.run(['powershell','-NoProfile','-Command',"(Get-Process kz2,sweep -ErrorAction SilentlyContinue | Where-Object {$_.Path -like '*svc*'}).Id"],capture_output=True,text=True).stdout.split();s.h=None
        try: out=[open('build/runs/%s/pid.txt'%run).read()]
        except OSError: pass
        for p in out:
            h=k.OpenProcess(0x438,False,int(p));s.h=h
            if len(s.rd(0x10000,4))==4:break
    def rd(s,a,n):
        b=C.create_string_buffer(n);g=C.c_size_t();k.ReadProcessMemory(s.h,s.b+a,b,n,C.byref(g));return b.raw[:g.value]
    def wr(s,a,v):g=C.c_size_t();k.WriteProcessMemory(s.h,s.b+a,v,len(v),C.byref(g));return g.value # only a test copy's
    def u(s,a):b=s.rd(a,4);return struct.unpack('>I',b)[0] if len(b)==4 else None
    def f(s,a):return struct.unpack('>f',s.rd(a,4))[0]
    def us(s,a,n):b=s.rd(a,4*n);return struct.unpack('>%dI'%(len(b)//4),b)
    def scan(s,v,lo=0x20000000,hi=0x30000000):
        p=struct.pack('>I',v);r=[]
        for a in range(lo,hi,0x10000):
            b=s.rd(a,0x10000);i=b.find(p)
            while i>=0:
                if not i&3:r.append(a+i)
                i=b.find(p,i+1)
        return r
    def s_(s,a):
        b=s.rd(a,80);return b.split(b'\0')[0].decode('latin1') if b else ''
