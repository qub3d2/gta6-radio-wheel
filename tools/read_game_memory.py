# read-only view of the running game's memory
import ctypes as C, ctypes.wintypes as W, struct, subprocess
k=C.WinDLL('kernel32',use_last_error=True)
k.OpenProcess.restype=W.HANDLE
k.ReadProcessMemory.argtypes=[W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)]
class MBI(C.Structure):
    _fields_=[('Base',C.c_void_p),('AllocBase',C.c_void_p),('AllocProt',W.DWORD),('_a',W.DWORD),('Size',C.c_size_t),('State',W.DWORD),('Prot',W.DWORD),('Type',W.DWORD),('_b',W.DWORD)]
k.VirtualQueryEx.argtypes=[W.HANDLE,C.c_void_p,C.POINTER(MBI),C.c_size_t]
k.VirtualQueryEx.restype=C.c_size_t
pid=int(subprocess.check_output(['tasklist','/fi','imagename eq vodka.exe','/fo','csv','/nh'],text=True).split('","')[1])
h=k.OpenProcess(0x0410,False,pid)
def rd(a,n):
    b=C.create_string_buffer(n); g=C.c_size_t()
    if not k.ReadProcessMemory(h,a,b,n,C.byref(g)): return None
    return b.raw[:g.value]
def u32(a):
    b=rd(a,4); return struct.unpack('<I',b)[0] if b else None
def u64(a):
    b=rd(a,8); return struct.unpack('<Q',b)[0] if b else None
def cstr(a,n=160):
    b=rd(a,n) or rd(a,16); return b.split(b'\0')[0].decode('utf-8','replace') if b else None
def regions(lo=0x10000,hi=0x7FFFFFFF0000):
    p=lo; m=MBI()
    while p<hi and k.VirtualQueryEx(h,p,C.byref(m),C.sizeof(m)):
        b=m.Base or 0
        yield b,m.Size,m.State,m.Prot,m.AllocBase or 0
        if b+m.Size<=p: break
        p=b+m.Size
SIG=bytes.fromhex('4883EC28488B053D4AF5058B88A00F0000')
def base():
    for b,s,st,pr,al in regions(0x10000):
        if st!=0x1000: continue
        for cand in (al,):
            if rd(cand+0x4C083B0,len(SIG))==SIG: return cand
