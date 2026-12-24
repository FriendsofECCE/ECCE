# usage: dbg.py <pid> <log>: log exceptions with a stack as module+rva
import sys, ctypes as C, struct, os
from ctypes import wintypes as W
k=C.WinDLL('kernel32',use_last_error=True); d=C.WinDLL('dbghelp',use_last_error=True)
pid=int(sys.argv[1]); log=open(sys.argv[2],'w',buffering=1)
V=C.c_void_p; Q=C.c_uint64
k.OpenProcess.restype=V; k.OpenThread.restype=V; k.OpenProcess.argtypes=[W.DWORD,W.BOOL,W.DWORD]
k.GetThreadContext.argtypes=[V,V]; k.WaitForDebugEvent.argtypes=[V,W.DWORD]
k.GetFinalPathNameByHandleW.argtypes=[V,W.LPWSTR,W.DWORD,W.DWORD]; k.CloseHandle.argtypes=[V]
k.ReadProcessMemory.argtypes=[V,V,V,C.c_size_t,V]
d.SymInitialize.argtypes=[V,V,W.BOOL]; d.SymLoadModuleExW.argtypes=[V,V,W.LPCWSTR,V,Q,W.DWORD,V,W.DWORD]
d.StackWalk64.argtypes=[W.DWORD,V,V,V,V,V,V,V,V]
d.SymFunctionTableAccess64.restype=V;d.SymGetModuleBase64.restype=Q
hp=k.OpenProcess(0x1FFFFF,0,pid)
if not k.DebugActiveProcess(pid): log.write('attach fail %d\n'%C.get_last_error()); sys.exit(1)
k.DebugSetProcessKillOnExit(0)
d.SymSetOptions(0x4|0x80000|0x10); d.SymInitialize(hp,None,0)
mods={}
def add(base,hf):
    b=C.create_unicode_buffer(600); 
    if hf: k.GetFinalPathNameByHandleW(hf,b,600,0)
    n=b.value.replace('\\\\?\\',''); 
    hdr=C.create_string_buffer(1024); size=0x1000000
    if k.ReadProcessMemory(hp,base,hdr,1024,None):
        pe=struct.unpack_from('<I',hdr.raw,0x3c)[0]
        if pe<900: size=struct.unpack_from('<I',hdr.raw,pe+0x50)[0]
    mods[base]=(size,n); d.SymLoadModuleExW(hp,None,n,None,base,size,None,0)
def name(a):
    for b,(s,n) in mods.items():
        if b<=a<b+s: return '%s+0x%x'%(os.path.basename(n),a-b)
    return '?0x%x'%a
def stack(tid,maxn=6000):
    th=k.OpenThread(0x1FFFFF,0,tid)
    raw=C.create_string_buffer(1232+16+64); p=(C.addressof(raw)+15)&~15
    C.c_uint32.from_address(p+0x30).value=0x10000F|0x100000
    if not k.GetThreadContext(th,p): log.write('  no context\n'); return
    g=lambda o:C.c_uint64.from_address(p+o).value
    log.write('  rip %x rax %x rcx %x rdx %x rbx %x rsi %x rdi %x r8 %x r9 %x\n'%tuple(g(o) for o in (0xf8,0x78,0x80,0x88,0x90,0xa8,0xb0,0xb8,0xc0)))
    sf=C.create_string_buffer(400)
    struct.pack_into('<QHxxI',sf,0,g(0xf8),0,3)
    struct.pack_into('<QHxxI',sf,32,g(0xa0),0,3)
    struct.pack_into('<QHxxI',sf,48,g(0x98),0,3)
    out=[]
    for i in range(maxn):
        if not d.StackWalk64(0x8664,hp,th,sf,p,None,C.cast(d.SymFunctionTableAccess64,V),C.cast(d.SymGetModuleBase64,V),None): break
        pc=struct.unpack_from('<Q',sf,0)[0]
        if not pc: break
        sp=struct.unpack_from('<Q',sf,48)[0]; out.append((i,name(pc),sp))
    log.write('  frames %d, rsp %x..%x = %d bytes\n'%(len(out),out[0][2],out[-1][2],out[-1][2]-out[0][2]))
    for j,(i,nm,sp) in enumerate(out):
        size=sp-out[j-1][2] if j else 0
        if j<40 or j>len(out)-130 or size>=0x1000 or 'libCoin' not in nm: log.write('  #%d %s size %d\n'%(i,nm,size))
    k.CloseHandle(th)
ev=C.create_string_buffer(256); first=True; n=0
while k.WaitForDebugEvent(ev,0xFFFFFFFF):
    code,p_,tid=struct.unpack_from('<III',ev,0); cont=0x10002
    if code==3: hf,_,_,base=struct.unpack_from('<QQQQ',ev,16); add(base,hf)
    elif code==6: hf,base=struct.unpack_from('<QQ',ev,16); add(base,hf); hf and k.CloseHandle(hf)
    elif code==8:
        a,u,l=struct.unpack_from('<QHH',ev,16); b=C.create_string_buffer(l*2+2)
        k.ReadProcessMemory(hp,a,b,l*(2 if u else 1),None); log.write('ODS '+(b.raw.decode('utf-16le','replace') if u else b.raw.decode('latin1')).strip('\0\n')+'\n')
    elif code==5: log.write('EXIT rc=%d\n'%struct.unpack_from('<i',ev,16)[0]); k.ContinueDebugEvent(pid,tid,0x10002); break
    elif code==1:
        c,f,r,a,np=struct.unpack_from('<IIQQI',ev,16); info=struct.unpack_from('<3Q',ev,16+32)
        fc=struct.unpack_from('<I',ev,16+152)[0]
        if c in (0x80000003,0x4000001f) and first: first=False
        else:
            cont=0x80010001; n+=1
            if n<200:
                log.write('EXC %08x first=%d at %s tid %d info %s\n'%(c,fc,name(a),tid,[hex(x) for x in info[:np]]))
                if c not in (0x406D1388,0x40010006): stack(tid)
    k.ContinueDebugEvent(pid,tid,cont)
